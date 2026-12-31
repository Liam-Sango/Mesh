import Structures.Linear

namespace Structures
variable {ι : Type}

-- The norm comparison is checked for the computed residual against
-- the original system, including input enclosure and recovery errors.
theorem residual (K : Op ι ι) (linear : Lin K) (x trial f : V ι) (ok : K x = f) :
    K (ax x (-1) trial) = ax f (-1) (K trial) := by rw [linear,ok]

-- Norm certificate in scalar form. If M is a checked approximate
-- inverse, e = M r + (I-M K)e. Charge all roundoff to the upper bounds.
theorem enclosure (e r q bound : Rat) (stable : q < 1)
    (contract : e ≤ r + q*e) (roundUp : r ≤ (1-q)*bound) : e ≤ bound := by
  apply Classical.byContradiction
  intro bad
  have h := Rat.mul_lt_mul_of_pos_left (show bound < e by grind) (show 0 < 1-q by grind)
  have he : (1-q)*e ≤ (1-q)*bound := by grind
  exact absurd h (by grind)

theorem row_error (s : List ι) (a x : V ι) (d : Rat)
    (bound : ∀ i ∈ s, -d ≤ x i ∧ x i ≤ d) :
    dot s a x ≤ total s (fun i => if 0 ≤ a i then a i else -a i)*d := by
  induction s with
  | nil => simp [dot,total]
  | cons i s ih =>
    have h := bound i (by simp)
    have tail := ih (fun j hj => bound j (by simp [hj]))
    have point : a i*x i ≤ (if 0 ≤ a i then a i else -a i)*d := by
      split
      · next pos => exact Rat.mul_le_mul_of_nonneg_left h.2 pos
      · have z := Rat.mul_le_mul_of_nonneg_left h.1 (show 0 ≤ -a i by grind)
        grind
    simp only [dot,total,List.map_cons,List.sum_cons] at tail ⊢
    rw [Rat.add_mul]
    grind

theorem separation (x y low high : Rat)
    (hx : x ≤ high) (hy : low ≤ y) (gap : high < low) : x < y := by grind

theorem add_bounds (a b l r u v : Rat) (ha : l ≤ a ∧ a ≤ u) (hb : r ≤ b ∧ b ≤ v) :
    l+r ≤ a+b ∧ a+b ≤ u+v := by grind

theorem positive_ratio (x y lo hi : Rat) (pos : 0 < y)
    (h : lo*y ≤ x ∧ x ≤ hi*y) : lo ≤ x/y ∧ x/y ≤ hi := by
  have eq := Rat.div_mul_cancel (a := x) (show y ≠ 0 by grind)
  constructor
  · apply Classical.byContradiction
    intro bad
    have := Rat.mul_lt_mul_of_pos_right (show x/y < lo by grind) pos
    grind
  · apply Classical.byContradiction
    intro bad
    have := Rat.mul_lt_mul_of_pos_right (show hi < x/y by grind) pos
    grind

-- A nonnegative root bracket remains valid without rounding the
-- member length to a rational physical input.
theorem root_bracket (l x u : Rat) (hx : 0 ≤ x) (hu : 0 ≤ u)
    (sq : l*l ≤ x*x ∧ x*x ≤ u*u) : l ≤ x ∧ x ≤ u := by
  have mono : ∀ a b : Rat, 0 ≤ a → a < b → a*a < b*b := by
    intro a b ha h
    have := Rat.mul_le_mul_of_nonneg_left (show a ≤ b by grind) ha
    have := Rat.mul_lt_mul_of_pos_right h (show 0 < b by grind)
    grind
  constructor
  · apply Classical.byContradiction
    intro bad
    have := mono x l hx (by grind)
    grind
  · apply Classical.byContradiction
    intro bad
    have := mono u x hu (by grind)
    grind

-- A rational certificate for the nonnegative root as an order cut.
-- No rational solution of x² = a is assumed. All nonnegative probes
-- below the bracket belong to the cut and all those above lie outside.
def brackets (a l u : Rat) :=
  (∀ t : Rat, 0 ≤ t → t < l → t*t < a) ∧ (∀ t : Rat, u < t → a < t*t)

theorem root_cut (a l u : Rat) (hu : 0 ≤ u) (sq : l*l ≤ a ∧ a ≤ u*u) :
    brackets a l u := by
  have mono : ∀ x y : Rat, 0 ≤ x → x < y → x*x < y*y := by
    intro x y nonneg lt
    have := Rat.mul_le_mul_of_nonneg_left (show x ≤ y by grind) nonneg
    have := Rat.mul_lt_mul_of_pos_right lt (show 0 < y by grind)
    grind
  constructor
  · intro t ht h
    have := mono t l ht h
    grind
  · intro t h
    have := mono u t hu h
    grind

theorem root_two :
    brackets 2 (1414213562/1000000000) (1414213563/1000000000) ∧
    brackets (1/2) (707106781/1000000000) (707106782/1000000000) := by
  constructor <;> apply root_cut <;> decide +kernel

