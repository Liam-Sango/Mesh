import Inference.Validation
import Inference.Work

namespace Inference

-- Two separately prepared plans, before and after adjoining the active
-- likelihood factors. Only the base partition function must be positive.
theorem evidence_ratio (d : Domains) {s : Scopes} {f : Model}
    (hf : respects s f) (hp : Positive f) (base slots axes : List Nat)
    (p q : Plan) (hbase : Valid s base axes p) (hlive : Valid s (base ++ slots) axes q)
    (x : Env) (hz : 0 < run .total d f p x) :
    let z := run .total d f p x
    normal z (run .total d f q x) =
      some (collect .total (worlds d axes x)
        (fun y => product f base y / collect .total (worlds d axes x) (product f base) *
          product f slots y)) := by
  dsimp only
  rw [← pipeline _ _ hf hp hbase x, (normalized _ _ (Rat.ne_of_gt hz)).1, pipeline _ _ hf hp hlive]
  congr 1
  rw [Rat.div_def, ← collect_scale _ _ _ _ (Rat.le_of_lt (Rat.inv_pos.mpr hz))]
  apply collect_congr
  intro y
  rw [product_append, Rat.div_def]
  grind

-- R11 exports in the bounded witness share a positive denominator.
theorem common_units (base live unit : Rat) (hb : 0 < base) (hu : 0 < unit) :
    normal (base/unit) (live/unit) = some (live/base) := by
  have nz : base/unit ≠ 0 := Rat.ne_of_gt (Rat.mul_pos hb (Rat.inv_pos.mpr hu))
  rw [(normalized _ _ nz).1]
  have left := Rat.div_mul_cancel (a := live/unit) nz
  have right := Rat.div_mul_cancel (a := live) (Rat.ne_of_gt hb)
  rw [Rat.div_def base, Rat.div_def live unit] at left
  have ne := Rat.ne_of_gt (Rat.inv_pos.mpr hu)
  grind

-- IDs are injective encodings of the external names. Reject a changed
-- label set before translating the vector to destination state order.
abbrev SoftSlot := List (Nat × Rat)

def gather (old : SoftSlot) (label : Nat) : Nat × Rat :=
  (label, (old.lookup label).getD 0)

def migrate (axis nextAxis : Nat) (old : SoftSlot) (dst : List Nat) : Option SoftSlot :=
  if axis = nextAxis ∧ (old.map Prod.fst).Nodup ∧ (old.map Prod.fst).Perm dst
  then some (dst.map (gather old)) else none

theorem slot_lookup (old : SoftSlot) (distinct : (old.map Prod.fst).Nodup)
    (key : Nat) (v : Rat) (mem : (key,v) ∈ old) : old.lookup key = some v := by
  induction old with
  | nil => simp at mem
  | cons p rest ih =>
    obtain ⟨k,w⟩ := p
    obtain ⟨outside,tail⟩ := List.nodup_cons.mp distinct
    rcases List.mem_cons.mp mem with eq | inside
    · cases eq
      exact List.lookup_cons_self
    have ne : key ≠ k := by
      intro eq
      subst k
      exact outside (List.mem_map.mpr ⟨(key,v),inside,rfl⟩)
    rw [List.lookup_cons, show (key == k) = false by simp [ne], ih tail inside]

-- The returned vector is in the requested order and contains exactly
-- the original label/value pairs. A missing lookup cannot install a zero.
theorem migrated_pairs {axis nextAxis : Nat} {old out : SoftSlot} {dst : List Nat}
    (ok : migrate axis nextAxis old dst = some out) :
    axis = nextAxis ∧ out.map Prod.fst = dst ∧ old.Perm out ∧ dst.Nodup := by
  unfold migrate at ok
  split at ok
  · rename_i h
    obtain ⟨same,nd,perm⟩ := h
    cases ok
    have back : (old.map Prod.fst).map (gather old) = old := by
      rw [List.map_map]
      conv => rhs; rw [← List.map_id old]
      apply List.map_congr_left
      intro p mem
      obtain ⟨k,v⟩ := p
      simp [gather, slot_lookup old nd k v mem]
    have ordered := perm.map (gather old)
    rw [back] at ordered
    exact ⟨same, by simp [List.map_map, Function.comp_def, gather], ordered, perm.nodup_iff.mp nd⟩
  · contradiction

theorem migrated_value {axis nextAxis : Nat} {old out : SoftSlot} {dst : List Nat}
    (ok : migrate axis nextAxis old dst = some out)
    (k : Nat) (v : Rat) (mem : (k,v) ∈ old) : out.lookup k = some v := by
  obtain ⟨_,order,perm,distinct⟩ := migrated_pairs ok
  exact slot_lookup out (order.symm ▸ distinct) k v (perm.mem_iff.mp mem)

