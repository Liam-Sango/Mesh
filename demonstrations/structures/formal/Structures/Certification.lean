import Structures.Witness
import Structures.Numerics

namespace Structures
variable {ι : Type}

-- Write the rows of LᵀP in physical order. Check A = (LᵀP)ᵀ D (LᵀP)
-- by action on the basis. A verified back solve is a left inverse.
theorem pivot_pd (s : List ι) (A : Op ι ι) (rows : ι → V ι)
    (transpose undo : Op ι ι) (d : V ι)
    (covers : ∀ i, i ∈ s)
    (inverse : ∀ x, undo (mat s rows x) = x)
    (dual : ∀ x y, dot s x (transpose y) = dot s (mat s rows x) y)
    (factor : ∀ x, A x = transpose (fun i => d i * mat s rows x i))
    (positive : ∀ i ∈ s, 0 < d i) : PD s A := by
  apply bar_pd s s A rows d positive
  · intro x
    rw [factor,dual]
    apply total_ext
    intro i _
    unfold mat
    grind
  · intro x nz
    apply Classical.byContradiction
    intro none
    have vanishes : mat s rows x = (fun _ => 0) := by
      funext i
      exact Classical.byContradiction (fun ne => none ⟨i,covers i,ne⟩)
    have eq := inverse x
    rw [vanishes, ← zero_image (matrix_lin s rows), inverse] at eq
    exact nz eq.symm

-- An attained absolute bound, including an empty basis.
theorem peak_coord (s : List ι) (x : V ι) :
    ∃ d : Rat, 0 ≤ d ∧ (∀ i ∈ s, -d ≤ x i ∧ x i ≤ d) ∧
        (d = 0 ∨ ∃ i ∈ s, x i = d ∨ x i = -d) := by
  induction s with
  | nil => exact ⟨0, Rat.le_refl, by simp, Or.inl rfl⟩
  | cons i s ih =>
    obtain ⟨d, pos, bound, hit⟩ := ih
    by_cases hi : d < x i
    · refine ⟨x i, by grind, ?_, Or.inr ⟨i, by simp, Or.inl rfl⟩⟩
      intro j hj
      rcases List.mem_cons.mp hj with e | mem
      · grind
      · have := bound j mem
        grind
    by_cases lo : x i < -d
    · refine ⟨-x i, by grind, ?_, Or.inr ⟨i, by simp, Or.inr (by grind)⟩⟩
      intro j hj
      rcases List.mem_cons.mp hj with e | mem
      · grind
      · have := bound j mem
        grind
    refine ⟨d, pos, ?_, ?_⟩
    · intro j hj
      rcases List.mem_cons.mp hj with e | mem
      · grind
      · exact bound j mem
    · rcases hit with z | ⟨j,mem,hj⟩
      · exact Or.inl z
      · exact Or.inr ⟨j, by simp [mem], hj⟩

def row_abs (s : List ι) (a : V ι) := total s (fun i => if 0 ≤ a i then a i else -a i)

theorem two_sided_row (s : List ι) (a x : V ι) (d : Rat)
    (b : ∀ i ∈ s, -d ≤ x i ∧ x i ≤ d) :
    -(row_abs s a*d) ≤ dot s a x ∧ dot s a x ≤ row_abs s a*d := by
  refine ⟨?_,row_error s a x d b⟩
  have h := row_error s a (fun i => -x i) d (by
    intro i hi
    have := b i hi
    grind)
  have n : dot s a (fun i => -x i) = -dot s a x := by
    calc
      _ = total s (fun i => (-1)*(a i*x i)) := by
        apply total_ext
        intro i _
        grind
      _ = _ := by rw [scaled]; unfold dot; grind
  rw [n] at h
  unfold row_abs
  grind

