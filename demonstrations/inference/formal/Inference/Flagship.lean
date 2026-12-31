import Inference.Composition
import Inference.Complexity

namespace Inference

def binary : Domains := fun _ => 2
def initial : Env := fun _ => 0

theorem flagship_count :
    (worlds binary (List.range 57) initial).length = 144115188075855872 := by
  rw [logical_count]
  unfold binary
  rw [uniform_cells,List.length_range]

theorem payload :
    2^57 * 8 = (2^60 : Nat) ∧ 56*4*8 = (1792 : Nat) ∧
    (643371375338642 : Nat) * 224 ≤ 2^57 ∧ (2^57 : Nat) < 643371375338643*224 ∧
    cacheCells (List.replicate 56 4) (List.replicate 55 2) 0 = 444 := by
  rw [cacheCells,copies,copies]
  decide

-- In sum mode for unobserved descendants, unit child messages are a fixed
-- point even at a forced outage (p=1). Induct from the terminals.
def binaryMessage (p up down : Rat) := (1-p)*up + p*down

theorem silent (p : Rat) : binaryMessage p 1 1 = 1 := by
  unfold binaryMessage
  grind

theorem silent_forest (rates : List Rat) :
    rates.foldr (fun p rest => binaryMessage p 1 1 * rest) 1 = 1 := by
  induction rates with
  | nil => rfl
  | cons p rates ih => rw [List.foldr_cons, silent, ih, Rat.mul_one]

-- The two target drops are both out. Other subtrees have unit likelihood.
-- 'other' gives the likelihood of evidence outside the target feeder
-- given a healthy root and a failed root respectively.
def outage (other : Rat × Rat) : Rat × Rat :=
  let ok := (63/64) * other.1 * (31/32) * (1/16) * (1/16)
  let down := (63/64) * other.1 * (1/32) + (1/64) * other.2
  (ok+down,down)

theorem paired_fault :
    (outage (1,1)).1 = 26273/524288 ∧
    normal (outage (1,1)).1 (outage (1,1)).2 = some (24320/26273) := by decide +kernel

theorem remote_live :
    let a := outage ((31/32)*(15/16),0)
    normal a.1 a.2 = some (256/287) := by decide +kernel

theorem redundant_paths :
    binaryMessage (1/4) ((1/2)*(1/2)) 1 = 7/16 ∧
    binaryMessage (1/4) ((1/4)*(1/2)) 1 = 11/32 ∧
    (7/16 - 11/32 : Rat) = 3/32 := by decide +kernel

-- For max-product every silent feeder still contributes its single
-- best completion. The supply-down world forces all 57 states down.
theorem full_explanation :
    let silentUp : Rat := (31/32)*(15/16)^6
    let observedUp : Rat := (31/32)*(1/16)^2*(15/16)^4
    1/32 < silentUp ∧ observedUp < 1/32 ∧
    (63/64)*(1/32)*silentUp^7 < 1/64 ∧
    normal (outage (1,1)).1 (1/64) = some (8192/26273) := by decide +kernel

-- Nontrivial descriptor test: prior on the supply is folded into the
-- first edge. Slots 1 and 2 below already marginalize the observed
-- drops and retain only their likelihoods as functions of the feeder.
def scope : Scopes := fun j => if j = 0 then [0,1] else [1]

def factors : Model := fun j x =>
  if j = 0 then
    if x 0 = 0 then (if x 1 = 0 then 1953/2048 else 63/2048)
    else (if x 1 = 0 then 0 else 1/64)
  else if x 1 = 0 then 1/16 else 1

def faultPlan := Plan.hide [1] (.join (.hide [0] (.input 0)) (.join (.input 1) (.input 2)))

theorem example_ownership : Valid scope [0,1,2] [1,0] faultPlan := by
  constructor
  · exact List.Perm.refl _
  · exact List.Perm.refl _
  · simp [faultPlan, separated, avoids, hidden, slots, scope]

theorem example_local : respects scope factors := by
  intro j x y h
  by_cases hz : j = 0
  · have a := h 0 (by simp [scope,hz])
    have b := h 1 (by simp [scope,hz])
    simp [factors,hz,a,b]
  · have b := h 1 (by simp [scope,hz])
    simp [factors,hz,b]

theorem example_positive : Positive factors := by
  intro j x
  unfold factors
  repeat (first | split | decide +kernel)

theorem actual_message :
    run .total binary factors faultPlan initial = 26273/524288 ∧
    run .best binary factors faultPlan initial = 16128/524288 := by decide +kernel

theorem actual_dense :
    collect .total (worlds binary [0,1] initial) (product factors [0,1,2]) = 26273/524288 := by
  rw [anyOrder]
  exact actual_message.1
where
  anyOrder : collect .total (worlds binary [0,1] initial) (product factors [0,1,2]) =
      run .total binary factors faultPlan initial := by
    rw [pipeline _ _ example_local example_positive example_ownership,
        ← enumerate _ _ _ _ (product_pos _ example_positive _),
        ← enumerate _ _ _ _ (product_pos _ example_positive _),
        any_order .total binary (List.Perm.swap 1 0 [])]

end Inference
