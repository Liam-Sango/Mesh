import Acoustics.Interval

namespace Acoustics
open Std Lean.Grind

structure Range (R : Type) where
  lo : R
  hi : R

variable {R : Type} [Field R] [LE R] [LT R] [LawfulOrderLT R]
  [IsLinearOrder R] [OrderedRing R] [DecidableLE R]

def Contains (a : Range R) (x : R) : Prop := a.lo ≤ x ∧ x ≤ a.hi

-- Endpoints may be exact or widened to an outward rational grid.
structure Round (R : Type) [LE R] where
  point : R → Range R
  encloses : ∀ x, (point x).lo ≤ x ∧ x ≤ (point x).hi

def hull (a b : Range R) : Range R :=
  ⟨if a.lo ≤ b.lo then a.lo else b.lo, if a.hi ≤ b.hi then b.hi else a.hi⟩

theorem hull_left (a b : Range R) (x : R) (h : Contains a x) :
    Contains (hull a b) x := by unfold Contains hull at *; grind

theorem hull_right (a b : Range R) (x : R) (h : Contains b x) :
    Contains (hull a b) x := by unfold Contains hull at *; grind

def corners (r : Round R) (op : R → R → R) (a b : Range R) :=
  hull (hull (r.point (op a.lo b.lo)) (r.point (op a.hi b.lo)))
       (hull (r.point (op a.lo b.hi)) (r.point (op a.hi b.hi)))

theorem four_corners (r : Round R) (op : R → R → R) (a b : Range R) :
    let c := corners r op a b
    Contains c (op a.lo b.lo) ∧ Contains c (op a.hi b.lo) ∧
    Contains c (op a.lo b.hi) ∧ Contains c (op a.hi b.hi) := by
  exact ⟨hull_left _ _ _ (hull_left _ _ _ (r.encloses _)),
         hull_left _ _ _ (hull_right _ _ _ (r.encloses _)),
         hull_right _ _ _ (hull_left _ _ _ (r.encloses _)),
         hull_right _ _ _ (hull_right _ _ _ (r.encloses _))⟩

theorem signed_line (a c : Range R) (x y : R) (hx : Contains a x)
    (l : Contains c (a.lo*y)) (h : Contains c (a.hi*y)) : Contains c (x*y) := by
  unfold Contains at *
  by_cases hy : 0 ≤ y
  · have := OrderedRing.mul_le_mul_of_nonneg_right hx.1 hy
    have := OrderedRing.mul_le_mul_of_nonneg_right hx.2 hy
    grind
  · have hm : 0 ≤ -y := by grind
    have := OrderedRing.mul_le_mul_of_nonneg_right hx.1 hm
    have := OrderedRing.mul_le_mul_of_nonneg_right hx.2 hm
    grind

def prodBox (r : Round R) (a b : Range R) := corners r (· * ·) a b

theorem signed_product (r : Round R) (a b : Range R) (x y : R)
    (hx : Contains a x) (hy : Contains b y) : Contains (prodBox r a b) (x*y) := by
  obtain ⟨p,q,s,t⟩ := four_corners r (· * ·) a b
  rw [CommSemiring.mul_comm]
  apply signed_line b _ y x hy
  · rw [CommSemiring.mul_comm]
    exact signed_line a _ x _ hx p q
  · rw [CommSemiring.mul_comm]
    exact signed_line a _ x _ hx s t

omit [DecidableLE R] in
theorem divide_line (a c : Range R) (x d : R) (hx : Contains a x) (hd : 0 < d)
    (l : Contains c (a.lo/d)) (h : Contains c (a.hi/d)) :
    c.lo*d ≤ x ∧ x ≤ c.hi*d := by
  have nz : d ≠ 0 := by grind
  have pos : 0 ≤ d := by grind
  have u := OrderedRing.mul_le_mul_of_nonneg_right l.1 pos
  have v := OrderedRing.mul_le_mul_of_nonneg_right h.2 pos
  have inv := Field.inv_mul_cancel nz
  rw [Field.div_eq_mul_inv, Semiring.mul_assoc, inv, Semiring.mul_one] at u
  rw [Field.div_eq_mul_inv, Semiring.mul_assoc, inv, Semiring.mul_one] at v
  unfold Contains at hx
  grind

