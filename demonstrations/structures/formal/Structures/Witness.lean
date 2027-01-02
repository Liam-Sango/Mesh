import Structures.Costs
import Structures.Session

namespace Structures

-- Null extension propagation in a 4 by 3 panel. With zero axial
-- strains, vertical ties identify station ordinates, and horizontal
-- members transport both rail translations to the next panel.
theorem panel (x y v a b u : Rat)
    (bottom : a-x = 0) (top : b-y = 0) (diagonal : 4*(b-x)+3*(u-v) = 0) :
    a=x ∧ b=y ∧ 3*(u-v)=4*(x-y) := by
  repeat constructor
  all_goals grind

theorem stationary (x y : Rat) (v : Nat → Rat) (n : Nat)
    (step : ∀ i < n, 3*(v (i+1)-v i) = 4*(x-y)) :
    3*(v n-v 0) = (n:Rat)*4*(x-y) := by
  induction n with
  | zero => simp; grind
  | succ i ih =>
    have p := ih (fun j h => step j (by omega))
    have q := step i (by omega)
    grind

theorem rollers (v : Nat → Rat) (y : Rat) (pin : v 0 = 0) (pier : v 8 = 0)
    (steps : ∀ i < 512, 3*(v (i+1)-v i) = 4*(0-y)) (j : Nat) (inSpan : j ≤ 512) :
    y = 0 ∧ v j = 0 := by
  have h := stationary 0 y v 8 (fun i k => steps i (by omega))
  have k := stationary 0 y v j (fun i l => steps i (by omega))
  have eq : y = 0 := by grind
  rw [eq] at k
  constructor <;> grind

-- Every bar has positive stiffness. Absence of a nonzero neutral motion
-- and the work identity imply the analytic positive-pivot premise.
theorem sum_pos {ε : Type} (es : List ε) (f : V ε)
    (nn : ∀ i ∈ es, 0 ≤ f i) (hit : ∃ i ∈ es, 0 < f i) : 0 < total es f := by
  have nonneg : ∀ xs : List ε, (∀ i ∈ xs, 0 ≤ f i) → 0 ≤ total xs f := by
    intro xs
    induction xs with
    | nil => intro; exact Rat.le_refl
    | cons x xs ih =>
      intro h
      have a := ih (fun i hi => h i (by simp [hi]))
      have b := h x (by simp)
      simp only [total,List.map_cons,List.sum_cons] at a ⊢
      grind
  induction es with
  | nil => simp at hit
  | cons x xs ih =>
    have h : ∀ i ∈ xs, 0 ≤ f i := fun i hi => nn i (by simp [hi])
    have v := nn x (by simp)
    have u := nonneg xs h
    obtain ⟨i,hi,good⟩ := hit
    simp only [total,List.map_cons,List.sum_cons] at u ⊢
    cases List.mem_cons.mp hi with
    | inl eq => subst i; grind
    | inr hi =>
      have a := ih h ⟨i,hi,good⟩
      unfold total at a
      grind

theorem bar_pd {ι ε : Type} (s : List ι) (es : List ε) (A : Op ι ι)
    (b : ε → V ι) (k : V ε) (kp : ∀ i ∈ es, 0 < k i)
    (energy : ∀ x, dot s x (A x) = total es (fun i => k i*(dot s (b i) x)^2))
    (rigid : ∀ x, x ≠ (fun _ => 0) → ∃ i ∈ es, dot s (b i) x ≠ 0) : PD s A := by
  intro x nz
  have sq : ∀ a : Rat, a ≠ 0 → 0 < a^2 := by
    intro a ne
    by_cases h : 0 < a
    · have := Rat.mul_pos h h
      grind
    · have q : 0 < -a := by grind
      have := Rat.mul_pos q q
      grind
  rw [energy]
  apply sum_pos
  · intro i hi
    by_cases z : dot s (b i) x = 0
    · rw [z]; grind
    · have := Rat.mul_pos (kp i hi) (sq _ z)
      grind
  · obtain ⟨i,hi,q⟩ := rigid x nz
    exact ⟨i,hi,Rat.mul_pos (kp i hi) (sq _ q)⟩

-- Concrete two-coordinate response with a nonzero off-diagonal.
def pair (x : V Bool) : V Bool := fun i => 2*x i - x (!i)
def unit : V Bool := fun i => if i then 0 else 1
def load : V Bool := fun i => if i then 1 else 0
def initial : V Bool := fun i => if i then 2/3 else 1/3
def direction : V Bool := fun i => if i then 1/3 else 2/3

theorem example_lin : Lin pair := by
  intro x a y
  funext i
  unfold pair ax
  grind

theorem example_edit :
    edited [false,true] pair unit 3 (ax initial (correction 3
      (dot [false,true] unit initial) (dot [false,true] unit direction)) direction) = load := by
  have h : pair initial = load := by funext i; cases i <;> decide +kernel
  have k : pair direction = unit := by funext i; cases i <;> decide +kernel
  exact rank_one _ example_lin h k _ (by decide +kernel)

theorem assembled_pd {ι ε : Type} (s : List ι) (es : List ε)
    (b : ε → V ι) (k : V ε) (kp : ∀ i ∈ es, 0 < k i)
    (rigid : ∀ x, x ≠ (fun _ => 0) → ∃ i ∈ es, dot s (b i) x ≠ 0) :
    PD s (mat s (addRows es (fun e => outer (k e) (b e)))) :=
  bar_pd s es _ b k kp (assembled_work s es b k) rigid

end Structures
