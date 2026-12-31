import Structures.Assembly

namespace Structures
variable {ι : Type}

-- First-order pairs also allow a changing right hand side, for example
-- mass-dependent gravity and boundary reactions after a section change.
def tangent (A dA : Op ι ι) (u du : V ι) := ax (A du) 1 (dA u)

theorem differentiated (A dA : Op ι ι) (u du df : V ι) :
    tangent A dA u du = df ↔ A du = ax df (-1) (dA u) := by
  unfold tangent
  constructor <;> intro h <;> funext i <;> have v := congrFun h i <;> unfold ax at * <;> grind

-- First-order coefficient of (A+t dA)(u+t du), with exact remainder.
theorem variation (A dA : Op ι ι) (u du : V ι) (t : Rat) (lin : Lin A) (dl : Lin dA) :
    ax (A (ax u t du)) t (dA (ax u t du)) =
      ax (ax (A u) t (tangent A dA u du)) (t*t) (dA du) := by
  rw [lin,dl]
  funext i
  unfold tangent ax
  grind

theorem compliance (s : List ι) (A : Op ι ι) (u du f b : V ι)
    (base : A u = f) (symm : dot s (A u) du = dot s u (A du))
    (fixed : A du = fun i => -(dot s b u)*b i) :
    dot s f du = -(dot s b u)^2 := by
  rw [← base,symm,fixed]
  have eq : (fun i => u i * (-(dot s b u)*b i)) =
      (fun i => -(dot s b u)*(b i*u i)) := by funext i; grind
  unfold dot at *
  rw [eq,scaled]
  grind

-- S27 differentiates with respect to one switch weight. A finite
-- difference is a separate calculation, even for the same endpoints.
theorem derivative (p q d dd : Rat) (nz : d ≠ 0) :
    let x := p+q/d
    let dx := -(dd*q)/(d*d)
    dx*d + (x-p)*dd = 0 := by
  have sq : d*d ≠ 0 := by
    intro h
    have e : d*d/d = 0*d/d := by rw [h,Rat.zero_mul]
    rw [Rat.mul_div_cancel nz,Rat.mul_div_cancel nz] at e
    exact nz e
  have a := division (-(dd*q)) _ sq
  have b := division q d nz
  dsimp only
  have e : (-(dd*q)/(d*d)*d + (p+q/d-p)*dd)*d = 0*d := by grind
  have k := congrArg (fun t => t/d) e
  simpa only [Rat.mul_div_cancel nz] using k

theorem finite_difference (p q a b : Rat) (ha : a ≠ 0) (hb : b ≠ 0) :
    ((p+q/a)-(p+q/b))*(a*b) = q*(b-a) := by
  have := division q a ha
  have := division q b hb
  grind

theorem per_mass (a b m n : Rat) (hm : 0 < m) (hn : 0 < n) :
    a/m ≤ b/n ↔ a*n ≤ b*m := by
  have ha := division a m (by grind)
  have hb := division b n (by grind)
  have hp := Rat.mul_pos hm hn
  constructor
  · intro e
    have := Rat.mul_le_mul_of_nonneg_right e (show 0 ≤ m*n by grind)
    grind
  · intro e
    by_cases k : a/m ≤ b/n
    · exact k
    · have lt := Rat.mul_lt_mul_of_pos_right (show b/n < a/m by grind) hp
      have left : b/n * (m*n) = b*m := by grind
      have right : a/m * (m*n) = a*n := by grind
      rw [left,right] at lt
      grind

-- Stable reduction by strict improvement. The accumulator occurs first.
def champion {α : Type} (value : α → Rat) (a : α) : List α → α
  | [] => a
  | b::xs => champion value (if value a < value b then b else a) xs

theorem best {α : Type} (v : α → Rat) (a : α) (xs : List α) :
    champion v a xs ∈ a::xs ∧ ∀ b ∈ a::xs, v b ≤ v (champion v a xs) := by
  induction xs generalizing a with
  | nil => simp [champion]
  | cons b xs ih =>
    rw [champion]
    split
    · obtain ⟨m,r⟩ := ih b
      have := r b (by simp)
      grind
    · obtain ⟨m,r⟩ := ih a
      have := r a (by simp)
      grind

theorem tie {α : Type} (v : α → Rat) (a : α) (xs : List α)
    (top : ∀ b ∈ xs, v b ≤ v a) : champion v a xs = a := by
  induction xs with
  | nil => rfl
  | cons b xs ih =>
    have h := top b (by simp)
    rw [champion,ite_eq_right (show ¬v a < v b by grind)]
    exact ih (fun c hc => top c (by simp [hc]))

