import Analytics.Kernels

namespace Analytics.State
open Analytics.Rel
variable {α : Type} [DecidableEq α]

abbrev Slots (α : Type) := List (Option α)
def rows (s : Slots α) := s.filterMap id
def encode (d : List α) (x : Option α) := x.map fun a => d.idxOf a
def decode (d : List α) (i : Option Nat) := i.bind fun j => d[j]?

theorem point {s : Slots α} {d : List α} (contains : ∀ x ∈ rows s, x ∈ d)
    (x : Option α) (hx : x ∈ s) : decode d (encode d x) = x := by
  cases x with
  | none => rfl
  | some a =>
    have hm : a ∈ rows s := List.mem_filterMap.mpr ⟨_,hx,rfl⟩
    have h := List.idxOf_lt_length_iff.mpr (contains a hm)
    change d[d.idxOf a]? = some a
    rw [List.getElem?_eq_getElem h,List.getElem_idxOf h]

theorem roundtrip {s : Slots α} {bs : Bag α} (h : Represents bs (rows s)) :
    let d := bs.map Prod.fst
    (s.map (encode d)).map (decode d) = s := by
  intro d
  have mem : ∀ x ∈ rows s, x ∈ d := by
    intro x hx
    obtain ⟨t,ht,he⟩ := List.mem_flatMap.mp ((List.Perm.mem_iff h).mpr hx)
    exact List.mem_map.mpr ⟨t,ht,(List.eq_of_mem_replicate he).symm⟩
  rw [List.map_map]
  exact (List.map_congr_left (g:=id) (point mem)).trans (List.map_id _)

/-- Remove exactly one positive occurrence. Keep a zero-count dictionary slot
    available for reuse until coalescing. -/
def dec (a : α) : Bag α → Bag α
  | [] => []
  | (x,n)::bs =>
    if x = a ∧ n > 0 then (x,n-1)::bs else (x,n)::dec a bs

theorem decrement (a : α) (bs : Bag α) :
    expand (dec a bs) = (expand bs).erase a := by
  induction bs with
  | nil => rfl
  | cons p bs ih =>
    obtain ⟨x,n⟩ := p
    cases n with
    | zero => simp [dec,ih]
    | succ n =>
      by_cases h : x = a
      · subst x; simp [dec,List.replicate_succ]
      · have hm : a ∉ List.replicate (n+1) x := fun e => h (List.eq_of_mem_replicate e).symm
        simp [dec,h,ih,List.erase_append_right _ hm]

def credit (bs : Bag α) : Option α → Bag α
  | none => bs
  | some a => addWeight a 1 bs

theorem credit_ok {bs : Bag α} {xs ys : List α} (h : Represents bs (xs ++ ys))
    (v : Option α) : Represents (credit bs v) (xs ++ v.toList ++ ys) := by
  cases v with
  | none => simpa [credit] using h
  | some a =>
    rw [Represents,credit]
    apply (expand_addWeight _ _ _).trans
    simpa [List.append_assoc] using (List.Perm.cons a h).trans
      (List.perm_middle (l₁:=xs) (l₂:=ys)).symm

theorem replace {bs : Bag α} {u v : Slots α} {a : α}
    (h : Represents bs (rows (u ++ some a :: v))) (b : Option α) :
    Represents (credit (dec a bs) b) (rows (u ++ b :: v)) := by
  have mid : (expand bs).Perm (a::(rows u ++ rows v)) := by
    simp only [rows,List.filterMap_append,List.filterMap_cons,id_eq] at h ⊢
    exact List.Perm.trans h List.perm_middle
  have less : Represents (dec a bs) (rows u ++ rows v) := by
    rw [Represents,decrement]
    simpa using mid.erase a
  have e := credit_ok less b
  cases b <;> simpa [rows] using e

theorem insert {bs : Bag α} {s : Slots α} (h : Represents bs (rows s)) (x : α) :
    Represents (credit bs (some x)) (rows (s ++ [some x])) := by
  have e := credit_ok (xs:=rows s) (ys:=[]) (by simpa using h : Represents bs (rows s ++ [])) (some x)
  simpa [rows] using e

