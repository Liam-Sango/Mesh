import Std

namespace Analytics.Rel

variable {α β κ : Type}

abbrev Bag (α : Type) := List (α × Nat)

def expand (bs : Bag α) : List α := bs.flatMap fun p => List.replicate p.2 p.1

def Represents (bs : Bag α) (xs : List α) : Prop := (expand bs).Perm xs

variable {bs : Bag α} {xs : List α}

@[simp] theorem expand_nil : expand ([] : Bag α) = [] := rfl

@[simp] theorem expand_cons (a : α) (n : Nat) (bs : Bag α) :
    expand ((a,n)::bs) = List.replicate n a ++ expand bs := rfl

@[simp] theorem expand_append (bs cs : Bag α) :
    expand (bs ++ cs) = expand bs ++ expand cs := List.flatMap_append

def units (xs : List α) : Bag α := xs.map fun x => (x,1)

@[simp] theorem expand_units (xs : List α) : expand (units xs) = xs := by
  induction xs with
  | nil => rfl
  | cons a l ih => simp [units] at ih ⊢; exact ih

theorem units_ok (xs : List α) : Represents (units xs) xs := by simp [Represents]

theorem Represents.union {cs : Bag α} {ys : List α}
    (h : Represents bs xs) (g : Represents cs ys) : Represents (bs ++ cs) (xs ++ ys) := by
  rw [Represents, expand_append]
  exact List.Perm.append h g

def project (f : α → β) (bs : Bag α) : Bag β := bs.map fun p => (f p.1,p.2)

theorem expand_project (f : α → β) : expand (project f bs) = (expand bs).map f := by
  induction bs with
  | nil => rfl
  | cons p l ih => obtain ⟨a,n⟩ := p; simp [project] at ih ⊢; exact ih

theorem Represents.project (h : Represents bs xs) (f : α → β) :
    Represents (Rel.project f bs) (xs.map f) := by
  rw [Represents, expand_project]
  exact List.Perm.map f h

abbrev Truth := Option Bool

def keeps (p : α → Truth) (x : α) := p x == some true

def eqSQL [DecidableEq κ] : Option κ → Option κ → Truth
  | some a, some b => some (decide (a = b))
  | _, _ => none

theorem match_iff [DecidableEq κ] (a b : Option κ) :
    eqSQL a b = some true ↔ ∃ k, a = some k ∧ b = some k := by
  cases a <;> cases b <;> simp [eqSQL, eq_comm]

def select (p : α → Truth) (bs : Bag α) := bs.filter fun x => keeps p x.1

theorem expand_select (p : α → Truth) :
    expand (select p bs) = (expand bs).filter (keeps p) := by
  induction bs with
  | nil => rfl
  | cons pair l ih =>
    obtain ⟨a,n⟩ := pair
    cases h : keeps p a <;> simp [select, h] at ih ⊢ <;> exact ih

theorem Represents.select (h : Represents bs xs) (p : α → Truth) :
    Represents (Rel.select p bs) (xs.filter (keeps p)) := by
  rw [Represents, expand_select]
  exact List.Perm.filter _ h

/-- One representative per nonempty run, before merging equal values. -/
def support (bs : Bag α) := (bs.filter fun p => p.2 != 0).map Prod.fst

theorem mem_support (x : α) : x ∈ support bs ↔ x ∈ expand bs := by
  induction bs with
  | nil => simp [support]
  | cons pair l ih =>
    obtain ⟨a,n⟩ := pair
    cases n <;> simp [support] at ih ⊢ <;> simp [ih]

section Grouping
variable [DecidableEq α]

def unique : List α → List α
  | [] => []
  | x :: xs => (unique xs).insert x

theorem unique_nodup (xs : List α) : (unique xs).Nodup := by
  induction xs with
  | nil => simp [unique]
  | cons a l ih =>
    by_cases h : a ∈ unique l <;> simp [unique, h, ih]

@[simp] theorem mem_unique (x : α) (xs : List α) : x ∈ unique xs ↔ x ∈ xs := by
  induction xs <;> simp_all [unique]

