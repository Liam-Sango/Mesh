import Volume.Example

namespace Volume

/-- A symmetric absolute error bound, expressed without rounding a norm. -/
def Near (v u e : Rat) := -e ≤ v - u ∧ v - u ≤ e

theorem near_add {x y u v e d : Rat} (a : Near x y e) (b : Near u v d) :
    Near (x+u) (y+v) (e+d) := by
  unfold Near at *
  grind

theorem near_scale {x y e : Rat} (w : Rat) (a : Near x y e) :
    Near (w*x) (w*y) (w.abs*e) := by
  unfold Near at *
  rcases Rat.le_total (a := 0) (b := w) with h | h
  · have lo := Rat.mul_le_mul_of_nonneg_left a.1 h
    have hi := Rat.mul_le_mul_of_nonneg_left a.2 h
    rw [Rat.abs_of_nonneg h]
    grind
  · have hn : 0 ≤ -w := by grind
    have lo := Rat.mul_le_mul_of_nonneg_left a.1 hn
    have hi := Rat.mul_le_mul_of_nonneg_left a.2 hn
    rw [Rat.abs_of_nonpos h]
    grind

variable {I X Y Z : Type}

def mass : Row I → Rat
  | [] => 0
  | (_,w)::r => w.abs + mass r

theorem dot_error (r : Row I) {v u : I → Rat} {e : Rat} (h : ∀ i, Near (v i) (u i) e) :
    Near (dot v r) (dot u r) (mass r * e) := by
  induction r with
  | nil => simp only [dot, mass, Near]; grind
  | cons p r ih =>
    obtain ⟨i,w⟩ := p
    rw [dot, dot, mass, Rat.add_mul]
    exact near_add (near_scale w (h i)) ih

theorem smooth_mass (r : Row I) (h : Smooth r) : mass r ≤ 1 := by
  have eq (s : Row I) (hs : ∀ p ∈ s, 0 ≤ p.2) : mass s = dot (fun _ => 1) s := by
    induction s with
    | nil => rfl
    | cons p s ih =>
      obtain ⟨i,w⟩ := p
      have hw : 0 ≤ w := hs _ (by simp : (i,w) ∈ (i,w)::s)
      rw [mass, dot, Rat.abs_of_nonneg hw, Rat.mul_one,
        ih (fun p hp => hs p (List.mem_cons_of_mem _ hp))]
  rw [eq r h.1]
  exact h.2

def Close (f g : Field X Y Z) (e : Rat) := ∀ i j k, Near (f i j k) (g i j k) e

theorem read_error (x : Row X) (y : Row Y) (z : Row Z) {f g : Field X Y Z} {e : Rat}
    (h : Close f g e) : Near (dense x y z f) (dense x y z g) (mass x * mass y * mass z * e) := by
  simp only [Rat.mul_assoc]
  exact dot_error x fun i => dot_error y fun j => dot_error z (h i j)

/-- A local residual is measured against the exact operation on the
    computed input. The amplification bound is derived from the actual rows. -/
structure Approx (X Y Z : Type) where
  step : Step X Y Z
  run : Field X Y Z → Field X Y Z
  gain : Rat
  delta : Rat
  positive : 0 ≤ gain
  residual : 0 ≤ delta
  bound : ∀ i j k, mass (step.x i) * mass (step.y j) * mass (step.z k) ≤ gain
  accuracy : ∀ f, Close (run f) (applyDense step f) delta

theorem forward_error (s : Approx X Y Z) {f g : Field X Y Z} {e : Rat}
    (he : 0 ≤ e) (h : Close f g e) :
    Close (s.run f) (applyDense s.step g) (s.gain * e + s.delta) := by
  intro i j k
  have a := s.accuracy f i j k
  have b := read_error (s.step.x i) (s.step.y j) (s.step.z k) h
  have c := Rat.mul_le_mul_of_nonneg_right (s.bound i j k) he
  unfold Near applyDense at *
  grind

/-- Suffix product and sum of local residuals weighted by remaining gains. -/
def growth : List (Approx X Y Z) → Rat
  | [] => 1
  | s::ss => growth ss * s.gain

def accumulated : List (Approx X Y Z) → Rat
  | [] => 0
  | s::ss => growth ss * s.delta + accumulated ss

theorem history_error (ss : List (Approx X Y Z)) {f g : Field X Y Z} {e : Rat}
    (he : 0 ≤ e) (h : Close f g e) :
    Close (ss.foldl (fun u s => s.run u) f) (conventional (ss.map Approx.step) g)
      (growth ss * e + accumulated ss) := by
  induction ss generalizing f g e with
  | nil => simpa only [growth, accumulated, Rat.one_mul, Rat.add_zero, conventional, List.map_nil, List.foldl_nil] using h
  | cons s ss ih =>
    have hnext : 0 ≤ s.gain * e + s.delta :=
      Rat.add_nonneg (Rat.mul_nonneg s.positive he) s.residual
    have next := ih hnext (forward_error s he h)
    rw [Rat.mul_add, ← Rat.mul_assoc, Rat.add_assoc] at next
    exact next

/-- Exact endpoint semantics. The primitive implementation must enclose
    the indicated lower and upper expressions on successful return. -/