def amount (f : α → Int) (t : Option α) := (t.map f).getD 0
def total (f : α → Int) (s : Slots α) := ((rows s).map f).sum

omit [DecidableEq α] in
theorem contribution (f : α → Int) (u v : Slots α) (t : Option α) :
    total f (u ++ t::v) = total f u + (amount f t + total f v) := by
  cases t <;> simp [total,rows,amount]

omit [DecidableEq α] in
theorem delta (f : α → Int) (u v : Slots α) (a b : Option α) :
    total f (u ++ a::v) - amount f a + amount f b = total f (u ++ b::v) := by
  rw [contribution,contribution]
  omega

/-- Insertion, change, deletion, restore, failed transaction and cache reads.
    An accepted replacement is addressed by its unique prefix length. -/
inductive Step : Slots α → Bag α → Slots α → Bag α → Prop
  | append (s bs a) : Step s bs (s ++ [some a]) (credit bs (some a))
  | change (u v bs a b) : Step (u ++ some a :: v) bs (u ++ b :: v) (credit (dec a bs) b)
  | restore (s bs t) : Step s bs t (pack (rows t))
  | keep (s bs) : Step s bs s bs
  | compact (s bs) : Step s bs s (coalesce bs)

theorem step {s t : Slots α} {bs cs : Bag α} (h : Represents bs (rows s))
    (edit : Step s bs t cs) : Represents cs (rows t) := by
  cases edit with
  | append => exact insert h _
  | change => exact replace h _
  | restore => exact pack_ok _
  | keep => exact h
  | compact => exact h.coalesce

inductive Reach : Slots α → Bag α → Prop
  | load (s) : Reach s (pack (rows s))
  | next {s bs t cs} : Reach s bs → Step s bs t cs → Reach t cs

theorem replay {s : Slots α} {bs : Bag α} (run : Reach s bs) :
    Represents bs (rows s) := by
  induction run with
  | load => exact pack_ok _
  | next _ edit ih => exact step ih edit

theorem observe {s : Slots α} {bs : Bag α} (run : Reach s bs)
    (p : α → Truth) (f : α → Option Int) :
    let d := bs.map Prod.fst
    (s.map (encode d)).map (decode d) = s ∧
    aggregate f (select p bs) = direct f ((rows s).filter (keeps p)) :=
  ⟨roundtrip (replay run),((replay run).select p).aggregate f⟩

def read (base : Nat → Nat) (log : List (Nat × Nat)) (i : Nat) :=
  (log.lookup i).getD (base i)

theorem patch (base : Nat → Nat) (log : List (Nat × Nat)) (j g i : Nat) :
    read base ((j,g)::log) i = if i=j then g else read base log i := by
  by_cases h : i=j
  · simp [read,List.lookup,h]
  · simp [read,List.lookup,h,beq_eq_false_iff_ne.mpr h]

theorem skip (u v : List (Nat × Nat)) (i : Nat)
    (no : ∀ p ∈ u, p.1 < i) : (u ++ v).lookup i = v.lookup i := by
  induction u with
  | nil => rfl
  | cons p l ih =>
    obtain ⟨j,g⟩ := p
    simp only [List.forall_mem_cons] at no
    have h : i ≠ j := Ne.symm (Nat.ne_of_lt no.1)
    simp [List.lookup,beq_eq_false_iff_ne.mpr h,ih no.2]

theorem stop (u v : List (Nat × Nat)) (i : Nat)
    (no : ∀ p ∈ v, i < p.1) : (u ++ v).lookup i = u.lookup i := by
  have hn : v.lookup i = none := by
    induction v with
    | nil => rfl
    | cons p l ih =>
      obtain ⟨j,g⟩ := p
      simp only [List.forall_mem_cons] at no
      have h : i ≠ j := Nat.ne_of_lt no.1
      simp [List.lookup,beq_eq_false_iff_ne.mpr h,ih no.2]
  induction u with
  | nil => exact hn
  | cons p l ih => obtain ⟨j,g⟩ := p; simp [List.lookup,ih]