theorem Represents.unique (h : Represents bs xs) :
    (Rel.unique (support bs)).Perm (Rel.unique xs) := by
  rw [List.perm_ext_iff_of_nodup (unique_nodup _) (unique_nodup _)]
  intro x
  rw [mem_unique, mem_unique, mem_support]
  exact List.Perm.mem_iff h

def distinct (bs : Bag α) := units (unique (support bs))

theorem Represents.distinct (h : Represents bs xs) :
    Represents (Rel.distinct bs) (Rel.unique xs) := by
  rw [Represents, Rel.distinct, expand_units]
  exact h.unique

def addWeight (a : α) (n : Nat) : Bag α → Bag α
  | [] => [(a,n)]
  | (b,m)::l => if a = b then (b,n+m)::l else (b,m)::addWeight a n l

theorem expand_addWeight (a : α) (n : Nat) (bs : Bag α) :
    (expand (addWeight a n bs)).Perm (List.replicate n a ++ expand bs) := by
  induction bs with
  | nil => simp [addWeight]
  | cons pair l ih =>
    obtain ⟨b,m⟩ := pair
    by_cases h : a = b
    · subst b
      simp [addWeight, ← List.append_assoc]
    · rw [addWeight, ite_eq_right h, expand_cons, expand_cons]
      exact (ih.append_left _).trans (List.perm_append_comm_assoc _ _ _)

theorem addWeight_keys (a : α) (n : Nat) (bs : Bag α) :
    ((addWeight a n bs).map Prod.fst).Perm ((bs.map Prod.fst).insert a) := by
  induction bs with
  | nil => simp [addWeight]
  | cons pair l ih =>
    obtain ⟨b,m⟩ := pair
    by_cases h : a = b
    · subst b; simp [addWeight]
    · rw [addWeight, ite_eq_right h, List.map_cons, List.map_cons]
      apply (ih.cons b).trans
      by_cases g : a ∈ l.map Prod.fst
      · simp [g]
      · simp [g, h]
        exact List.Perm.swap _ _ _

def coalesce : Bag α → Bag α
  | [] => []
  | (x,n)::l => if n = 0 then coalesce l else addWeight x n (coalesce l)

theorem coalesce_ok (bs : Bag α) : Represents (coalesce bs) (expand bs) := by
  unfold Represents
  induction bs with
  | nil => exact .rfl
  | cons pair l ih =>
    obtain ⟨x,n⟩ := pair
    rw [coalesce, expand_cons]
    split
    · subst n; exact ih
    · exact (expand_addWeight _ _ _).trans (ih.append_left _)

theorem coalesce_keys (bs : Bag α) :
    ((coalesce bs).map Prod.fst).Perm (unique (support bs)) := by
  induction bs with
  | nil => exact .rfl
  | cons pair l ih =>
    obtain ⟨x,n⟩ := pair
    cases n with
    | zero => simpa [support, coalesce] using ih
    | succ n =>
      rw [coalesce, ite_eq_right (Nat.succ_ne_zero _)]
      apply (addWeight_keys _ _ _).trans
      simpa [support, unique] using ih.insert x

theorem Represents.coalesce (h : Represents bs xs) : Represents (Rel.coalesce bs) xs :=
  List.Perm.trans (coalesce_ok bs) h

def pack (xs : List α) := coalesce (units xs)

theorem pack_ok (xs : List α) : Represents (pack xs) xs := (units_ok xs).coalesce

theorem pack_keys (xs : List α) : ((pack xs).map Prod.fst).Nodup :=
  (coalesce_keys (units xs)).symm.nodup (unique_nodup _)

