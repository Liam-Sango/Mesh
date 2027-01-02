import GPT.TensorFFN

/-! Exact first-order coefficients for polynomial paths. Requiring a polynomial
    remainder rules out hiding a change of slope in a singular remainder. -/
namespace GPT.Tensor
variable {n m d r : Nat}

inductive Polynomial : (Rat → Rat) → Prop
  | const (c : Rat) : Polynomial (fun _ => c)
  | var : Polynomial (fun t => t)
  | add {f g} : Polynomial f → Polynomial g → Polynomial (fun t => f t + g t)
  | mul {f g} : Polynomial f → Polynomial g → Polynomial (fun t => f t * g t)

def HasD (f : Rat → Rat) (x dx : Rat) :=
  ∃ g, Polynomial g ∧ ∀ t, f t = x + t*dx + t*t*g t

namespace HasD
variable {f g : Rat → Rat} {x y dx dy : Rat}

theorem line (x dx : Rat) : HasD (fun t => x + t*dx) x dx := by
  exact ⟨_, .const 0, fun _ => by grind⟩

theorem const (x : Rat) : HasD (fun _ => x) x 0 := by
  exact ⟨_, .const 0, fun _ => by grind⟩

theorem add (a : HasD f x dx) (b : HasD g y dy) :
    HasD (fun t => f t + g t) (x+y) (dx+dy) := by
  obtain ⟨p,hp,ep⟩ := a
  obtain ⟨q,hq,eq⟩ := b
  exact ⟨_, .add hp hq, fun t => by dsimp only; rw [ep,eq]; grind⟩

theorem mul (a : HasD f x dx) (b : HasD g y dy) :
    HasD (fun t => f t * g t) (x*y) (dx*y + x*dy) := by
  obtain ⟨p,hp,ep⟩ := a
  obtain ⟨q,hq,eq⟩ := b
  refine ⟨fun t => p t*y + x*q t + (dx + t*p t)*(dy + t*q t), ?_, ?_⟩
  · exact .add (.add (.mul hp (.const y)) (.mul (.const x) hq))
      (.mul (.add (.const dx) (.mul .var hp)) (.add (.const dy) (.mul .var hq)))
  · intro t
    dsimp only
    rw [ep,eq]
    grind

theorem scale (c : Rat) (a : HasD f x dx) :
    HasD (fun t => c*f t) (c*x) (c*dx) := by
  simpa only [Rat.zero_mul, Rat.zero_add] using (const c).mul a

theorem total {v : Rat → Vec n} {x dx : Vec n}
    (h : ∀ i, HasD (fun t => v t i) (x i) (dx i)) :
    HasD (fun t => sum (v t)) (sum x) (sum dx) := by
  induction n with
  | zero => exact const 0
  | succ n ih =>
    exact (h 0).add (ih (v := fun t => tl (v t)) (x := tl x) (dx := tl dx)
      (fun i => h i.succ))

theorem cartesian {v : Rat → Grid d n} {x dx : Grid d n}
    (h : ∀ i, HasD (fun t => v t i) (x i) (dx i)) :
    HasD (fun t => cube (v t)) (cube x) (cube dx) := by
  induction d with
  | zero => exact h ()
  | succ d ih =>
    simp only [cube]
    exact total (fun j => ih (v := fun t u => v t (j,u))
      (x := fun u => x (j,u)) (dx := fun u => dx (j,u)) (fun u => h (j,u)))

theorem dotD {u v : Rat → Vec n} {x dx y dy : Vec n}
    (a : ∀ i, HasD (fun t => u t i) (x i) (dx i))
    (b : ∀ i, HasD (fun t => v t i) (y i) (dy i)) :
    HasD (fun t => dot (u t) (v t)) (dot x y) (dot dx y + dot x dy) := by
  unfold dot
  rw [← sum_add]
  exact total (fun i => (a i).mul (b i))

end HasD

/-- Product of all coordinates except the indicated one. Requires no division. -/
def omitOne {d : Nat} (x : Vec d) : Vec d :=
  match d with
  | 0 => Fin.elim0
  | _+1 => Fin.cases (prod (tl x)) (fun i => x 0 * omitOne (tl x) i)

theorem product_slope (x dx : Vec (d+1)) :
    dot (omitOne x) dx =
    dx 0 * prod (tl x) + x 0 * dot (omitOne (tl x)) (tl dx) := by
  simp only [dot,sum,tl,omitOne,Fin.cases_zero]
  rw [Rat.mul_comm (prod _), ← sum_scale]
  exact congrArg (_ + ·) (sum_congr (fun i => Rat.mul_assoc ..))

theorem HasD.product {f : Rat → Vec d} {x dx : Vec d}
    (a : ∀ i, HasD (fun t => f t i) (x i) (dx i)) :
    HasD (fun t => prod (f t)) (prod x) (dot (omitOne x) dx) := by
  induction d with
  | zero => exact HasD.const 1
  | succ d ih =>
    rw [product_slope]
    exact (a 0).mul (ih (f := fun t => tl (f t)) (x := tl x)
      (dx := tl dx) (fun i => a i.succ))

def outer (q : Vec m) (k : Vec n) : Mat m n := fun i j => q i * k j

theorem outer_dual (A : Mat m n) (q : Vec m) (k : Vec n) :
    inner (outer q k) A = dot q (mv A k) := by
  simp only [inner,outer,dot,mv,← sum_scale]
  exact sum_congr (fun i => sum_congr (fun j => by grind))

def lineV {α : Type} (x dx : α → Rat) (t : Rat) : α → Rat := fun i => x i + t*dx i
def lineM (A dA : Mat m n) (t : Rat) : Mat m n := fun i => lineV (A i) (dA i) t

