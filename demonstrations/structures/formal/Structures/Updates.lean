import Structures.Linear

namespace Structures

variable {ι ρ : Type}

def edited (s : List ι) (A : Op ι ι) (b : V ι) (t : Rat) : Op ι ι :=
  fun x => ax (A x) (t*dot s b x) b

def correction (t g h : Rat) := -(t*g/(1+t*h))

theorem division (x y : Rat) (hy : y ≠ 0) : x/y*y = x := Rat.div_mul_cancel hy

theorem coeff (t g h : Rat) (safe : 1+t*h ≠ 0) :
    correction t g h * (1+t*h) = -(t*g) := by
  have := division (t*g) _ safe
  unfold correction
  grind

theorem rank_one {A : Op ι ι} {f u w b : V ι} (s : List ι) (lin : Lin A)
    (base : A u = f) (direction : A w = b) (t : Rat) (safe : 1+t*dot s b w ≠ 0) :
    edited s A b t (ax u (correction t (dot s b u) (dot s b w)) w) = f := by
  let z := correction t (dot s b u) (dot s b w)
  have c : z + t*(dot s b u + z*dot s b w) = 0 := by
    have := coeff t (dot s b u) _ safe
    unfold z
    grind
  change ax (A (ax u z w)) (t * dot s b (ax u z w)) b = f
  rw [lin,base,direction,dot_ax]
  funext i
  unfold ax
  grind

theorem direct_probe (s : List ι) (u w l : V ι) (t g h : Rat) :
    dot s l (ax u (correction t g h) w) =
      dot s l u - (t*g/(1+t*h))*dot s l w := by
  rw [dot_ax]
  unfold correction
  grind

theorem observable (q h g r t : Rat) (nz : h ≠ 0) (safe : 1+t*h ≠ 0) :
    q + correction t g h * r = (q - (g/h)*r) + ((g/h)*r)/(1+t*h) := by
  have a := coeff t g h safe
  have b := division g h nz
  have c := division ((g/h)*r) _ safe
  have eq : (q + correction t g h * r)*(1+t*h) =
      ((q - (g/h)*r) + ((g/h)*r)/(1+t*h))*(1+t*h) := by grind
  have ke := congrArg (fun x => x / (1+t*h)) eq
  simpa only [Rat.mul_div_cancel safe] using ke

theorem loss_mode {A : Op ι ι} (s : List ι) (w b : V ι) (t : Rat)
    (dir : A w = b) (loss : 1+t*dot s b w = 0) :
    edited s A b t w = fun _ => 0 := by
  unfold edited
  rw [dir]
  funext i
  unfold ax
  grind

-- Separate a displacement into a neutral part y and a multiple of w.
-- For h>0 choose a = dot b x / h. Positivity reduces to a single pivot.
theorem split_form (s : List ι) {A : Op ι ι} (lin : Lin A)
    (b w y : V ι) (t a : Rat) (dir : A w = b)
    (symm : dot s w (A y) = dot s y (A w)) (neutral : dot s b y = 0) :
    dot s (ax y a w) (edited s A b t (ax y a w)) =
      dot s y (A y) + a*a*dot s b w*(1+t*dot s b w) := by
  have yb := dot_sym s y b
  have wb := dot_sym s w b
  rw [dir] at symm
  unfold edited
  rw [lin,dir,dot_ax,dot_ax,dot_sym s (ax y a w) b,dot_ax,
      dot_sym s (ax y a w) (A y),dot_ax,dot_sym s (A y) y,dot_sym s (A y) w]
  grind

theorem stability {A : Op ι ι} {s : List ι} (lin : Lin A) (pos : PD s A)
    (b w : V ι) (t : Rat) (dir : A w = b) (h : 0 < dot s b w)
    (symm : ∀ y, dot s w (A y) = dot s y (A w)) :
    PD s (edited s A b t) ↔ 0 < 1+t*dot s b w := by
  constructor
  · intro hp
    have wn : w ≠ (fun _ => 0) := by
      intro z
      rw [z,zero_image lin] at dir
      rw [← dir,z] at h
      have z0 : ∀ l : List ι, dot l (fun _ => 0) (fun _ => 0) = 0 := by
        intro l
        induction l with
        | nil => rfl
        | cons i t ih => simp only [dot,total,List.map_cons,List.sum_cons] at *; rw [ih]; grind
      rw [z0] at h
      exact absurd h (by decide)
    have p := hp w wn
    unfold edited at p
    rw [dir,dot_ax,dot_sym s w b] at p
    have he : 0 < dot s b w * (1+t*dot s b w) := by grind
    apply Classical.byContradiction
    intro bad
    have := Rat.mul_le_mul_of_nonneg_left (show 1+t*dot s b w ≤ 0 by grind)
      (show 0 ≤ dot s b w by grind)
    grind
  · intro pivot x nz
    let a := dot s b x / dot s b w
    let y := ax x (-a) w
    have yh : dot s b y = 0 := by
      unfold y
      rw [dot_ax]
      have ha : a*dot s b w = dot s b x := division _ _ (by grind)
      grind
    have repr : ax y a w = x := by funext i; unfold y ax; grind
    rw [← repr,split_form s lin b w y t a dir (symm y) yh]
    have term := Rat.mul_pos h pivot
    have square : 0 ≤ a*a := by
      by_cases ha : 0 ≤ a
      · exact Rat.mul_nonneg ha ha
      · have hneg : 0 < -a := by grind
        have := Rat.mul_pos hneg hneg
        grind
    by_cases z : y = (fun _ => 0)
    · have an : a ≠ 0 := by
        intro az
        apply nz
        rw [← repr,z,az]
        funext i
        unfold ax
        grind
      have aa : 0 < a*a := by
        by_cases ha : 0 < a
        · exact Rat.mul_pos ha ha
        · have hneg : 0 < -a := by grind
          have := Rat.mul_pos hneg hneg
          grind
      have yp : dot s y (A y) = 0 := by
        rw [z, zero_image lin]
        suffices ∀ l : List ι, dot l (fun _ => 0) (fun _ => 0) = 0 from this s
        intro l
        induction l with
        | nil => rfl
        | cons i k ih =>
          simp only [dot,total,List.map_cons,List.sum_cons] at ih ⊢
          rw [ih]
          grind
      have := Rat.mul_pos aa term
      grind
    · have := Rat.mul_nonneg square (show 0 ≤ dot s b w * (1+t*dot s b w) by grind)
      have := pos y z
      grind

-- U maps coefficients to forces, B maps displacements to C Vᵀ x.
-- The small system needs no inverse of C itself.
def changed (A : Op ι ι) (U : Op ρ ι) (B : Op ι ρ) (x : V ι) :=
  ax (A x) 1 (U (B x))

theorem woodbury (A : Op ι ι) (U W : Op ρ ι) (B : Op ι ρ)
    (la : Lin A) (lb : Lin B) (ld : ∀ z, A (W z) = U z)
    (f u : V ι) (base : A u = f) (z : V ρ)
    (small : ax z 1 (B (W z)) = B u) :
    changed A U B (ax u (-1) (W z)) = f := by
  have comp : B (ax u (-1) (W z)) = z := by
    rw [lb,← small]
    funext i
    unfold ax
    grind
  unfold changed
  rw [comp,la,base,ld]
  funext i
  unfold ax
  grind

end Structures
