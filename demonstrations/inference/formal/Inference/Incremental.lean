import Inference.Evidence
import Inference.Messages

namespace Inference

-- A key covers the entire contributing side, including evidence.
-- Topology, domains, mode and query layout must match for any hit.
def clean (dirty : List Nat) (p : Plan) : Bool :=
  (slots p).all fun i => !(dirty.contains i)

def Covers (old new : Model) (dirty : List Nat) :=
  ∀ j, j ∉ dirty → old j = new j

theorem changed_slot (f : Model) (i : Nat) (g : Field) :
    Covers f (replace f i g) [i] := by
  intro j h
  exact (independent_slot _ _ _ (by simpa using h) _).symm

theorem region_eq (m : Mode) (d : Domains) (f g : Model) (p : Plan)
    (same : ∀ j ∈ slots p, f j = g j) : run m d f p = run m d g p := by
  induction p with
  | input i => exact same i (by simp [slots])
  | join a b ha hb =>
    have left := ha (fun j hj => same j (by simp [slots,hj]))
    have right := hb (fun j hj => same j (by simp [slots,hj]))
    simp only [run,left,right]
  | hide _ p ih => simp only [run,ih same]

abbrev Cache := Plan → Field

def refresh (m : Mode) (d : Domains) (old : Cache) (g : Model) (dirty : List Nat) :
    Plan → Field
  | .input j => if clean dirty (.input j) then old (.input j) else g j
  | .join a b => if clean dirty (.join a b) then old (.join a b) else
      fun x => refresh m d old g dirty a x * refresh m d old g dirty b x
  | .hide l p => if clean dirty (.hide l p) then old (.hide l p) else
      aggregate m d l (refresh m d old g dirty p)

theorem cache_hit (m : Mode) (d : Domains) {f g : Model} {dirty : List Nat}
    (cover : Covers f g dirty) (p : Plan) (hit : clean dirty p) :
    run m d f p = run m d g p := by
  apply region_eq
  intro j hj
  apply cover
  simp only [clean,List.all_eq_true] at hit
  simpa using hit j hj

theorem reprepare (m : Mode) (d : Domains) {f g : Model} {dirty : List Nat}
    (cover : Covers f g dirty) :
    refresh m d (run m d f) g dirty = run m d g := by
  funext p
  induction p with
  | input j =>
    rw [refresh]
    split
    · exact cache_hit m d cover _ (by assumption)
    · rfl
  | join a b ha hb =>
    rw [refresh]
    split
    · exact cache_hit m d cover _ (by assumption)
    · rw [ha,hb]; rfl
  | hide l a ha =>
    rw [refresh]
    split
    · exact cache_hit m d cover _ (by assumption)
    · rw [ha]; rfl

-- Direct exclusion of a recipient. This identity needs no inverse.
theorem omit_receiver (f : Model) (left right : List Nat) (x : Env) :
    product f left x * product f right x = product f (left ++ right) x :=
  (product_append f left right x).symm

end Inference
