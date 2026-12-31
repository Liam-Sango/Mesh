import Volume.Example

/-! Periodic convolution preserves the total for the heat kernel.
A cyclic shift permutes the entries even when two neighbors coincide. -/
namespace Volume

variable {n : Nat}

def shifted (v : Fin (n+1) → Rat) (s : Int) (j : Fin (n+1)) :=
  ((locate .periodic j s).map v).getD 0

theorem shifted_at (v : Fin (n+1) → Rat) (s : Int) (i j : Fin (n+1))
    (h : ((i.val : Int) - s) % (↑(n+1) : Int) = (j.val : Int)) :
    shifted v s i = v j := by
  unfold shifted locate
  simp only [Option.map_some, Option.getD_some]
  congr 1
  apply Fin.ext
  exact congrArg Int.toNat h

theorem next_sum (v : Fin (n+1) → Rat) :
    dot (shifted v (-1)) (unitWeights (List.finRange (n+1))) =
    dot v (unitWeights (List.finRange (n+1))) := by
  have hl : shifted v (-1) (Fin.last n) = v 0 := by
    apply shifted_at
    rw [show ((Fin.last n).val : Int) - -1 = ↑(n+1) by simp, Int.emod_self]
    rfl
  have hs : shifted v (-1) ∘ Fin.castSucc = v ∘ Fin.succ := by
    funext i
    apply shifted_at
    rw [Int.emod_eq_of_lt (by simp <;> omega) (by simp <;> omega)]
    simp
  rw [dot_sum, dot_sum]
  conv => lhs; rw [List.finRange_succ_last]
  conv => rhs; rw [List.finRange_succ]
  simp only [List.map_append, List.map_map, hs, List.map_cons, List.map_nil,
    List.sum_append, List.sum_cons, List.sum_nil, hl, Rat.add_zero]
  exact Rat.add_comm _ _

theorem prev_sum (v : Fin (n+1) → Rat) :
    dot (shifted v 1) (unitWeights (List.finRange (n+1))) =
    dot v (unitWeights (List.finRange (n+1))) := by
  have hl : shifted v 1 0 = v (Fin.last n) := by
    apply shifted_at
    rw [← Int.add_emod_right, Int.emod_eq_of_lt (by simp; omega) (by simp; omega)]
    simp; omega
  have hs : shifted v 1 ∘ Fin.succ = v ∘ Fin.castSucc := by
    funext i
    apply shifted_at
    rw [Int.emod_eq_of_lt (by simp <;> omega) (by simp <;> omega)]
    simp
  rw [dot_sum, dot_sum]
  conv => lhs; rw [List.finRange_succ]
  conv => rhs; rw [List.finRange_succ_last]
  simp only [List.map_append, List.map_map, hs, List.map_cons, List.map_nil,
    List.sum_append, List.sum_cons, List.sum_nil, hl, Rat.add_zero]
  exact Rat.add_comm _ _

def allRows (d : Nat) := unitWeights (List.finRange d)

theorem heat_total (v : Fin (n+1) → Rat) :
    dot (fun i => dot v (stencil .periodic heat i)) (allRows (n+1)) =
    dot v (allRows (n+1)) := by
  have h (i : Fin (n+1)) : shifted v 0 i = v i := by
    apply shifted_at
    rw [Int.sub_zero, Int.emod_eq_of_lt (by omega) (by omega)]
  have formula (i : Fin (n+1)) : dot v (stencil .periodic heat i) =
      1/4 * shifted v (-1) i + (1/2 * v i + 1/4 * shifted v 1 i) := by
    rw [stencil_value, ← h i]
    simp [heat, shifted, Rat.add_zero]
  simp only [allRows, formula, dot_add, dot_scale, prev_sum, next_sum]
  rw [← Rat.add_mul, ← Rat.add_mul, show (1/4 + (1/2 + 1/4) : Rat) = 1 by decide +kernel,
    Rat.one_mul]

variable {a b c : Nat}

theorem periodic_step (r : Grid (a+1) (b+1) (c+1)) :
    compact (allRows _) (allRows _) (allRows _) (applyCP (diffuse .periodic) r) =
    compact (allRows _) (allRows _) (allRows _) r := by
  induction r with
  | nil => rfl
  | cons t r ih =>
    unfold applyCP at *
    simp only [List.map_cons, compact, ih]
    simp only [transform, diffuse, heat_total]

theorem periodic_total (steps : Nat) (r : Grid (a+1) (b+1) (c+1)) :
    compact (allRows _) (allRows _) (allRows _)
      (evolve (List.replicate steps (diffuse .periodic)) r) =
    compact (allRows _) (allRows _) (allRows _) r := by
  induction steps generalizing r with
  | zero => rfl
  | succ steps ih =>
    rw [List.replicate_succ]
    exact (ih (applyCP (diffuse .periodic) r)).trans (periodic_step r)

end Volume