def quotBox (r : Round R) (a b : Range R) := corners r (· / ·) a b

theorem positive_quotient (r : Round R) (a b : Range R) (x y : R)
    (hx : Contains a x) (hy : Contains b y) (pos : 0 < b.lo) :
    Contains (quotBox r a b) (x/y) := by
  let c := quotBox r a b
  obtain ⟨p,q,s,t⟩ := four_corners r (· / ·) a b
  have hd : 0 < y := by unfold Contains at hy; grind
  obtain ⟨l,u⟩ := divide_line a c x b.lo hx pos p q
  obtain ⟨l',u'⟩ := divide_line a c x b.hi hx (by unfold Contains at hy; grind) s t
  have low : c.lo*y ≤ x := by
    by_cases h : 0 ≤ c.lo
    · have := OrderedRing.mul_le_mul_of_nonneg_left hy.2 h
      grind
    · have := OrderedRing.mul_le_mul_of_nonneg_left hy.1 (show 0 ≤ -c.lo by grind)
      grind
  have high : x ≤ c.hi*y := by
    by_cases h : 0 ≤ c.hi
    · have := OrderedRing.mul_le_mul_of_nonneg_left hy.1 h
      grind
    · have := OrderedRing.mul_le_mul_of_nonneg_left hy.2 (show 0 ≤ -c.hi by grind)
      grind
  apply divide_enclosure x (x/y) x y c.lo c.hi hd _ ⟨low,high⟩
  rw [Field.div_eq_mul_inv, Semiring.mul_assoc, Field.inv_mul_cancel (by grind),
      Semiring.mul_one]
  grind

abbrev Box (R : Type) := Range R × Range R
abbrev Pair (R : Type) := R × R

def encloses (b : Box R) (z : Pair R) := Contains b.1 z.1 ∧ Contains b.2 z.2
def sumBox (a b : Range R) : Range R := ⟨a.lo+b.lo,a.hi+b.hi⟩
def minusBox (a : Range R) : Range R := ⟨-a.hi,-a.lo⟩

omit [DecidableLE R] in
theorem sum_holds {a b : Range R} {x y : R} (h : Contains a x) (k : Contains b y) :
    Contains (sumBox a b) (x+y) := by unfold Contains sumBox at *; grind

omit [DecidableLE R] in
theorem minus_holds {a : Range R} {x : R} (h : Contains a x) :
    Contains (minusBox a) (-x) := by unfold Contains minusBox at *; grind

def cmul (x y : Pair R) : Pair R :=
  (x.1*y.1 + -(x.2*y.2), x.1*y.2 + x.2*y.1)

def bmul (r : Round R) (a b : Box R) : Box R :=
  (sumBox (prodBox r a.1 b.1) (minusBox (prodBox r a.2 b.2)),
   sumBox (prodBox r a.1 b.2) (prodBox r a.2 b.1))

theorem multiply_holds (r : Round R) {a b : Box R} {x y : Pair R}
    (h : encloses a x) (k : encloses b y) : encloses (bmul r a b) (cmul x y) :=
  ⟨sum_holds (signed_product r _ _ _ _ h.1 k.1)
     (minus_holds (signed_product r _ _ _ _ h.2 k.2)),
   sum_holds (signed_product r _ _ _ _ h.1 k.2) (signed_product r _ _ _ _ h.2 k.1)⟩

def ceval (z : Pair R) : List R → Pair R
  | [] => (0,0)
  | c::cs =>
    let v := cmul (ceval z cs) z
    (v.1+c,v.2)

def horner (r : Round R) (z : Box R) : List R → Box R
  | [] => (r.point 0,r.point 0)
  | c::cs =>
    let v := bmul r (horner r z cs) z
    (sumBox v.1 (r.point c),v.2)