theorem bilinear_grad (A dA : Mat m n) (q dq : Vec m) (k dk : Vec n) :
    HasD (fun t => dot (lineV q dq t) (mv (lineM A dA t) (lineV k dk t)))
      (dot q (mv A k))
      (dot (mv A k) dq + (inner (outer q k) dA + dot (mv (tr A) q) dk)) := by
  have symm : dot (mv A k) dq = dot dq (mv A k) := sum_congr (fun _ => Rat.mul_comm ..)
  rw [symm, outer_dual, ← transpose]
  have merge : dot q (mv dA k) + dot q (mv A dk) =
      dot q (fun i => mv dA k i + mv A dk i) := by
    simp only [dot,Rat.mul_add,sum_add]
  rw [merge]
  apply HasD.dotD
  · exact fun i => HasD.line (q i) (dq i)
  · intro i
    exact HasD.dotD (u := fun t => lineM A dA t i) (v := lineV k dk)
      (fun j => HasD.line (A i j) (dA i j)) (fun j => HasD.line (k j) (dk j))

def moveA (A dA : Factors d n) (t : Rat) : Factors d n :=
  fun i => lineM (A i) (dA i) t

def moveB (x dx : Bundle d n) (t : Rat) : Bundle d n :=
  fun i => lineV (x i) (dx i) t

def beta (A : Factors d n) (q k : Bundle d n) (g : Rat) : Vec d :=
  fun i => (g * (1/256 : Rat)) * omitOne (fun j => dot (q j) (transform A k j)) i

def gradQ (A : Factors d n) (q k : Bundle d n) (g : Rat) : Bundle d n :=
  fun i j => beta A q k g i * transform A k i j

def gradK (A : Factors d n) (q k : Bundle d n) (g : Rat) : Bundle d n :=
  fun i j => beta A q k g i * mv (tr (A i)) (q i) j

def gradA (A : Factors d n) (q k : Bundle d n) (g : Rat) : Factors d n :=
  fun i j l => beta A q k g i * outer (q i) (k i) j l

theorem dot_scale (c : Rat) (x y : Vec n) :
    dot (fun j => c * x j) y = c * dot x y := by
  simp only [dot,← sum_scale,Rat.mul_assoc]

theorem inner_scale (c : Rat) (X Y : Mat m n) :
    inner (fun j l => c * X j l) Y = c * inner X Y := by
  simp only [inner,dot_scale,sum_scale]

/-- Reverse of the expanded score, for simultaneous directions and an arbitrary
    upstream scalar g. Coordinates with zero contractions are included. -/
theorem score_grad (A dA : Factors d n) (q dq k dk : Bundle d n) (g : Rat) :
    HasD (fun t => g * denseScore (moveA A dA t) (moveB q dq t) (moveB k dk t))
      (g * denseScore A q k)
      (sum fun i => dot (gradQ A q k g i) (dq i) +
        (inner (gradA A q k g i) (dA i) + dot (gradK A q k g i) (dk i))) := by
  simp only [← score_eq,score,← Rat.mul_assoc]
  let u : Vec d := fun i => dot (q i) (mv (A i) (k i))
  let v : Vec d := fun i => dot (mv (A i) (k i)) (dq i) +
    (inner (outer (q i) (k i)) (dA i) + dot (mv (tr (A i)) (q i)) (dk i))
  have h := HasD.scale (g * (1/256 : Rat)) (HasD.product
    (f := fun t i => dot (moveB q dq t i) (transform (moveA A dA t) (moveB k dk t) i))
    (x := u) (dx := v) (fun i => bilinear_grad (A i) (dA i) (q i) (dq i) (k i) (dk i)))
  have e : sum (fun i => dot (gradQ A q k g i) (dq i) +
      (inner (gradA A q k g i) (dA i) + dot (gradK A q k g i) (dk i))) =
      (g * (1/256 : Rat)) * dot (omitOne u) v := by
    unfold dot
    rw [← sum_scale]
    apply sum_congr
    intro i
    change dot (gradQ A q k g i) (dq i) + (inner (gradA A q k g i) (dA i) +
      dot (gradK A q k g i) (dk i)) = _
    unfold gradQ gradA gradK
    simp only [dot_scale,inner_scale,beta,transform,u,v]
    grind
  rw [e]
  exact h

/-- Shared coordinates receive the sum over all uses, including masked uses
    when their upstream scalar is zero. -/
theorem accumulate (W : Fin r → Bundle d n) (dx : Bundle d n) :
    sum (fun t => sum (fun i => dot (W t i) (dx i))) =
    sum (fun i => dot (fun j => sum (fun t => W t i j)) (dx i)) := by
  rw [sum_swap]
  simp only [dot,← sum_right]
  exact sum_congr (fun _ => sum_swap _)

theorem shared_key (A : Factors d n) (q : Fin r → Bundle d n)
    (k dk : Bundle d n) (g : Vec r) :
    HasD (fun t => sum fun h => g h * denseScore A (q h) (moveB k dk t))
      (sum fun h => g h * denseScore A (q h) k)
      (sum fun i => dot (fun j => sum fun h => gradK A (q h) k (g h) i j) (dk i)) := by
  rw [← accumulate (fun h => gradK A (q h) k (g h))]
  apply HasD.total
  intro h
  have b := score_grad A (fun _ _ _ => 0) (q h) (fun _ _ => 0) k dk (g h)
  unfold moveA moveB lineM lineV at b
  unfold moveB lineV
  simpa only [dot,inner,Rat.mul_zero,Rat.add_zero,
    sum_zero,Rat.zero_add] using b

theorem zero_safe :
    omitOne (fun i : Fin 2 => if i = 0 then 0 else 3) 0 = 3 ∧
    omitOne (fun _ : Fin 2 => 0) 0 = 0 := by decide +kernel

end GPT.Tensor