-- The only error inputs are row bounds on the computed defect and on
-- the preconditioned residual. No assumption about the true error norm.
theorem error_box (s : List ι) (K M : Op ι ι) (linear : Lin K)
    (rows : ι → V ι) (f x trial : V ι) (solved : K x = f)
    (defect : ∀ v i, dot s (rows i) v = v i - M (K v) i)
    (r q bound : Rat) (stable : q < 1) (nonneg : 0 ≤ bound)
    (roundUp : r ≤ (1-q)*bound)
    (sums : ∀ i ∈ s, row_abs s (rows i) ≤ q)
    (gap : ∀ i ∈ s, -r ≤ M (ax f (-1) (K trial)) i ∧ M (ax f (-1) (K trial)) i ≤ r) :
    ∀ i ∈ s, trial i - bound ≤ x i ∧ x i ≤ trial i + bound := by
  let e := ax x (-1) trial
  obtain ⟨d,pos,box,hit⟩ := peak_coord s e
  have small : d ≤ bound := by
    rcases hit with z | ⟨i,mem,extreme⟩
    · exact z ▸ nonneg
    apply enclosure d r q bound stable _ roundUp
    have h := two_sided_row s (rows i) e d box
    have le := Rat.mul_le_mul_of_nonneg_right (sums i mem) pos
    have he : K e = ax f (-1) (K trial) := residual K linear x trial f solved
    rw [defect,he] at h
    have := gap i mem
    grind
  intro i hi
  have h := box i hi
  unfold e ax at h
  grind

-- A checked factor with positive pivots yields the unique original-order
-- solution. Intermediate vectors are in the permuted factor coordinates.
theorem factor_answer (s : List ι) (A P L D U : Op ι ι)
    (lin : Lin A) (positive : PD s A)
    (factor : ∀ x, P (A x) = L (D (U (P x)))) (back : ∀ x y, P x = P y → x = y)
    (x f : V ι) (v w : V ι) (forward : L v = P f) (diag : D w = v)
    (reverse : U (P x) = w) :
    A x = f ∧ ∀ y, A y = f → y = x := by
  have h := compose_factor factor back x f v w forward diag reverse
  exact ⟨h,fun _ hy => unique lin positive (hy.trans h.symm)⟩

-- One RHS is the new load after lifting the new support term. The
-- directions and the RHS are solved with the *old* operator.
theorem coupled_lift {ρ : Type} (s : List ι) (A : Op ι ι)
    (U W : Op ρ ι) (B : Op ι ρ) (la : Lin A) (lb : Lin B)
    (ld : ∀ z, A (W z) = U z)
    (lc : Lin (changed A U B)) (pd : PD s (changed A U B))
    (f lift u direct : V ι) (base : A u = ax f (-1) lift)
    (original : changed A U B direct = ax f (-1) lift)
    (z : V ρ) (small : ax z 1 (B (W z)) = B u) :
    ax u (-1) (W z) = direct :=
  unique lc pd ((woodbury A U W B la lb ld _ u base z small).trans original.symm)

-- Count an explicit sparse right-looking schedule. Retain the original
-- column as well as the divided multipliers. Each triangular trailing
-- update uses two operations, counted once per unordered pair.
def triangle : Nat → Nat
  | 0 => 0
  | k+1 => k+1 + triangle k

theorem trailing (k : Nat) : 2*triangle k = k*(k+1) := by
  induction k with
  | zero => rfl
  | succ k ih =>
    rw [triangle,Nat.mul_add,ih]
    grind

def factor_work (cols : List Nat) := (cols.map fun k => k + 2*triangle k).sum

theorem column_work (cols : List Nat) :
    factor_work cols = (cols.map fun k => k + k*(k+1)).sum := by
  simp only [factor_work,trailing]

theorem shared_loads (cols : List Nat) (extra : Nat) :
    (extra+1)*(factor_work cols + solveCost cols) =
      factor_work cols + (extra+1)*solveCost cols + extra*factor_work cols := by
  exact amortize _ _ _

