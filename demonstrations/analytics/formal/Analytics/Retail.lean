import Analytics.Relations

namespace Analytics.Retail
open Analytics.Rel

/-- ID order is interleaved by pair. An individual edit changes a
    membership, never the generator's definition at other IDs. -/
def owner (i : Nat) := 2*(i%50000) + if i/50000 < 1600 then 0 else 1
def offset (g : Nat) := if g%2 = 0 then 0 else 1600
def copies (g : Nat) := if g%2 = 0 then 1600 else 4800
def address (g t : Nat) := (t + offset g)*50000 + g/2
def ordinal (i : Nat) := i/50000 - offset (owner i)

theorem recover (g t : Nat) (hg : g < 100000) (ht : t < copies g) :
    address g t < 320000000 ∧ owner (address g t) = g ∧ ordinal (address g t) = t := by
  have bound : g/2 < 50000 := by omega
  have div : address g t / 50000 = t + offset g := by
    rw [address,Nat.mul_comm, Nat.mul_add_div (by decide), Nat.div_eq_of_lt bound,Nat.add_zero]
  have md : address g t % 50000 = g/2 := by
    rw [address,Nat.mul_comm, Nat.mul_add_mod_self_left,Nat.mod_eq_of_lt bound]
  have h : owner (address g t) = g := by
    rw [owner,div,md]
    unfold offset
    unfold copies at ht
    by_cases e : g%2 = 0 <;> simp only [e,ite_true,ite_false] at ht ⊢ <;> split <;> omega
  refine ⟨?_,h,?_⟩
  · unfold copies at ht
    unfold offset at div
    by_cases e : g%2 = 0 <;> simp only [e,ite_true,ite_false] at ht div <;> omega
  · rw [ordinal,div,h,Nat.add_sub_cancel]

theorem entry (i : Nat) (hi : i < 320000000) :
    owner i < 100000 ∧ ordinal i < copies (owner i) ∧ address (owner i) (ordinal i) = i := by
  unfold ordinal copies address offset owner
  by_cases e : i/50000 < 1600 <;> simp only [e,ite_true,ite_false] <;> split <;> omega

def ids (g : Nat) := (List.range (copies g)).map (address g)

theorem member (g i : Nat) (hg : g < 100000) :
    i ∈ ids g ↔ i < 320000000 ∧ owner i = g := by
  constructor
  · intro hi
    obtain ⟨t,ht,rfl⟩ := List.mem_map.mp hi
    have h := recover g t hg (List.mem_range.mp ht)
    exact ⟨h.1,h.2.1⟩
  · rintro ⟨hi,rfl⟩
    have h := entry i hi
    exact List.mem_map.mpr ⟨_,List.mem_range.mpr h.2.1,h.2.2⟩

theorem distinct (g : Nat) : (ids g).Nodup := by
  have h : ∀ l : List Nat, l.Nodup → (l.map (address g)).Nodup := by
    intro l hl
    induction l with
    | nil => exact List.nodup_nil
    | cons t l ih =>
      rw [List.nodup_cons] at hl
      rw [List.map_cons,List.nodup_cons]
      refine ⟨?_,ih hl.2⟩
      intro ht
      obtain ⟨s,hs,e⟩ := List.mem_map.mp ht
      unfold address at e
      exact hl.1 ((show s=t by omega) ▸ hs)
  exact h _ List.nodup_range

theorem once (gs : List Nat) (h : gs.Nodup) (ok : ∀ g ∈ gs, g < 100000) :
    (gs.flatMap ids).Nodup := by
  induction gs with
  | nil => exact List.nodup_nil
  | cons g gs ih =>
    rw [List.nodup_cons] at h
    simp only [List.forall_mem_cons] at ok
    rw [List.flatMap_cons,List.Nodup,List.pairwise_append]
    refine ⟨distinct g,ih h.2 ok.2,?_⟩
    intro i hi j hj eq
    obtain ⟨k,hk,hj⟩ := List.mem_flatMap.mp hj
    rw [member _ _ ok.1] at hi
    rw [member _ _ (ok.2 k hk)] at hj
    apply h.1
    rwa [← hi.2,eq,hj.2]