theorem exact_count {a : α} {n : Nat} (hd : (bs.map Prod.fst).Nodup) (hm : (a,n) ∈ bs) :
    (expand bs).count a = n := by
  induction bs with
  | nil => contradiction
  | cons p l ih =>
    obtain ⟨b,m⟩ := p
    rw [List.map_cons, List.nodup_cons] at hd
    rw [expand_cons,List.count_append]
    rcases List.mem_cons.mp hm with he | ht
    · cases he
      have hn : a ∉ expand l := by
        intro hx
        apply hd.1
        obtain ⟨q,hq,hxq⟩ := List.mem_flatMap.mp hx
        exact List.mem_map.mpr ⟨q,hq,(List.eq_of_mem_replicate hxq).symm⟩
      simp [List.count_eq_zero_of_not_mem hn]
    · have hne : b ≠ a := by
        rintro rfl
        exact hd.1 (List.mem_map.mpr ⟨_,ht,rfl⟩)
      simp [List.count_replicate,hne,ih hd.2 ht]

theorem Represents.weight (h : Represents bs xs) {a : α} {n : Nat}
    (hm : (a,n) ∈ Rel.coalesce bs) : xs.count a = n ∧ 0 < n := by
  have hd := (coalesce_keys bs).symm.nodup (unique_nodup _)
  have he := (List.Perm.count_eq h.coalesce a).symm.trans (exact_count hd hm)
  have hk : a ∈ Rel.unique (support bs) :=
    (coalesce_keys bs).mem_iff.mp (List.mem_map.mpr ⟨_,hm,rfl⟩)
  rw [mem_unique, mem_support] at hk
  exact ⟨he,he ▸ List.count_pos_iff.mpr (List.Perm.mem_iff h |>.mp hk)⟩

end Grouping

structure Stats where
  rows : Nat
  present : Nat
  total : Int
  lo : Option Int
  hi : Option Int
  deriving DecidableEq, Repr

def Stats.sum (s : Stats) := if s.present = 0 then none else some s.total

/-- Preserve the original numerator and denominator for export. -/
def Stats.avgPair (s : Stats) := if s.present = 0 then none else some (s.total,s.present)

/-- Queries operate on mathematical values. Equal averages can have
    different pairs, so the pair itself must never be the query key. -/
def Stats.avg (s : Stats) : Option Rat := s.avgPair.map fun p => mkRat p.1 p.2

def direct (f : α → Option Int) (xs : List α) : Stats :=
  let vs := xs.filterMap f
  ⟨xs.length,vs.length,vs.sum,vs.min?,vs.max?⟩

def mass (bs : Bag α) : Nat := (bs.map Prod.snd).sum

def nonnull (f : α → Option β) (bs : Bag α) : Bag β :=
  bs.filterMap fun p => (f p.1).map fun y => (y,p.2)

def weightedTotal (bs : Bag Int) : Int := (bs.map fun p => (p.2 : Int) * p.1).sum

def aggregate (f : α → Option Int) (bs : Bag α) : Stats :=
  let vs := nonnull f bs
  ⟨mass bs,mass vs,weightedTotal vs,(support vs).min?,(support vs).max?⟩

theorem Represents.mass (h : Represents bs xs) : Rel.mass bs = xs.length := by
  rw [← List.Perm.length_eq h]
  clear h
  unfold Rel.mass
  induction bs with
  | nil => rfl
  | cons p l ih =>
    obtain ⟨x,n⟩ := p
    simp [ih]

theorem Represents.nonnull (h : Represents bs xs) (f : α → Option β) :
    Represents (Rel.nonnull f bs) (xs.filterMap f) := by
  apply List.Perm.trans _ (List.Perm.filterMap f h)
  apply List.Perm.of_eq
  clear h
  induction bs with
  | nil => rfl
  | cons p l ih =>
    obtain ⟨x,n⟩ := p
    cases hf : f x <;> simp [Rel.nonnull, hf] at ih ⊢ <;> exact ih

theorem Represents.total {vs : Bag Int} {ys : List Int} (h : Represents vs ys) :
    weightedTotal vs = ys.sum := by
  have he : (expand vs).sum = ys.sum := by
    unfold Represents at h
    generalize expand vs = zs at *
    induction h with
    | nil => rfl
    | cons _ _ ih => simp [ih]
    | swap => simp; omega
    | trans _ _ ih jh => exact ih.trans jh
  rw [← he]
  clear h he
  unfold weightedTotal
  induction vs with
  | nil => rfl
  | cons p l ih =>
    obtain ⟨x,n⟩ := p
    simp [List.sum_replicate_int,ih]