-- Fix the remaining axes. The weight function can include a label-based
-- event mask, all other factors and any other evidence. Sum in new order.
def slotMass (weight : Nat → Rat) (slot : SoftSlot) :=
  collect .total slot (fun p => weight p.1 * p.2)

theorem migrated_mass {axis nextAxis : Nat} {old out : SoftSlot} {dst : List Nat}
    (ok : migrate axis nextAxis old dst = some out) (weight : Nat → Rat) :
    slotMass weight old = slotMass weight out := by
  have perm := (migrated_pairs ok).2.2.1
  clear ok
  induction perm with
  | nil => rfl
  | cons p _ ih => exact congrArg (fun x => weight p.1 * p.2 + x) ih
  | swap a b rest =>
    change _ + (_ + slotMass weight rest) = _ + (_ + slotMass weight rest)
    exact Rat.add_left_comm _ _ _
  | trans _ _ ih1 ih2 => exact ih1.trans ih2

-- Neither the live vector, the certified model nor its cache changes
-- on incompatibility. A later model-validation failure also uses stage none.
theorem migration_rollback (j : Job) (c : Store) (axis nextAxis : Nat)
    (old : SoftSlot) (dst : List Nat) (validate : SoftSlot → Option Job)
    (bad : axis ≠ nextAxis ∨ ¬ (old.map Prod.fst).Perm dst) :
    let candidate := migrate axis nextAxis old dst
    let action := stage (candidate.bind validate)
    candidate = none ∧ candidate.getD old = old ∧ nextJob j action = j ∧ step c action = c := by
  have refused : migrate axis nextAxis old dst = none := by
    unfold migrate
    split <;> grind
  dsimp only
  rw [refused]
  exact ⟨rfl,rfl,rfl,rfl⟩

theorem migration_example :
    let slot : SoftSlot := [(0,1/2), (1,4/2), (2,3/2)]
    migrate 701 701 slot [2,0,1] = some [(2,3/2),(0,1/2),(1,4/2)] ∧
    migrate 701 701 slot [2,0,3] = none ∧ migrate 701 701 slot [2,0,0] = none ∧
    normal (10/3) (29/6) = some (29/20) ∧ normal (29/6) (17/6) = some (17/29) := by
  decide +kernel

-- The C checker consumes a distinct old entry for each requested name.
-- Equal lengths leave no old state unused.
theorem consumed_labels (src dst : List Nat) (len : src.length = dst.length)
    (distinct : dst.Nodup) (hits : ∀ k ∈ dst, k ∈ src) : src.Perm dst := by
  induction dst generalizing src with
  | nil => simp at len; simp [len]
  | cons k rest ih =>
    have move := List.perm_cons_erase (hits k (by simp))
    have size := move.length_eq
    have tailLen : (src.erase k).length = rest.length := by simp at size len; omega
    obtain ⟨absent,nd⟩ := List.nodup_cons.mp distinct
    have tail : ∀ j ∈ rest, j ∈ src.erase k := by
      intro j hj
      have member := move.mem_iff.mp (hits j (by simp [hj]))
      rcases List.mem_cons.mp member with eq | h
      · exact False.elim (absent (eq ▸ hj))
      exact h
    exact move.trans ((ih _ tailLen nd tail).cons k)

theorem migration_admitted (axis nextAxis : Nat) (old : SoftSlot) (dst : List Nat)
    (distinct : (old.map Prod.fst).Nodup) :
    (migrate axis nextAxis old dst).isSome ↔
      axis = nextAxis ∧ old.length = dst.length ∧ dst.Nodup ∧
        ∀ k ∈ dst, k ∈ old.map Prod.fst := by
  constructor
  · intro h
    obtain ⟨out,ok⟩ := Option.isSome_iff_exists.mp h
    obtain ⟨same,order,perm,nd⟩ := migrated_pairs ok
    have p := perm.map Prod.fst
    rw [order] at p
    exact ⟨same, by simpa using p.length_eq, nd, fun _ h => p.mem_iff.mpr h⟩
  · rintro ⟨same,len,nd,hits⟩
    have p := consumed_labels _ _ (by simpa using len) nd hits
    simp [migrate,same,distinct,p]

-- Two committed base/evidence/event passes, a repeated event after
-- rejection, a rejected zero base and one impossible evidence solve.
theorem migration_work :
    let cost := fun f => sweep ⟨3,f,0,0⟩ 0
    cost 1 = 9 ∧ cost 2 = 15 ∧ cost 3 = 21 ∧ prepared [3] [] 0 = 5 ∧
    2*(cost 1 + cost 2 + cost 3) + cost 3 + cost 1 + cost 2 + 7 = 142 ∧
    2*(3*2 + 3*3 + 3*4) + 3*4 + 3*2 + 3*3 + 7 = 88 := by decide

end Inference
