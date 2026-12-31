import Inference.Complexity

namespace Inference

-- Each root has an empty separator with one tuple. The native S52
-- array gives it the same two directional slots as an ordinary edge.
def prepared (bags separators : List Nat) (stats : Nat) :=
  cacheCells bags (1::separators) stats

theorem root_slots (bags separators : List Nat) (stats : Nat) :
    prepared bags separators stats =
      cacheCells bags separators stats + 2*(stats+1) := by
  simp only [prepared,cacheCells,List.sum_cons]
  grind

theorem radial_allocation :
    prepared (List.replicate 56 4) (List.replicate 55 2) 0 = 446 ∧
    prepared (List.replicate 56 4) (List.replicate 55 2) 1 = 892 := by
  simp only [root_slots,cacheCells,copies]
  decide

-- Entries below are integer numerators lifted to a common denominator.
theorem bounded_product (factors : List (Int × Nat))
    (bounded : ∀ t ∈ factors, t.1.natAbs ≤ t.2) :
    ((factors.map Prod.fst).prod).natAbs ≤ (factors.map Prod.snd).prod := by
  induction factors with
  | nil => decide
  | cons t ts ih =>
    simp only [List.map_cons,List.prod_cons,Int.natAbs_mul]
    exact Nat.mul_le_mul (bounded t (by simp)) (ih (fun u hu => bounded u (by simp [hu])))

theorem signed_bound (xs : List Int) (b : Nat) (bound : ∀ x ∈ xs, x.natAbs ≤ b) :
    xs.sum.natAbs ≤ xs.length*b := by
  induction xs with
  | nil => simp
  | cons x xs ih =>
    have h := bound x (by simp)
    have k := ih (fun u hu => bound u (by simp [hu]))
    simp only [List.sum_cons,List.length_cons,Nat.succ_mul]
    have := Int.natAbs_add_le x xs.sum
    omega

theorem weighted_bound (rows : List (Int × Int)) (u s : Nat)
    (mass : ∀ t ∈ rows, t.1.natAbs ≤ u) (score : ∀ t ∈ rows, t.2.natAbs ≤ s) :
    ((rows.map (fun (t : Int × Int) => t.1*t.2)).sum).natAbs ≤ rows.length*(u*s) := by
  have h := signed_bound (rows.map fun (t : Int × Int) => t.1*t.2) (u*s)
  rw [List.length_map] at h
  apply h
  intro y hy
  obtain ⟨t,ht,rfl⟩ := List.mem_map.mp hy
  rw [Int.natAbs_mul]
  exact Nat.mul_le_mul (mass t ht) (score t ht)

-- One row group per bag, with its product and charged visits per tuple.
theorem visits_bound (rows : List (Nat × Nat)) (largest : Nat)
    (bound : ∀ b ∈ rows, b.1 ≤ largest) :
    (rows.map (fun b => b.1*b.2)).sum ≤ largest * (rows.map Prod.snd).sum := by
  induction rows with
  | nil => simp
  | cons b bs ih =>
    simp only [List.map_cons,List.sum_cons,Nat.mul_add]
    exact Nat.add_le_add (Nat.mul_le_mul_right _ (bound b (by simp)))
      (ih (fun u hu => bound u (by simp [hu])))

-- A schedule is a list of phases, each containing its unique live allocations.
theorem peak_bound (phases : List (List Nat)) (peak budget : Nat)
    (witness : (phases.map List.sum).max? = some peak)
    (limit : ∀ xs ∈ phases, xs.sum ≤ budget) : peak ≤ budget := by
  obtain ⟨xs,h,rfl⟩ := List.mem_map.mp (List.max?_eq_some_iff.mp witness).1
  exact limit _ h

end Inference