theorem Represents.extrema {vs : Bag Int} {ys : List Int} (h : Represents vs ys) :
    (support vs).min? = ys.min? ∧ (support vs).max? = ys.max? := by
  have hm : ∀ x, x ∈ support vs ↔ x ∈ ys :=
    fun x => (mem_support x).trans (List.Perm.mem_iff h)
  constructor
  · cases e : (support vs).min? with
    | none =>
      symm
      rw [List.min?_eq_none_iff, List.eq_nil_iff_forall_not_mem]
      simp [← hm, List.min?_eq_none_iff.mp e]
    | some a =>
      symm
      simpa [List.min?_eq_some_iff, hm] using e
  · cases e : (support vs).max? with
    | none =>
      symm
      rw [List.max?_eq_none_iff, List.eq_nil_iff_forall_not_mem]
      simp [← hm, List.max?_eq_none_iff.mp e]
    | some a =>
      symm
      simpa [List.max?_eq_some_iff, hm] using e

theorem Represents.aggregate (h : Represents bs xs) (f : α → Option Int) :
    Rel.aggregate f bs = direct f xs := by
  have hv := h.nonnull f
  simp only [Rel.aggregate, direct, h.mass, hv.mass, hv.total, hv.extrema.1, hv.extrema.2]

theorem no_values (h : Represents bs xs) (f : α → Option Int)
    (hn : ∀ x ∈ xs, f x = none) :
    aggregate f bs = ⟨xs.length,0,0,none,none⟩ ∧
    (aggregate f bs).sum = none ∧ (aggregate f bs).avg = none := by
  have he : xs.filterMap f = [] := by
    rw [List.eq_nil_iff_forall_not_mem]
    simp only [List.mem_filterMap]
    grind
  rw [h.aggregate]
  simp [direct,he,Stats.sum,Stats.avg,Stats.avgPair]

theorem avg_denominator (s : Stats) {z : Int} {n : Nat} (h : s.avgPair = some (z,n)) :
    z = s.total ∧ n = s.present ∧ 0 < n := by
  unfold Stats.avgPair at h
  split at h <;> simp_all <;> omega

def countDistinct [DecidableEq β] (f : α → Option β) (bs : Bag α) :=
  mass (distinct (nonnull f bs))

theorem Represents.countDistinct [DecidableEq β] (h : Represents bs xs) (f : α → Option β) :
    Rel.countDistinct f bs = (Rel.unique (xs.filterMap f)).length :=
  (h.nonnull f).distinct.mass

section ByKey
variable [DecidableEq κ]

/-- Structural equality also groups NULL with NULL. -/
def bucket (k : α → κ) (a : κ) (x : α) : Truth := some (decide (k x = a))

theorem bucket_iff (k : α → κ) (a : κ) (x : α) :
    keeps (bucket k a) x = true ↔ k x = a := by simp [keeps, bucket]

def directGroups (k : α → κ) (f : α → Option Int) (xs : List α) :=
  (unique (xs.map k)).map fun a => (a,direct f (xs.filter (keeps (bucket k a))))

def groups (k : α → κ) (f : α → Option Int) (bs : Bag α) :=
  units ((unique (support (project k bs))).map fun a =>
    (a,aggregate f (select (bucket k a) bs)))

theorem Represents.groups (h : Represents bs xs) (k : α → κ) (f : α → Option Int) :
    Represents (Rel.groups k f bs) (directGroups k f xs) := by
  rw [Represents, Rel.groups, expand_units, directGroups]
  simp only [fun a => (h.select (bucket k a)).aggregate f]
  exact (h.project k).unique.map _