structure Interval where
  lo : Rat
  hi : Rat

def Covers (p : Interval) (x : Rat) := p.lo ≤ x ∧ x ≤ p.hi

structure Outward where
  add : Interval → Interval → Interval
  mul : Interval → Interval → Interval
  lower : ∀ p q, (add p q).lo ≤ p.lo + q.lo
  upper : ∀ p q, p.hi + q.hi ≤ (add p q).hi
  corners : ∀ p q u v, (u = p.lo ∨ u = p.hi) → (v = q.lo ∨ v = q.hi) →
    Covers (mul p q) (u*v)

theorem add_covers (op : Outward) {p q : Interval} {x y : Rat}
    (a : Covers p x) (b : Covers q y) : Covers (op.add p q) (x+y) := by
  have := op.lower p q
  have := op.upper p q
  unfold Covers at *
  grind

theorem endpoint_covers {r p : Interval} {x y : Rat}
    (h : Covers p x) (lo : Covers r (p.lo*y)) (hi : Covers r (p.hi*y)) :
    Covers r (x*y) := by
  unfold Covers at *
  rcases Rat.le_total (a := 0) (b := y) with hy | hy
  · exact ⟨Rat.le_trans lo.1 (Rat.mul_le_mul_of_nonneg_right h.1 hy),
      Rat.le_trans (Rat.mul_le_mul_of_nonneg_right h.2 hy) hi.2⟩
  · have hn : 0 ≤ -y := by grind
    have h1 := Rat.mul_le_mul_of_nonneg_right h.1 hn
    have h2 := Rat.mul_le_mul_of_nonneg_right h.2 hn
    grind

theorem mul_covers (op : Outward) {p q : Interval} {x y : Rat}
    (a : Covers p x) (b : Covers q y) : Covers (op.mul p q) (x*y) := by
  apply endpoint_covers a
  all_goals
    rw [Rat.mul_comm]
    apply endpoint_covers b <;> rw [Rat.mul_comm] <;> apply op.corners <;> simp

/-- Leaves include input factors, weights, unit conversions and metadata
    constants. Repeated subexpressions may share the same enclosure. -/
inductive Formula where
  | leaf (x : Rat) (p : Interval) (valid : Covers p x)
  | add (a b : Formula)
  | mul (a b : Formula)

def evaluate : Formula → Rat
  | .leaf x _ _ => x
  | .add a b => evaluate a + evaluate b
  | .mul a b => evaluate a * evaluate b

def enclose (op : Outward) : Formula → Interval
  | .leaf _ p _ => p
  | .add a b => op.add (enclose op a) (enclose op b)
  | .mul a b => op.mul (enclose op a) (enclose op b)

theorem enclosed (op : Outward) (f : Formula) :
    Covers (enclose op f) (evaluate f) := by
  induction f with
  | leaf _ _ h => exact h
  | add _ _ a b => exact add_covers op a b
  | mul _ _ a b => exact mul_covers op a b

theorem width_error {p : Interval} {x y tol : Rat} (a : Covers p x) (b : Covers p y)
    (w : p.hi - p.lo ≤ tol) : Near x y tol := by
  unfold Covers Near at *
  grind

/-- The primitive bounds are attainable without extra rounding at exact
    rational endpoints. Rounding outward may only widen these intervals. -/
def hull (p q : Interval) : Interval :=
  ⟨min (min (p.lo*q.lo) (p.lo*q.hi)) (min (p.hi*q.lo) (p.hi*q.hi)),
   max (max (p.lo*q.lo) (p.lo*q.hi)) (max (p.hi*q.lo) (p.hi*q.hi))⟩

theorem hull_corners (p q : Interval) (x y : Rat)
    (a : x = p.lo ∨ x = p.hi) (b : y = q.lo ∨ y = q.hi) :
    Covers (hull p q) (x*y) := by
  unfold Covers hull
  grind

def rationalOutward : Outward where
  add p q := ⟨p.lo+q.lo,p.hi+q.hi⟩
  mul := hull
  lower _ _ := Rat.le_refl
  upper _ _ := Rat.le_refl
  corners := hull_corners

/-- Reciprocal bounds for derived weights and positive physical scales. -/
theorem inverse_order {x y : Rat} (hx : 0 < x) (h : x ≤ y) : y⁻¹ ≤ x⁻¹ := by
  have hy : 0 < y := by grind
  apply Rat.le_of_mul_le_mul_right _ hy
  rw [Rat.inv_mul_cancel _ (Rat.ne_of_gt hy)]
  have h' := Rat.mul_le_mul_of_nonneg_left h (Rat.le_of_lt (Rat.inv_pos.mpr hx))
  rwa [Rat.inv_mul_cancel _ (Rat.ne_of_gt hx)] at h'

theorem reciprocal_covers {p q : Interval} {x : Rat} (hx : Covers p x) (hp : 0 < p.lo)
    (lo : q.lo ≤ p.hi⁻¹) (hi : p.lo⁻¹ ≤ q.hi) : Covers q x⁻¹ := by
  have h : 0 < x := by unfold Covers at hx; grind
  exact ⟨Rat.le_trans lo (inverse_order h hx.2), Rat.le_trans (inverse_order hp hx.1) hi⟩

end Volume