-- The moving-load envelope and the scenario ranking consume every
-- observation. No candidate is dropped on the basis of a derivative.
theorem envelope {α : Type} (score direct : α → Rat) (xs : List α) (a : α)
    (exactValue : ∀ j, score j = direct j) :
    champion score a xs = champion direct a xs := by rw [funext exactValue]

theorem distributed (g L q : Rat) (p : g = q*L) :
    6*g+6*g = 12*q*L ∧ g*L-g*L = 0 := by rw [p]; constructor <;> grind

theorem self_weight (density area length gravity : Rat) :
    density*area*length*gravity = (density*area*gravity)*length := by grind

theorem adjoint (s : List ι) (A : Op ι ι) (ell v du rhs : V ι)
    (dual : ∀ z, dot s ell z = dot s v (A z))
    (variationSolve : A du = rhs) : dot s ell du = dot s v rhs := by
  rw [dual,variationSolve]

theorem adjoint_symmetric (s : List ι) (A : Op ι ι) (ell v : V ι)
    (symm : ∀ z, dot s (A v) z = dot s v (A z)) (solved : A v = ell) :
    ∀ z, dot s ell z = dot s v (A z) := by rw [← solved]; exact symm

theorem energies (s : List ι) (A : Op ι ι) (u f r : V ι)
    (balance : A u = ax f 1 r) :
    dot s u (A u) = dot s u f + dot s u r := by
  rw [balance,dot_ax,Rat.one_mul]

theorem fibre (E axial y z cy cz : Rat) :
    E*(axial-y*cy-z*cz) = E*axial-E*cy*y-E*cz*z := by grind

-- E times A, Iy, Iz or J (with constant material factors), or
-- density times area. Keep the second-order term for simultaneous edits.
theorem coefficient (scale e a de da h : Rat) :
    scale*(e+h*de)*(a+h*da) =
      scale*e*a + h*(scale*(de*a+e*da)) + h*h*(scale*de*da) := by grind

-- Fixed geometry, supports and selection. A stiffness derivative also
-- acts on the prescribed part of the displacement in the load derivative.
theorem lift_change {κ : Type} (K dK : Op ι ι) (P : Op ι κ) (lin : Lin P)
    (f df g : V ι) (h : Rat) :
    P (ax (ax f h df) (-1) (ax (K g) h (dK g))) =
      ax (P (ax f (-1) (K g))) h (P (ax df (-1) (dK g))) := by
  rw [lin,lin,lin,lin,lin]
  funext i
  unfold ax
  grind

-- At finite step h solve the perturbed system for the difference,
-- including the stiffness acting on the new displacement.
theorem finite_solve (A dA : Op ι ι) (lin : Lin A) (x y f df : V ι)
    (h : Rat) (base : A x = f) (alt : ax (A y) h (dA y) = ax f h df) :
    A (ax y (-1) x) = fun i => h*(df i-dA y i) := by
  rw [lin,base]
  funext i
  have := congrFun alt i
  unfold ax at *
  grind

theorem linear_read_change (s : List ι) (q dq x dx : V ι) (h : Rat) :
    dot s (ax q h dq) (ax x h dx) =
      dot s q x + h*(dot s q dx + dot s dq x) + h*h*dot s dq dx := by
  rw [dot_sym, dot_ax, dot_sym _ _ q, dot_sym _ _ dq, dot_ax, dot_ax]
  grind

-- Filter in ID order. The complete extrema are the equality fibres of
-- the maximum operation, including nonadjacent ties. Negate for minima.
def winners {α : Type} (v : α → Rat) (a : α) (xs : List α) :=
  (a::xs).filter (fun b => decide (v b = v (champion v a xs)))

theorem tied_maxima {α : Type} (v : α → Rat) (a : α) (xs : List α) (b : α) :
    b ∈ winners v a xs ↔ b ∈ a::xs ∧ ∀ c ∈ a::xs, v c ≤ v b := by
  have h := best v a xs
  simp only [winners,List.mem_filter,decide_eq_true_eq]
  constructor
  · intro ⟨hb,hv⟩
    exact ⟨hb,by rw [hv]; exact h.2⟩
  · intro ⟨hb,hi⟩
    have := hi _ h.1
    have := h.2 _ hb
    exact ⟨hb,by grind⟩

theorem eligible {α : Type} (ok : α → Bool) (v : α → Rat)
    (data : List α) (a : α) (xs : List α) (selected : data.filter ok = a::xs) :
    let c := champion v a xs
    c ∈ data ∧ ok c = true ∧ ∀ b ∈ data, ok b = true → v b ≤ v c := by
  have h := best v a xs
  rw [← selected] at h
  have m := List.mem_filter.mp h.1
  exact ⟨m.1,m.2,fun b hb pass => h.2 b (List.mem_filter.mpr ⟨hb,pass⟩)⟩

end Structures
