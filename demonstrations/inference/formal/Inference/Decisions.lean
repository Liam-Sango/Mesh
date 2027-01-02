import Inference.Reports

namespace Inference

-- Each alternative has its own law and normalizer. The temporary test
-- must describe the same event by label even after an axis remapping.
structure RiskCase where
  base : Job
  tested : Job
  event : Env → Bool
  sameDomains : tested.d = base.d
  sameAxes : tested.axes = base.axes
  indicator : product tested.f tested.ids = mask event (product base.f base.ids)
  totalPlan : Plan
  eventPlan : Plan
  validTotal : Valid base.s base.ids base.axes totalPlan
  validEvent : Valid tested.s tested.ids tested.axes eventPlan

def solveRisk (r : RiskCase) (x : Env) :=
  normal (fresh r.base .total r.totalPlan x) (fresh r.tested .total r.eventPlan x)

def directRisk (r : RiskCase) (x : Env) :=
  let xs := worlds r.base.d r.base.axes x
  let f := product r.base.f r.base.ids
  normal (collect .total xs f) (collect .total xs (mask r.event f))

theorem risk_equivalence (r : RiskCase) (x : Env) :
    solveRisk r x = directRisk r x := by
  unfold solveRisk directRisk fresh
  rw [pipeline _ _ r.base.localRows r.base.nonnegative r.validTotal,
    pipeline _ _ r.tested.localRows r.tested.nonnegative r.validEvent,
    r.sameAxes,r.sameDomains,r.indicator]

-- IDs are ordinals in the checked ASCII ordering. Keep invalid or
-- impossible cases in the report, and exclude them from both rankings.
structure Alternative where
  id : Nat
  cost : Rat
  checked : Option RiskCase

structure Benefit where
  id : Nat
  delta : Rat
  rate : Rat

def benefit (id : Nat) (cost : Rat) (before after : Option Rat) : Option Benefit := do
  let u ← before
  let v ← after
  if 0 < cost then some ⟨id,u-v,(u-v)/cost⟩ else none

theorem invalid_benefit (i : Nat) (cost : Rat) (a b : Option Rat) :
    benefit i cost none b = none ∧ benefit i cost a none = none ∧
    (cost ≤ 0 → benefit i cost a b = none) := by
  cases a <;> cases b <;> simp [benefit] <;> grind

theorem per_unit (i : Nat) (cost u v : Rat) (h : 0 < cost) :
    benefit i cost (some u) (some v) = some ⟨i,u-v,(u-v)/cost⟩ ∧
    (u-v)/cost*cost = u-v :=
  ⟨by simp [benefit,h], Rat.div_mul_cancel (by grind)⟩

theorem signed_secant (u v a b : Rat) (h : a ≠ b) :
    (v-u)/(b-a)*(b-a) = v-u := Rat.div_mul_cancel (by grind)

def report (risk : RiskCase → Env → Option Rat) (r : RiskCase) (x : Env) (a : Alternative) :=
  benefit a.id a.cost (risk r x) (a.checked.bind (fun other => risk other x))

def ahead (metric : Benefit → Rat) (a b : Benefit) : Bool :=
  decide (metric a > metric b ∨ metric a = metric b ∧ a.id ≤ b.id)

def place (metric : Benefit → Rat) (a : Benefit) : List Benefit → List Benefit
  | [] => [a]
  | b::bs => if ahead metric a b then a::b::bs else b::place metric a bs

def ranking (m : Benefit → Rat) (rows : List Benefit) := rows.foldr (place m) []

theorem place_perm (m : Benefit → Rat) (a : Benefit) (xs : List Benefit) :
    (place m a xs).Perm (a::xs) := by
  induction xs with
  | nil => exact List.Perm.refl _
  | cons b bs ih =>
    rw [place]
    split
    · exact List.Perm.refl _
    · exact (ih.cons b).trans (.swap a b bs)

theorem place_sorted (m : Benefit → Rat) (a : Benefit) (xs : List Benefit)
    (h : xs.Pairwise (fun u v => ahead m u v)) :
    (place m a xs).Pairwise (fun u v => ahead m u v) := by
  induction xs with
  | nil => simp [place]
  | cons b bs ih =>
    obtain ⟨front,rest⟩ := List.pairwise_cons.mp h
    rw [place]
    split
    · refine List.pairwise_cons.mpr ⟨?_,h⟩
      intro y hy
      simp only [ahead,decide_eq_true_eq] at *
      rcases List.mem_cons.mp hy with rfl | mem
      · assumption
      · specialize front y mem
        grind
    · refine List.pairwise_cons.mpr ⟨?_,ih rest⟩
      intro y hy
      rcases List.mem_cons.mp ((place_perm m a bs).mem_iff.mp hy) with rfl | mem
      · simp only [ahead,decide_eq_true_eq] at *
        grind
      · exact front y mem

theorem rank_correct (m : Benefit → Rat) (xs : List Benefit) :
    (ranking m xs).Perm xs ∧
    (ranking m xs).Pairwise (fun u v => m u > m v ∨ m u = m v ∧ u.id ≤ v.id) := by
  have eq : (fun u v => ahead m u v = true) =
      (fun u v => m u > m v ∨ m u = m v ∧ u.id ≤ v.id) := by simp [ahead]
  rw [← eq]
  induction xs with
  | nil => exact ⟨.nil,.nil⟩
  | cons a xs ih =>
    exact ⟨(place_perm m a (ranking m xs)).trans (ih.1.cons a), place_sorted m a _ ih.2⟩

theorem alternatives (m : Benefit → Rat) (r : RiskCase) (x : Env) (xs : List Alternative) :
    let a := xs.map (report solveRisk r x)
    let b := xs.map (report directRisk r x)
    a = b ∧ ranking m a.reduceOption = ranking m b.reduceOption := by
  have eq : solveRisk = directRisk := funext fun t => funext (risk_equivalence t)
  simp [eq]

-- Concrete alternatives use ASCII ordinals A = 0, AB = 1, B = 2.
-- A missing B removes its independent conditional, leaving just A.
def failureRisk (a : Rat) (b : Option Rat) :=
  (1/4 : Rat) + (3/4)*a*b.getD 1

theorem backup_removed :
    failureRisk (1/2) none = 5/8 ∧ failureRisk (1/2) (some (1/2)) = 7/16 := by decide +kernel

theorem repair_order :
    let base := some (failureRisk (1/2) (some (1/2)))
    let rows := [benefit 2 1 base (some (failureRisk (1/2) (some (1/4)))),
                 benefit 1 3 base (some (failureRisk (1/4) (some (1/4)))),
                 benefit 0 1 base (some (failureRisk (1/4) (some (1/2))))]
    (ranking Benefit.delta rows.reduceOption).map Benefit.id = [1,0,2] ∧
    (ranking Benefit.rate rows.reduceOption).map Benefit.id = [0,2,1] := by decide +kernel

end Inference
