import Inference.Allocation
import Inference.Decisions

namespace Inference

-- A unit is a rational multiplication, addition, division or comparison.
-- Products start from one. Include reductions into initially zero cells.
structure BagCost where
  rows : Nat
  owners : Nat
  children : Nat
  parent : Nat

def inward (t : BagCost) := t.rows * (t.owners + t.children)
def outward (t : BagCost) :=
  t.rows * (t.owners + t.parent + t.children + t.children + (t.children - 1))
def reduceRows (t : BagCost) := t.rows * (1 + t.children)

def sweep (t : BagCost) (scores : Nat) :=
  (inward t + outward t)*(1 + 3*scores) + reduceRows t*(1 + scores)

theorem two_sweeps (t : BagCost) (s : Nat) :
    sweep t s = t.rows * ((2*t.owners + 3*t.children + (t.children-1) + t.parent) *
      (1 + 3*s) + (1+t.children)*(1+s)) := by
  unfold sweep inward outward reduceRows
  grind

-- Direct scalar enumeration with one accumulator and no sparsity skips.
def streamCost (d : Domains) (axes ids : List Nat) (x : Env) :=
  ((worlds d axes x).map (fun _ => ids.length+1)).sum

theorem direct_work (d : Domains) (axes ids : List Nat) (x : Env) :
    streamCost d axes ids x = cells d axes * (ids.length+1) := by
  rw [streamCost,List.map_const',logical_count,copies]

def fullPass (bags : List BagCost) (s : Nat) :=
  (bags.map (fun t => sweep t s)).sum

def upPass (bags : List BagCost) := (bags.map (fun t => inward t + t.rows)).sum

theorem query_work (d : Domains) (q : List Nat) (x : Env) (pass : Nat) :
    ((worlds d q x).map (fun _ => pass + 1)).sum = cells d q * (pass + 1) := by
  rw [List.map_const',logical_count,copies]

-- S53 performs a fresh inward pass and one scalar add per cut tuple.
theorem conditioned_work (d : Domains) (cut : List Nat) (x : Env) (bags : List BagCost) :
    ((worlds d cut x).map (fun _ => upPass bags + 1)).sum =
      cells d cut * (upPass bags + 1) := query_work _ _ _ _

-- One unconstrained maximum followed by at most d_i prefix tries on
-- axis i. Each try compares with the target as well as computing the maximum.
theorem recovery_work (axes : List Nat) (d tries : Nat → Nat) (pass : Nat)
    (bounded : ∀ i ∈ axes, tries i ≤ d i) :
    pass + (axes.map tries).sum*(pass+1) ≤ pass + (axes.map d).sum*(pass+1) := by
  apply Nat.add_le_add_left
  apply Nat.mul_le_mul_right
  induction axes with
  | nil => exact Nat.le_refl _
  | cons a xs ih =>
    exact Nat.add_le_add (bounded a (by simp)) (ih (fun i hi => bounded i (by simp [hi])))

-- Count comparisons in the same insertion order as ranking.
def placeCost (m : Benefit → Rat) (a : Benefit) : List Benefit → Nat
  | [] => 0
  | b::bs => if ahead m a b then 1 else 1 + placeCost m a bs

theorem insertion_bound (m : Benefit → Rat) (a : Benefit) (xs : List Benefit) :
    placeCost m a xs ≤ xs.length := by
  induction xs with
  | nil => exact Nat.le_refl _
  | cons b bs ih => rw [placeCost,List.length_cons]; split <;> omega

def rankCost (m : Benefit → Rat) : List Benefit → Nat
  | [] => 0
  | a::xs => rankCost m xs + placeCost m a (ranking m xs)

theorem ranking_bound (m : Benefit → Rat) (xs : List Benefit) :
    2*rankCost m xs ≤ xs.length*(xs.length-1) := by
  induction xs with
  | nil => simp [rankCost]
  | cons a xs ih =>
    have ins := insertion_bound m a (ranking m xs)
    rw [(rank_correct m xs).1.length_eq] at ins
    rw [rankCost,List.length_cons]
    cases n : xs.length <;> rw [n] at ih ins <;> simp at * <;> grind

theorem regional_work (hits builds pass join : Nat) :
    builds*pass + (hits+builds)*join + hits*pass = (hits+builds)*(pass+join) := by grind

-- S52 folds the prior before entry. There are 13 children at the root,
-- six at each of seven other feeders and no children at 48 leaves.
theorem radial_work :
    let work := sweep ⟨4,1,13,0⟩ 0 + 7*sweep ⟨4,1,6,1⟩ 0 + 48*sweep ⟨4,1,0,1⟩ 0
    work = 1960 ∧ work < 2^57*57 ∧ 600000000000000*224 < 2^57 := by decide

def diamondCost (left right : Nat) : List BagCost := [⟨8,left,1,0⟩,⟨12,right,0,1⟩]

theorem diamond_work :
    fullPass (diamondCost 3 1) 0 = 136 ∧
    24*5 < fullPass (diamondCost 3 1) 0 ∧
    prepared [8,12] [4] 0 = 30 ∧
    upPass (diamondCost 3 1) = 64 ∧
    6*fullPass (diamondCost 4 2) 0 = 1056 ∧
    6*4*(upPass [⟨2,4,1,0⟩,⟨3,2,0,1⟩]+1) = 528 ∧
    4*(fullPass (diamondCost 3 1) 0 + fullPass (diamondCost 3 2) 0) = 1184 := by decide

-- S54 also multiplies each original coefficient by every score at
-- import, then divides each final statistic once for a positive mass.
theorem scored_diamond :
    22*3 + fullPass (diamondCost 3 1) 3 + 3 = 1261 ∧
    prepared [8,12] [4] 3 = 120 ∧
    25*3 + fullPass (diamondCost 3 2) 3 + 3 = 1510 := by decide

-- Number of output rows cannot improve when every coordinate is required.
theorem output_floor (d : Domains) (axes : List Nat) (x : Env) (f : Field) :
    ((worlds d axes x).map f).length = cells d axes := by
  rw [List.length_map,logical_count]

-- With one root and n-1 edges, the four-entries-per-edge count wins for all n ≥ 5.
theorem binary_saving (n : Nat) (h : 5 ≤ n) : 4*(n-1) < 2^n := by
  induction n with
  | zero => omega
  | succ n ih =>
    by_cases e : n = 4
    · subst n; decide
    · have := ih (by omega)
      rw [Nat.pow_succ]
      omega

-- Replay the actual left and right owner counts. A cache hit contributes
-- no local pass but all eight requests still pay the five operations per
-- complete assignment for the joint, two private marginals and total.
theorem regional_diamond :
    let l := fun f => sweep ⟨8,f,0,0⟩ 0
    let r := fun f => sweep ⟨12,f,0,0⟩ 0
    let join := 8*24*5
    let cold := 4*l 3 + 4*l 4 + 2*r 1 + 6*r 2 + join
    let reused := 2*l 3 + 4*l 4 + r 1 + 3*r 2 + join
    cold = 1904 ∧ reused = 1576 ∧ reused + 328 = cold := by decide

end Inference