theorem Represents.having (h : Represents bs xs) (k : α → κ) (f : α → Option Int)
    (p : κ × Stats → Truth) :
    Represents (Rel.select p (Rel.groups k f bs)) ((directGroups k f xs).filter (keeps p)) :=
  (h.groups k f).select p

end ByKey

/-- Distribute a left multiplicity into a whole right fiber. -/
def scale (n : Nat) (bs : Bag α) : Bag α := bs.map fun p => (p.1,n*p.2)

theorem scale_step (n : Nat) (bs : Bag α) :
    Represents (scale (n+1) bs) (expand bs ++ expand (scale n bs)) := by
  unfold Represents
  induction bs with
  | nil => exact .rfl
  | cons pair l ih =>
    obtain ⟨a,m⟩ := pair
    change (expand ((a,(n+1)*m)::scale (n+1) l)).Perm
      (expand ((a,m)::l) ++ expand ((a,n*m)::scale n l))
    rw [expand_cons, expand_cons, expand_cons, Nat.succ_mul, Nat.add_comm,
      ← List.replicate_append_replicate, List.append_assoc, List.append_assoc]
    exact ((ih.append_left _).trans (List.perm_append_comm_assoc _ _ _)).append_left _

theorem Represents.scale (h : Represents bs xs) (n : Nat) :
    Represents (Rel.scale n bs) (List.replicate n xs).flatten := by
  induction n with
  | zero =>
    clear h
    induction bs with
    | nil => exact .rfl
    | cons p l ih => simp [Represents, Rel.scale] at ih ⊢; exact ih
  | succ n ih =>
    rw [List.replicate_succ,List.flatten_cons]
    exact List.Perm.trans (scale_step _ _) (List.Perm.append h ih)

def bind (bs : Bag α) (fiber : α → Bag β) : Bag β :=
  bs.flatMap fun p => scale p.2 (fiber p.1)

theorem Represents.bind (h : Represents bs xs) (fiber : α → Bag β) (f : α → List β)
    (hf : ∀ x, Represents (fiber x) (f x)) :
    Represents (Rel.bind bs fiber) (xs.flatMap f) := by
  apply List.Perm.trans _ (List.Perm.flatMap_right f h)
  clear h
  induction bs with
  | nil => exact .rfl
  | cons p l ih =>
    obtain ⟨x,n⟩ := p
    rw [expand_cons, List.flatMap_append, List.flatMap_replicate]
    exact ((hf x).scale n).union ih

section Joins

variable {cs : Bag β} {ys : List β}

def inner (p : α → β → Truth) (bs : Bag α) (cs : Bag β) :=
  bind bs fun x => project (x,·) (select (p x) cs)

def directInner (p : α → β → Truth) (xs : List α) (ys : List β) :=
  xs.flatMap fun x => (ys.filter (keeps (p x))).map (x,·)

theorem Represents.inner (h : Represents bs xs) (g : Represents cs ys) (p : α → β → Truth) :
    Represents (Rel.inner p bs cs) (directInner p xs ys) :=
  h.bind _ _ fun x => (g.select (p x)).project (x,·)

def leftJoin (p : α → β → Truth) (bs : Bag α) (cs : Bag β) : Bag (α × Option β) :=
  bind bs fun x =>
    let zs := select (p x) cs
    if mass zs = 0 then [((x,none),1)] else project (fun y => (x,some y)) zs

def directLeft (p : α → β → Truth) (xs : List α) (ys : List β) : List (α × Option β) :=
  xs.flatMap fun x =>
    let zs := ys.filter (keeps (p x))
    if zs.isEmpty then [(x,none)] else zs.map (fun y => (x,some y))

theorem Represents.leftJoin (h : Represents bs xs) (g : Represents cs ys) (p : α → β → Truth) :
    Represents (Rel.leftJoin p bs cs) (directLeft p xs ys) := by
  unfold Rel.leftJoin directLeft
  apply h.bind
  intro x
  have hz := g.select (p x)
  simp only [hz.mass,List.length_eq_zero_iff,List.isEmpty_iff]
  split
  · exact .rfl
  · exact hz.project _