/-- A cache token identifies an immutable snapshot and a query signature.
    Parameters belong in the signature unless a prepared response handles them. -/
def fetch (a b : Nat × Nat) (value : Int) := if a = b then some value else none

theorem reuse (q : Nat × Nat → Int) (old now : Nat × Nat) :
    fetch old now (q old) = if old = now then some (q now) else none := by
  by_cases h : old = now <;> simp [fetch,h]

theorem stale (v q k : Nat) (x : Int) : fetch (v,q) (v+1,k) x = none := by
  simp [fetch]

structure Token where
  store : Nat
  incarnation : Nat
  version : Nat
  query : Nat
  deriving DecidableEq

def cached {β : Type} (a b : Token) (value : β) := if a = b then some value else none

theorem valid_cache {β : Type} (q : Token → β) (old now : Token) :
    cached old now (q old) = if old = now then some (q now) else none := by
  by_cases h : old = now <;> simp [cached,h]

theorem on_restore {β : Type} (old : Token) (age : Nat) (x : β) :
    cached old {old with incarnation := old.incarnation + 1, version := age} x = none := by
  have ne : old ≠ {old with incarnation := old.incarnation + 1, version := age} := by
    intro h
    have hi := congrArg Token.incarnation h
    simp at hi
  exact ite_eq_right ne

/-- A cache hit supplies both the sum and its support. A miss has no
    value, distinct from a hit on a cohort with no known amounts. -/
theorem cached_basis {s : Slots α} {bs : Bag α} (run : Reach s bs)
    (p : α → Truth) (f : α → Option Int) (old now : Token) :
    let r := aggregate f (select p bs)
    let d := direct f ((rows s).filter (keeps p))
    cached old now (r.present,r.total) =
      (if old = now then some (d.present,d.total) else none) ∧
    (cached old now (r.present,r.total)).map
        (fun v => if v.1 = 0 then none else some v.2) =
      (if old = now then some d.sum else none) := by
  simp only [cached,(observe run p f).2,Stats.sum]
  split <;> simp

/-- Unlike a bag alone, a stored directory witnesses the actual slot order. -/
structure Stored (α : Type) where
  bag : Bag α
  refs : List (Option Nat)

def save (s : Slots α) (bs : Bag α) : Stored α :=
  ⟨bs, s.map (encode (bs.map Prod.fst))⟩

def load (d : Stored α) : Slots α := d.refs.map (decode (d.bag.map Prod.fst))

def Valid (s : Slots α) (d : Stored α) : Prop :=
  Represents d.bag (rows s) ∧ d.refs = s.map (encode (d.bag.map Prod.fst))

theorem initial (s : Slots α) : Valid s (save s (pack (rows s))) :=
  ⟨pack_ok _,rfl⟩

theorem recover {s : Slots α} {d : Stored α} (h : Valid s d) : load d = s := by
  rw [load,h.2]
  exact roundtrip h.1

/-- The abstract update reads the actual stored slots. Keep on failure,
    update counts for a change, and reindex after compaction. -/
theorem advance {s t : Slots α} {d : Stored α} {cs : Bag α}
    (h : Valid s d) (op : Step (load d) d.bag t cs) :
    Valid t (save t cs) ∧ load (save t cs) = t := by
  rw [recover h] at op
  have ht : Valid t (save t cs) := ⟨step h.1 op,rfl⟩
  exact ⟨ht,recover ht⟩

theorem readout {s : Slots α} {d : Stored α} (h : Valid s d)
    (p : α → Truth) (f : α → Option Int) :
    load d = s ∧ aggregate f (select p d.bag) = direct f ((rows s).filter (keeps p)) :=
  ⟨recover h,(h.1.select p).aggregate f⟩

end Analytics.State
