import Volume.Projection

namespace Volume

variable {a b c : Nat}

/-- Charge dense sweeps once per cell per pass, including padded taps.
    Keeping the length theorem avoids constructing a large proof fixture. -/
def denseVisits (a b c kx ky kz : Nat) (ss : List (Pass a b c)) :=
  (ss.map fun _ => ((coordinates a b c).map fun _ => kx+ky+kz).sum).sum

theorem dense_schedule (kx ky kz : Nat) (ss : List (Pass a b c)) :
    denseVisits a b c kx ky kz ss = ss.length * (a*b*c * (kx+ky+kz)) := by
  simp [denseVisits, repeat_sum, coordinates, List.length_flatMap, Nat.mul_assoc]

/-- One cell output or projection entry requires one term evaluation
    per retained term. A streamed tile bounds storage, not total work. -/
theorem reconstruction_work {I X Y Z : Type} (ss : List (Step X Y Z)) (r : CP X Y Z) (is : List I) :
    (is.map fun _ => perTerm 1 (evolve ss r)).sum = is.length * r.length := by
  simp only [repeat_sum, count, rank_bound, Nat.mul_one]

/-- One-dimensional sums plus two products and a final sum per term
    in the stated accumulator schedule. -/
theorem reduction_work (ss : List (Pass a b c)) (r : Grid a b c) :
    perTerm (a+b+c+3) (evolve ss r) = r.length * (a+b+c) + 3*r.length := by
  rw [count, rank_bound, Nat.mul_add, Nat.mul_comm _ 3]

/-- Exact equal-width and equal-cost ratios, cross multiplied. The
    application supplies the rank, side and number of passes. -/
theorem cubic_comparison (n : Nat) (hn : 0 < n) (r : Grid n n n) (hr : r.length = 3)
    (ss : List (Pass n n n)) (hs : ss.length = 2) :
    let payload := perTerm (n+n+n) r
    let sweeps := denseVisits n n n 3 3 3 ss
    let compactWork := visits (n*3+n*3+n*3) r ss
    0 < payload ∧ n^3 * 9 = n^2 * payload ∧
      0 < compactWork ∧ sweeps * 3 = n^2 * compactWork := by
  simp only [count, hr, dense_schedule, hs, schedule]
  grind

theorem capacity_counts :
    0 < 3 * (2048+2048+2048) ∧
    466033 * (3 * (2048+2048+2048)) < 2048^3 ∧
    2048^3 < 466034 * (3 * (2048+2048+2048)) ∧
    2 * (2048^3 * (3+3+3)) = 154618822656 ∧
    2 * (3 * (2048*3+2048*3+2048*3)) = 110592 ∧
    2 * (3 * (3^3+3^2) + 1 + 1 + 1) = 222 ∧
    2 * (3 * (2048+2048+2048)) + 2 * (3 * (2048+2048)) = 61440 ∧
    6 * (3+4+5) > 3*4*5 := by decide

/-- The exact declared padded schedule for the physical fixture. -/
theorem physical_counts :
    3*4*5 * (2+5+1) = 480 ∧ 2*(3*2+4*5+5*1) = 62 ∧
    2*(3*3+4*1+5*1) + 2*(3*1+4*3+5*1) + 2*(3*1+4*1+5*3) = 120 ∧
    3*4*5 * 2 * 6 = 720 ∧
    2*(3+4+5+3) = 30 ∧ 3^3 + 2^3 = 35 := by decide

/-- Charge one multiply from a unit seed per axis and one addition per
    term. Both a volume tile and a plane tile follow this schedule. -/
theorem tile_arithmetic {I X Y Z : Type} (ss : List (Step X Y Z)) (r : CP X Y Z)
    (points : List I) (axes : Nat) :
    (points.map fun _ => perTerm (axes+1) (evolve ss r)).sum =
      points.length * (r.length * (axes+1)) := by
  simp only [repeat_sum, count, rank_bound]

/-- Scalar arithmetic model of T04. The input is already a CP list.
    Charge two heat sweeps, two observation sets and a single dense
    expansion. No instruction, copying or timing claim. -/
def denseJob (n r : Nat) :=
  3*r*n^3 + 2*(2*9*n^3) + 2*(28*n + n^3 + 2)

def compactJob (n r : Nat) :=
  let p := r*(n+n+n)
  2*(2*3*p) + 2*(82*r*4 + r*(n+1+n) + 28*r*3 + (p+4*r) + 2)

theorem capacity_arithmetic :
    denseJob 2048 3 = 403727040516 ∧ compactJob 2048 3 = 285130 ∧
    0 < compactJob 2048 3 ∧ compactJob 2048 3 < denseJob 2048 3 := by decide

end Volume