/-- Use true for SEMI, false for ANTI. Neither branch multiplies left rows. -/
def existence (want : Bool) (p : α → β → Truth) (bs : Bag α) (cs : Bag β) :=
  select (fun x => some ((mass (select (p x) cs) != 0) == want)) bs

theorem Represents.existence (h : Represents bs xs) (g : Represents cs ys)
    (want : Bool) (p : α → β → Truth) :
    Represents (Rel.existence want p bs cs) (xs.filter fun x => ys.any (keeps (p x)) == want) := by
  unfold Rel.existence
  have he : ∀ x, (Rel.mass (Rel.select (p x) cs) != 0) = ys.any (keeps (p x)) := by
    intro x
    rw [(g.select (p x)).mass]
    apply Bool.eq_iff_iff.mpr
    simp [List.filter_eq_nil_iff]
  simp only [he]
  rw [Represents, expand_select]
  exact List.Perm.filter (fun x => ys.any (keeps (p x)) == want) h

def equi [DecidableEq κ] (l : α → Option κ) (r : β → Option κ) (x : α) (y : β) :=
  eqSQL (l x) (r y)

theorem equi_iff [DecidableEq κ] (l : α → Option κ) (r : β → Option κ) (x : α) (y : β) :
    keeps (equi l r x) y ↔ ∃ k, l x = some k ∧ r y = some k := by
  simp [keeps, equi, match_iff]

end Joins

/-- A fully specified comparator, including all tie breakers. -/
structure Order (α : Type) where
  le : α → α → Bool
  trans : ∀ a b c, le a b → le b c → le a c
  total : ∀ a b, le a b || le b a
  anti : ∀ a b, le a b → le b a → a = b

def orderBy (o : Order α) (bs : Bag α) := bs.mergeSort fun a b => o.le a.1 b.1

theorem order_sorted (o : Order α) (bs : Bag α) :
    (expand (orderBy o bs)).Pairwise (fun a b => o.le a b) := by
  apply List.pairwise_flatMap.mpr
  constructor
  · intro a _
    have hr : o.le a.1 a.1 := by simpa using o.total a.1 a.1
    simp [hr]
  · have hs : (orderBy o bs).Pairwise (fun a b => o.le a.1 b.1) :=
      List.pairwise_mergeSort (le := fun a b : α × Nat => o.le a.1 b.1)
        (fun a b c => o.trans a.1 b.1 c.1) (fun a b => o.total a.1 b.1) bs
    apply hs.imp
    intro a b hab x hx y hy
    rw [List.eq_of_mem_replicate hx, List.eq_of_mem_replicate hy]
    exact hab

theorem Represents.orderBy (h : Represents bs xs) (o : Order α) :
    expand (Rel.orderBy o bs) = xs.mergeSort o.le := by
  have hp : (expand (Rel.orderBy o bs)).Perm (expand bs) :=
    List.Perm.flatMap_right _ (List.mergeSort_perm bs _)
  exact List.Perm.eq_of_pairwise (fun a b _ _ => o.anti a b) (order_sorted o bs)
    (List.pairwise_mergeSort o.trans o.total xs)
    (hp.trans (List.Perm.trans h (List.mergeSort_perm xs o.le).symm))

def limit : Nat → Bag α → Bag α
  | _, [] => []
  | n, (a,m)::ls => if n = 0 then [] else (a,min n m)::limit (n-m) ls

theorem expand_limit (n : Nat) (bs : Bag α) :
    expand (limit n bs) = (expand bs).take n := by
  induction bs generalizing n with
  | nil => simp [limit]
  | cons p l ih =>
    obtain ⟨a,m⟩ := p
    cases n <;> simp [limit, List.take_append, ih]

def top (o : Order α) (n : Nat) (bs : Bag α) := limit n (orderBy o bs)

theorem Represents.top (h : Represents bs xs) (o : Order α) (n : Nat) :
    expand (Rel.top o n bs) = (xs.mergeSort o.le).take n := by
  rw [Rel.top, expand_limit, h.orderBy]