theorem sub_bounds (a b l r u v : Rat) (ha : l ≤ a ∧ a ≤ u) (hb : r ≤ b ∧ b ≤ v) :
    l-v ≤ a-b ∧ a-b ≤ u-r := by grind

-- The endpoints here may be rounded outwards. Checking the corners
-- suffices for both products and cross-multiplied ratio bounds.
theorem segment (a b l u p q : Rat) (ha : l ≤ a ∧ a ≤ u)
    (left : p ≤ l*b ∧ l*b ≤ q) (right : p ≤ u*b ∧ u*b ≤ q) :
    p ≤ a*b ∧ a*b ≤ q := by
  by_cases pos : 0 ≤ b
  · have := Rat.mul_le_mul_of_nonneg_right ha.1 pos
    have := Rat.mul_le_mul_of_nonneg_right ha.2 pos
    grind
  · have := Rat.mul_le_mul_of_nonneg_right ha.1 (show 0 ≤ -b by grind)
    have := Rat.mul_le_mul_of_nonneg_right ha.2 (show 0 ≤ -b by grind)
    grind

theorem corners (a b l r u v p q : Rat) (ha : l ≤ a ∧ a ≤ u) (hb : r ≤ b ∧ b ≤ v)
    (lr : p ≤ l*r ∧ l*r ≤ q) (lv : p ≤ l*v ∧ l*v ≤ q)
    (ur : p ≤ u*r ∧ u*r ≤ q) (uv : p ≤ u*v ∧ u*v ≤ q) :
    p ≤ a*b ∧ a*b ≤ q := by
  apply segment a b l u p q ha
  · rw [Rat.mul_comm l b]
    exact segment b l r v p q hb (by grind) (by grind)
  · rw [Rat.mul_comm u b]
    exact segment b u r v p q hb (by grind) (by grind)

theorem negative_ratio (x y lo hi : Rat) (neg : y < 0)
    (h : hi*y ≤ x ∧ x ≤ lo*y) : lo ≤ x/y ∧ x/y ≤ hi := by
  have eq := Rat.div_mul_cancel (a := x) (show y ≠ 0 by grind)
  constructor
  · apply Classical.byContradiction
    intro bad
    have := Rat.mul_lt_mul_of_pos_right (show x/y < lo by grind) (show 0 < -y by grind)
    grind
  · apply Classical.byContradiction
    intro bad
    have := Rat.mul_lt_mul_of_pos_right (show hi < x/y by grind) (show 0 < -y by grind)
    grind

-- At every rational endpoint, bound the discrepancy in diagonal
-- stiffness by the normalization residual. The exact squared cosine
-- is one half. There is no rational inverse-length witness.
theorem oblique_pair (h x y : Rat) :
    let a := (x+y)/2
    let b := (-x+y)/2
    2*h*h*h - h = (2*h*h - 1)*h ∧ 2*(1/2)*h = h ∧
    h*(a-b) = h*x ∧ h*(a+b) = h*y := by
  have hx := Rat.div_mul_cancel (a := x+y) (show (2:Rat) ≠ 0 by decide)
  have hy := Rat.div_mul_cancel (a := -x+y) (show (2:Rat) ≠ 0 by decide)
  dsimp only
  repeat constructor
  all_goals grind

-- A lower or upper endpoint multiplied by the uncertain denominator
-- is affine. It suffices to verify the directed inequalities at r,v.
theorem signed_quotient (x y l u r v p q : Rat)
    (hx : l ≤ x ∧ x ≤ u) (hy : r ≤ y ∧ y ≤ v)
    (test : (0 < r ∧ p*r ≤ l ∧ p*v ≤ l ∧ u ≤ q*r ∧ u ≤ q*v) ∨
            (v < 0 ∧ q*r ≤ l ∧ q*v ≤ l ∧ u ≤ p*r ∧ u ≤ p*v)) :
    p ≤ x/y ∧ x/y ≤ q := by
  have bounds : ∀ a b : Rat, a*r ≤ l → a*v ≤ l → u ≤ b*r → u ≤ b*v →
      a*y ≤ x ∧ x ≤ b*y := by
    intro a b ar av br bv
    constructor
    · by_cases pos : 0 ≤ a
      · have := Rat.mul_le_mul_of_nonneg_left hy.2 pos
        grind
      · have := Rat.mul_le_mul_of_nonneg_left hy.1 (show 0 ≤ -a by grind)
        grind
    · by_cases pos : 0 ≤ b
      · have := Rat.mul_le_mul_of_nonneg_left hy.1 pos
        grind
      · have := Rat.mul_le_mul_of_nonneg_left hy.2 (show 0 ≤ -b by grind)
        grind
  rcases test with ⟨h,ar,av,br,bv⟩ | ⟨h,ar,av,br,bv⟩
  · exact positive_ratio x y p q (by grind) (bounds p q ar av br bv)
  · exact negative_ratio x y p q (by grind) (bounds q p ar av br bv)

end Structures
