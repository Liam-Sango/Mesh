import Std

namespace Acoustics
open Std Lean.Grind

-- Enclosure rules over an arbitrary linearly ordered field. The exact
-- component can be irrational. Implement rational endpoints throughout.
variable {R : Type} [Field R] [LE R] [LT R] [LawfulOrderLT R]
  [IsLinearOrder R] [OrderedRing R]

theorem root_lower (x y : R) (hy : 0 ≤ y) (h : x*x ≤ y*y) : x ≤ y := by
  by_cases b : x ≤ y
  · exact b
  · have h1 : 0 < x-y := by grind
    have h2 : 0 < x+y := by grind
    have := OrderedRing.mul_lt_mul_of_pos_left h1 h2
    grind

theorem bisect_root (x lo hi a mid : R) (hx : 0 ≤ x) (h : x*x = a)
    (b : 0 ≤ lo ∧ lo ≤ x ∧ x ≤ hi) (m : mid + mid = lo + hi) :
    (mid*mid ≤ a → mid ≤ x ∧ x ≤ hi ∧ (hi-mid)+(hi-mid) = hi-lo) ∧
    (a ≤ mid*mid → lo ≤ x ∧ x ≤ mid ∧ (mid-lo)+(mid-lo) = hi-lo) := by
  constructor
  · intro hm
    have := root_lower mid x hx (by grind)
    grind
  · intro hm
    have := root_lower x mid (by grind) (by grind)
    grind

-- Split signs before unsigned multiplication. Addition and negation
-- supply subtraction and the four terms in a complex product.
theorem positive_product (l x h a y b : R) (hx : 0 ≤ l ∧ l ≤ x ∧ x ≤ h)
    (hy : 0 ≤ a ∧ a ≤ y ∧ y ≤ b) : l*a ≤ x*y ∧ x*y ≤ h*b := by
  have p := OrderedRing.mul_le_mul_of_nonneg_left hy.2.1 hx.1
  have q := OrderedRing.mul_le_mul_of_nonneg_right hx.2.1 (show 0 ≤ y by grind)
  have r := OrderedRing.mul_le_mul_of_nonneg_right hx.2.2 (show 0 ≤ y by grind)
  have s := OrderedRing.mul_le_mul_of_nonneg_left hy.2.2 (show 0 ≤ h by grind)
  grind

theorem enclosure (l x h a y b : R) (hx : l ≤ x ∧ x ≤ h)
    (hy : a ≤ y ∧ y ≤ b) :
    l+a ≤ x+y ∧ x+y ≤ h+b ∧ -h ≤ -x ∧ -x ≤ -l := by grind

theorem divide_enclosure (l x h d a b : R) (hd : 0 < d) (hx : l ≤ x*d ∧ x*d ≤ h)
    (test : a*d ≤ l ∧ h ≤ b*d) : a ≤ x ∧ x ≤ b := by
  constructor
  · by_cases u : a ≤ x
    · exact u
    · have := OrderedRing.mul_lt_mul_of_pos_right (show x < a by grind) hd
      grind
  · by_cases u : x ≤ b
    · exact u
    · have := OrderedRing.mul_lt_mul_of_pos_right (show b < x by grind) hd
      grind

end Acoustics