def signedOrder : Order Int where
  le a b := decide (a ≤ b)
  trans := by simp; omega
  total := by simp; omega
  anti := by simp; omega

def nullable (first : Bool) (o : Order α) : Order (Option α) where
  le a b := match a,b with
    | none,none => true
    | none,some _ => first
    | some _,none => !first
    | some x,some y => o.le x y
  trans := by
    intro a b c
    cases a <;> cases b <;> cases c <;> simp <;> grind [Order.trans]
  total := by
    intro a b
    cases a <;> cases b <;> simp
    exact Bool.or_eq_true_iff.mp (o.total _ _)
  anti := by
    intro a b
    cases a <;> cases b <;> simp <;> grind [Order.anti]

/-- Use a signed key first and a full row order to resolve its ties. -/
def byKey (key : α → Int) (tie : Order α) : Order α where
  le a b := decide (key a < key b) || (decide (key a = key b) && tie.le a b)
  trans := by
    intro a b c
    have ht := tie.trans a b c
    simp
    grind
  total := by
    intro a b
    have ht := tie.total a b
    simp at ht ⊢
    grind
  anti := by
    intro a b
    have ht := tie.anti a b
    simp
    grind

theorem tie_rule (key : α → Int) (tie : Order α) {a b : α} (he : key a = key b) :
    (byKey key tie).le a b = tie.le a b := by simp [byKey, he]


/-- A complete query with a nullable outer join and a post-aggregation projection. -/
theorem report [DecidableEq κ] {cs : Bag β} {ys : List β}
    (h : Represents bs xs) (g : Represents cs ys)
    (pre : α → Truth) (joinOn : α → β → Truth) (k : α × Option β → κ)
    (f : α × Option β → Option Int) (post : κ × Stats → Truth)
    (out : κ × Stats → Int) (o : Order Int) (n : Nat) :
    expand (top o n (project out (select post (groups k f
      (leftJoin joinOn (select pre bs) cs))))) =
    ((((directGroups k f (directLeft joinOn (xs.filter (keeps pre)) ys)).filter
      (keeps post)).map out).mergeSort o.le).take n :=
  ((((h.select pre).leftJoin g joinOn).having k f post).project out).top o n

namespace Worked

abbrev Row := Option Nat × Option Int

def facts : List Row := [(some 1,some (-3)),(none,some 5),(some 1,none),
  (some 2,some 6),(some 1,some (-3)),(none,some 5)]

def ys : List (Option Nat) := [some 1,none,some 1]

def onKey := equi (fun x : Row => x.1) (fun y : Option Nat => y)

def joined := leftJoin onKey (pack facts) (pack ys)

def byGroup := groups (fun x => x.1.1) (fun x => x.1.2) joined

def retained := select (fun p => some (decide (p.2.present ≥ 2))) byGroup

def totals := project (fun p => p.2.total) retained

theorem witness :
    (pack facts).length = 4 ∧ mass (inner onKey (pack facts) (pack ys)) = 6 ∧
    mass joined = 9 ∧ mass (existence false onKey (pack facts) (pack ys)) = 3 ∧
    aggregate (fun x => x.1.2) joined = ⟨9,7,4,some (-3),some 6⟩ ∧
    (aggregate (fun x => x.1.2) joined).avgPair = some (4,7) ∧
    expand (top signedOrder 2 totals) = [-12,10] ∧
    expand (top (byKey (fun x => x.natAbs) signedOrder) 3
      [((3 : Int),2),(-3,2)]) = [-3,-3,3] := by
  refine ⟨by decide, by decide, by decide, by decide, by decide, by decide, ?_, ?_⟩
  · have ht : totals = [(-12,1),(10,1)] ∨ totals = [(10,1),(-12,1)] := by decide
    rcases ht with ht | ht <;> rw [top, orderBy, ht, List.mergeSort_pair] <;> decide
  · rw [top, orderBy, List.mergeSort_pair]
    decide

end Worked

end Analytics.Rel