/-- Keep large ranges symbolic. No reduction of a 320 million element list. -/
theorem all_ids (gs whole : List Nat)
    (gdef : gs = List.range 100000) (wdef : whole = List.range 320000000) :
    (gs.flatMap ids).Perm whole := by
  have bounded : ∀ g ∈ gs, g < 100000 := fun g hg => List.mem_range.mp (gdef ▸ hg)
  have hd : gs.Nodup := gdef.symm ▸ List.nodup_range
  have hw : whole.Nodup := wdef.symm ▸ List.nodup_range
  rw [List.perm_ext_iff_of_nodup (once gs hd bounded) hw]
  intro i
  rw [List.mem_flatMap,wdef,List.mem_range]
  constructor
  · rintro ⟨g,hg,hi⟩
    exact ((member _ _ (bounded g hg)).mp hi).1
  · intro hi
    have hg := (entry _ hi).1
    exact ⟨owner i, by rw [gdef]; exact List.mem_range.mpr hg,
           (member _ _ hg).mpr ⟨hi,rfl⟩⟩

def dictionary (gs : List Nat) : Bag Nat := gs.map fun g => (g,copies g)

theorem flatten (gs : List Nat) (ok : ∀ g ∈ gs, g < 100000) :
    expand (dictionary gs) = (gs.flatMap ids).map owner := by
  induction gs with
  | nil => rfl
  | cons g gs ih =>
    simp only [List.forall_mem_cons] at ok
    have eq : (ids g).map owner = List.replicate (copies g) g := by
      have same : (ids g).map owner = (ids g).map (Function.const Nat g) :=
        List.map_congr_left fun i hi => ((member g i ok.1).mp hi).2
      rw [same,List.map_const,ids,List.length_map,List.length_range]
    rw [List.flatMap_cons,List.map_append,eq,← ih ok.2]
    rfl

theorem exact_bag (gs whole : List Nat)
    (gdef : gs = List.range 100000) (wdef : whole = List.range 320000000) :
    Represents (dictionary gs) (whole.map owner) := by
  rw [Represents,flatten gs (fun g hg => List.mem_range.mp (gdef ▸ hg))]
  exact (all_ids gs whole gdef wdef).map owner

structure Row where
  day : Int
  region : Nat
  category : Nat
  item : Nat
  qty : Nat
  price : Nat
  bps : Nat
  band : Nat
  deriving DecidableEq

def payload (g : Nat) : Row :=
  ⟨(g%400 : Nat) - (20 : Int), g%20, g/20%25, g, g%7+1,100+g%400,100*(g%9),g/20%8⟩

theorem unique_items (i j : Nat) : payload i = payload j ↔ i = j := by
  constructor
  · exact fun e => congrArg Row.item e
  · exact fun e => e ▸ rfl

structure Packed where
  day : Int
  code : Nat
  category : Nat
  item : Nat
  qty : Nat
  price : Nat
  bps : Nat
  count : Nat

def store (x : Row) (n : Nat) : Packed :=
  ⟨x.day,8*x.region+x.band,x.category,x.item,x.qty,x.price,x.bps,n⟩

def restore (p : Packed) : Row :=
  ⟨p.day,p.code/8,p.category,p.item,p.qty,p.price,p.bps,p.code%8⟩

theorem packing (x : Row) (n : Nat) (ok : x.band < 8) :
    restore (store x n) = x ∧ (store x n).count = n := by
  cases x
  simp [restore,store] at *
  omega

theorem restore_record (i : Nat) (hi : i < 320000000) :
    let g := owner i
    let p := store (payload g) (copies g)
    restore p = payload g ∧ address (restore p).item (ordinal i) = i := by
  have eq := (packing (payload (owner i)) (copies (owner i))
    (Nat.mod_lt _ (by decide : 0 < 8))).1
  simp only [eq]
  exact ⟨trivial,(entry i hi).2.2⟩

theorem adaptive (g : Nat) :
    let x := payload g
    (store x 0).code < 160 ∧ (store x 0).code = (store (payload (g%160)) 0).code := by
  simp only [payload,store]
  rw [Nat.mod_mod_of_dvd g (by decide : 20 ∣ 160)]
  have h : g%160/20 = g/20%8 := Nat.mod_mul_right_div_self g 20 8
  omega

theorem adaptive_full (region band : Nat) (a : region < 20) (b : band < 8) :
    ∃ g < 100000, (store (payload g) 0).code = 8*region+band := by
  refine ⟨20*band+region, by omega, ?_⟩
  simp only [store,payload]
  omega

theorem split_needed : owner 0 = owner 50000 ∧ (0 : Nat) ≠ 50000 := by decide

theorem edits (i : Nat) (h : i < 10000) :
    i*31997 < 320000000 ∧ (owner (i*31997)+1)%100000 < 100000 ∧
    (owner (i*31997)+1)%100000 ≠ owner (i*31997) := by
  have := (entry (i*31997) (by omega)).1
  omega

theorem sorted_edits (i j : Nat) : i*31997 < j*31997 ↔ i < j := by omega

end Analytics.Retail