theorem horner_holds (r : Round R) (b : Box R) (z : Pair R)
    (h : encloses b z) (p : List R) : encloses (horner r b p) (ceval z p) := by
  induction p with
  | nil => exact ⟨r.encloses _, r.encloses _⟩
  | cons c p ih =>
    have hmul := multiply_holds r ih h
    exact ⟨sum_holds hmul.1 (r.encloses c),hmul.2⟩

def squaredBox (r : Round R) (b : Box R) :=
  sumBox (prodBox r b.1 b.1) (prodBox r b.2 b.2)

def squared (y : Pair R) := y.1*y.1+y.2*y.2

def dividePair (x y : Pair R) : Pair R :=
  let p := cmul x (y.1,-y.2)
  (p.1/squared y,p.2/squared y)

def divideBox (r : Round R) (a b : Box R) : Box R :=
  let p := bmul r a (b.1,minusBox b.2)
  (quotBox r p.1 (squaredBox r b),quotBox r p.2 (squaredBox r b))

theorem conjugate_division (r : Round R) {a b : Box R} {x y : Pair R}
    (hx : encloses a x) (hy : encloses b y) (safe : 0 < (squaredBox r b).lo) :
    0 < squared y ∧ encloses (divideBox r a b) (dividePair x y) := by
  have den : Contains (squaredBox r b) (squared y) :=
    sum_holds (signed_product r _ _ _ _ hy.1 hy.1) (signed_product r _ _ _ _ hy.2 hy.2)
  have cj : encloses (b.1,minusBox b.2) (y.1,-y.2) := ⟨hy.1,minus_holds hy.2⟩
  have top := multiply_holds r hx cj
  exact ⟨Std.lt_of_lt_of_le safe den.1,
    positive_quotient r _ _ _ _ top.1 den safe,
    positive_quotient r _ _ _ _ top.2 den safe⟩

omit [DecidableLE R] in
theorem divides_back (x y : Pair R) (pos : 0 < squared y) :
    cmul (dividePair x y) y = x := by
  have cancel := Field.mul_inv_cancel (show squared y ≠ 0 by grind)
  simp only [dividePair, cmul, Field.div_eq_mul_inv]
  unfold squared at *
  apply Prod.ext <;> simp only <;> grind

def narrow (b : Box R) (eps : R) :=
  b.1.hi - b.1.lo ≤ eps ∧ b.2.hi - b.2.lo ≤ eps

variable [DecidableLT R]

def attempt (r : Round R) (root : Box R) (p q : List R) (eps : R) : Option (Box R) :=
  let b := horner r root q
  if 0 < (squaredBox r b).lo then
    let a := horner r root p
    let result := divideBox r a b
    if result.1.hi - result.1.lo ≤ eps ∧ result.2.hi - result.2.lo ≤ eps then
      some result else none
  else none

theorem attempt_holds (r : Round R) (b : Box R) (z : Pair R)
    (h : encloses b z) (p q : List R) (eps : R) (out : Box R)
    (ok : attempt r b p q eps = some out) :
    narrow out eps ∧ encloses out (dividePair (ceval z p) (ceval z q)) ∧
    cmul (dividePair (ceval z p) (ceval z q)) (ceval z q) = ceval z p := by
  simp only [attempt] at ok
  split at ok
  · rename_i pos
    have step := conjugate_division r (horner_holds r b z h p) (horner_holds r b z h q) pos
    split at ok
    · rename_i width
      cases ok
      exact ⟨width,step.2,divides_back _ _ step.1⟩
    · contradiction
  · contradiction

-- Each retry uses fresh enclosures. The list ends at the caller's limit.
def refinePreview (p q : List R) (eps : R) : List (Round R × Box R) → Option (Box R)
  | [] => none
  | (r,b)::rest => (attempt r b p q eps).or (refinePreview p q eps rest)