-- The port read returns y. Compute a*y once and scale each component
-- by that value, without constructing the inverse or the new factor.
def restore_field (w : List Rat) (a y : Rat) : List Rat × Nat :=
  let scale := a*y
  (w.map (fun x => scale*x), 1+w.length)

theorem field_count (s : List ι) (w : V ι) (a y : Rat) :
    restore_field (s.map w) a y = (s.map (scaledShape w a y), 1+s.length) := by
  simp only [restore_field,List.map_map,List.length_map]
  have eq : (fun x => a*y*x) ∘ w = scaledShape w a y := by
    funext i
    simp only [Function.comp_apply,scaledShape,ax]
    grind
  rw [eq]

theorem field_comparison :
    4096*(12+2+1+1986) = 8196096 ∧
    11*8196096 < 95150080 ∧ 95150080 < 12*8196096 ∧
    3 + 4*2 < 12+2 := by decide

-- Direct sensitivities solve once per parameter. For one scalar target
-- reuse the primal factor and solve once for its adjoint. Both schedules
-- still pay for one derivative load and one dot product per parameter.
theorem adjoint_count (cols : List Nat) (remaining per : Nat) :
    (remaining+1)*(solveCost cols+per) =
    solveCost cols + (remaining+1)*per + remaining*solveCost cols := by
  exact amortize _ _ _


-- Build the second axis from an arbitrary nonparallel reference by
-- subtracting its projection. The third axis fixes the orientation.
theorem orthogonal_part (a b c x y z : Rat) (unit : a*a + b*b + c*c = 1) :
    let p := a*x + b*y + c*z
    a*(x-p*a) + b*(y-p*b) + c*(z-p*c) = 0 := by
  intro p
  have h := congrArg (fun u => p*u) unit
  change a*(x-p*a) + b*(y-p*b) + c*(z-p*c) = 0
  have hp : p = a*x+b*y+c*z := rfl
  grind

theorem normalize_axis (a b c x y z l : Rat) (pos : 0 < l)
    (length : a*a+b*b+c*c = l*l)
    (hx : x*l = a) (hy : y*l = b) (hz : z*l = c) :
    x*x+y*y+z*z = 1 := by
  have eq : (x*x+y*y+z*z)*(l*l) = 1*(l*l) := by
    rw [← hx, ← hy, ← hz] at length
    grind
  have div := congrArg (fun u => u/(l*l)) eq
  have nz : l*l ≠ 0 := by have := Rat.mul_pos pos pos; grind
  simpa only [Rat.mul_div_cancel nz] using div

theorem spatial_frame (a b c x y z : Rat)
    (u : a*a+b*b+c*c = 1) (v : x*x+y*y+z*z = 1)
    (p : a*x+b*y+c*z = 0) :
    let i := b*z-c*y
    let j := c*x-a*z
    let k := a*y-b*x
    a*i+b*j+c*k = 0 ∧ x*i+y*j+z*k = 0 ∧ i*i+j*j+k*k = 1 := by
  have lagrange : (b*z-c*y)^2+(c*x-a*z)^2+(a*y-b*x)^2 =
      (a*a+b*b+c*c)*(x*x+y*y+z*z)-(a*x+b*y+c*z)^2 := by grind
  rw [u,v,p] at lagrange
  dsimp only
  repeat constructor <;> grind

-- One elimination step. Signed interval bounds for both divisions and
-- the four product corners are supplied by Numerics. Iterate on the tail.
theorem two_pivots (a b c f g l d x y : Rat)
    (lower : l*a = b) (tail : d = c-l*b)
    (forward : d*y = g-l*f) (back : a*x = f-b*y) :
    a*x+b*y = f ∧ b*x+c*y = g := by
  have e := congrArg (fun t => l*t) back
  have h : b*x = l*(f-b*y) := by rw [← Rat.mul_assoc] at e; rw [lower] at e; exact e
  constructor <;> grind

end Structures