theorem preview_holds (p q : List R) (eps : R) (z : Pair R) (passes : List (Round R × Box R))
    (roots : ∀ t ∈ passes, encloses t.2 z)
    (out : Box R) (ok : refinePreview p q eps passes = some out) :
    narrow out eps ∧ encloses out (dividePair (ceval z p) (ceval z q)) ∧
    cmul (dividePair (ceval z p) (ceval z q)) (ceval z q) = ceval z p := by
  induction passes with
  | nil => contradiction
  | cons t rest ih =>
    obtain ⟨r,b⟩ := t
    simp only [List.forall_mem_cons] at roots
    rw [refinePreview] at ok
    cases h : attempt r b p q eps with
    | none => rw [h] at ok; exact ih roots.2 ok
    | some result =>
      rw [h] at ok
      cases ok
      exact attempt_holds r b z roots.1 p q eps _ h

omit [LawfulOrderLT R] [IsLinearOrder R] [OrderedRing R] in
theorem unresolved_iff (p q : List R) (eps : R) (passes : List (Round R × Box R)) :
    refinePreview p q eps passes = none ↔ ∀ t ∈ passes, attempt t.1 t.2 p q eps = none := by
  induction passes with
  | nil => simp [refinePreview]
  | cons t rest ih =>
    obtain ⟨r,b⟩ := t
    rw [refinePreview, List.forall_mem_cons]
    cases h : attempt r b p q eps <;> simp [ih]

-- A checked bracket is enough even when the radicand is not a point.
-- The comparisons use the grid threshold, not an unknown exact root.
omit [DecidableLE R] [DecidableLT R] in
theorem bisect_bracket (lo hi mid t : R)
    (bounds : 0 ≤ lo ∧ lo*lo ≤ t ∧ t ≤ hi*hi ∧ lo ≤ hi)
    (split : mid + mid = lo + hi) :
    (mid*mid ≤ t → 0 ≤ mid ∧ mid*mid ≤ t ∧ t ≤ hi*hi ∧ mid ≤ hi) ∧
    (t ≤ mid*mid → 0 ≤ lo ∧ lo*lo ≤ t ∧ t ≤ mid*mid ∧ lo ≤ mid) := by grind

omit [DecidableLE R] [DecidableLT R] in
theorem half_angle (b c s : Range R) (x u v : R) (old : Contains b x)
    (unit : 0 ≤ u ∧ 0 ≤ v ∧ 2*(u*u) = 1+x ∧ 2*(v*v) = 1-x)
    (cosCheck : 0 ≤ c.hi ∧ 2*(c.lo*c.lo) ≤ 1+b.lo ∧ 1+b.hi ≤ 2*(c.hi*c.hi))
    (sinCheck : 0 ≤ s.hi ∧ 2*(s.lo*s.lo) ≤ 1-b.hi ∧ 1-b.lo ≤ 2*(s.hi*s.hi)) :
    encloses (c,minusBox s) (u,-v) := by
  unfold Contains at old
  have two : (0:R) < 2 := by have := OrderedRing.zero_lt_one (R := R); grind
  have loc := root_lower c.lo u unit.1 (by grind)
  have hic := root_lower u c.hi cosCheck.1 (by grind)
  have los := root_lower s.lo v unit.2.1 (by grind)
  have his := root_lower v s.hi sinCheck.1 (by grind)
  exact ⟨⟨loc,hic⟩, minus_holds (show Contains s v from ⟨los,his⟩)⟩

-- A concrete outward grid for rational operands. Negating a lower
-- bound at -x gives the upper endpoint, also for negative remainders.
def lowerGrid (s x : Rat) := ((s*x).floor : Rat)/s

theorem grid_encloses (s x : Rat) (hs : 0 < s) :
    lowerGrid s x ≤ x ∧ x ≤ -(lowerGrid s (-x)) := by
  have lower (y : Rat) : lowerGrid s y ≤ y := by
    apply Rat.le_of_mul_le_mul_right _ hs
    unfold lowerGrid
    rw [Rat.div_mul_cancel (by grind), Rat.mul_comm y]
    exact Rat.floor_le _
  exact ⟨lower x, by have := lower (-x); grind⟩

def rationalRound (s : Rat) (hs : 0 < s) : Round Rat :=
  ⟨fun x => ⟨lowerGrid s x,-lowerGrid s (-x)⟩, fun x => grid_encloses s x hs⟩

end Acoustics
