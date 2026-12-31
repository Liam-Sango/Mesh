import GPT.NNBase

namespace GPT.NN
variable {ι κ τ ρ : Type}

def alpha : Rat := 7978845608028654 / 10000000000000000
def cubic : Rat := 44715 / 1000000
def epsilon : Rat := 1 / 100000

def geluArg (x : Rat) := alpha * (x + cubic * x^3)
def gelu (m : MathOps) (x : Rat) := (1/2 : Rat) * x * (1 + m.tanh (geluArg x))
def geluSlope (m : MathOps) (x : Rat) :=
  let h := m.tanh (geluArg x)
  (1/2 : Rat) * (1 + h + x * (1 - h*h) * alpha * (1 + 3*cubic*x*x))
def geluJ (m : MathOps) (z : J) :=
  let cube := J.times (J.times z z) z
  let u := J.times (J.const alpha) (J.plus z (J.times (J.const cubic) cube))
  J.times (J.times (J.const (1/2)) z) (J.plus (J.const 1) (J.th m u))

theorem gelu_jet (m : MathOps) (x dx : Rat) :
    geluJ m ⟨x, dx⟩ = ⟨gelu m x, geluSlope m x * dx⟩ := by
  simp only [geluJ, gelu, geluArg, geluSlope, J.plus, J.times, J.const, J.th,
    Rat.pow_succ, Rat.pow_zero, Rat.one_mul, J.mk.injEq]
  constructor
  · trivial
  · grind

def mean (s : List ι) (x : V ι) : Rat := total s x * (s.length : Rat)⁻¹
def center (s : List ι) (x : V ι) : V ι := fun i => x i - mean s x
def variance (s : List ι) (x : V ι) :=
  mean s (fun i => center s x i * center s x i)
def invStd (m : MathOps) (s : List ι) (x : V ι) :=
  (m.sqrt (variance s x + epsilon))⁻¹
def norm (m : MathOps) (s : List ι) (γ b x : V ι) : V ι :=
  fun i => γ i * (center s x i * invStd m s x) + b i

theorem center_zero {s : List ι} (hs : s ≠ []) (x : V ι) :
    total s (center s x) = 0 := by
  unfold center mean
  rw [total_sub, total_const, ← Rat.mul_assoc, Rat.mul_comm (s.length : Rat),
    Rat.mul_assoc, Rat.mul_inv_cancel _ (nz (width_pos hs)), Rat.mul_one, Rat.sub_self]
theorem variance_domain {s : List ι} (hs : s ≠ []) (x : V ι) :
    0 < variance s x + epsilon := by
  have h := Rat.mul_nonneg
    (total_nonneg (s := s) (f := fun i => center s x i * center s x i)
      (fun _ _ => square_nonneg _)) (Rat.le_of_lt (Rat.inv_pos.mpr (width_pos hs)))
  have e : 0 < epsilon := by decide +kernel
  unfold variance mean
  grind
theorem center_adj (s : List ι) (g dx : V ι) :
    dot s g (center s dx) = dot s (center s g) dx := by
  have submul : ∀ a b c : Rat, (a - b) * c = a*c - b*c := by intros; grind
  have mulsub : ∀ a b c : Rat, a * (b - c) = a*b - a*c := by intros; grind
  simp only [dot, center, mulsub, submul, total_sub, total_right, total_left, mean]
  grind

def varianceJ (s : List ι) (x dx : V ι) :=
  let c := fun i => J.minus ⟨x i, dx i⟩ ⟨mean s x, mean s dx⟩
  J.times (J.sum s (fun i => J.times (c i) (c i))) (J.const (s.length : Rat)⁻¹)
theorem variance_jet (s : List ι) (x dx : V ι) :
    varianceJ s x dx =
      ⟨variance s x, 2 * dot s (center s x) (center s dx) * (s.length : Rat)⁻¹⟩ := by
  simp only [varianceJ, J.minus, J.sum, J.const, J.times, Rat.mul_zero, Rat.add_zero]
  have twice : ∀ a b : Rat, a*b + b*a = 2*(b*a) := by intros; grind
  simp only [twice, total_left]
  rfl
def normJ (m : MathOps) (s : List ι) (γ b x dγ db dx : V ι) (i : ι) : J :=
  let den := J.root m (J.plus (varianceJ s x dx) (J.const epsilon))
  let c := J.minus ⟨x i, dx i⟩ ⟨mean s x, mean s dx⟩
  J.plus (J.times ⟨γ i, dγ i⟩ (J.times c (J.recip den))) ⟨b i, db i⟩
def normGrad (m : MathOps) (s : List ι) (γ x g : V ι) : V ι :=
  let r := invStd m s x
  let c := center s x
  let w := fun i => g i * γ i
  center s (fun i => r * w i - (r*r*r * mean s (fun j => w j * c j)) * c i)
def gainGrad (m : MathOps) (s : List ι) (x g : V ι) : V ι :=
  fun i => g i * (center s x i * invStd m s x)
theorem norm_value (m : MathOps) (s : List ι) (γ b x dγ db dx : V ι) (i : ι) :
    (normJ m s γ b x dγ db dx i).x = norm m s γ b x i := rfl

private theorem affine_sum (s : List ι) (c dc γ dγ db g : V ι) (r dr : Rat) :
    total s (fun i => g i * (dγ i * (c i * r) +
        γ i * (dc i * r + c i * dr) + db i)) =
      dot s (fun i => g i * (c i * r)) dγ + dot s g db +
      (r * dot s (fun i => g i * γ i) dc + dr * dot s (fun i => g i * γ i) c) := by
  simp only [dot, ← total_left, ← total_add]
  apply total_eq; intro i _
  grind

theorem norm_adj (m : MathOps) (s : List ι) (γ b x dγ db dx g : V ι) :
    dot s g (fun i => (normJ m s γ b x dγ db dx i).d) =
      dot s (gainGrad m s x g) dγ + dot s g db + dot s (normGrad m s γ x g) dx := by
  simp only [normJ, variance_jet, J.plus, J.root, J.const, J.times, J.minus, J.recip,
    Rat.add_zero]
  rw [dot]
  erw [affine_sum s (center s x) (center s dx) γ dγ db g (invStd m s x)]
  unfold normGrad
  simp only
  rw [← center_adj s _ dx]
  have submul : ∀ a b c : Rat, (a - b) * c = a*c - b*c := by intros; grind
  simp only [dot, gainGrad, submul, total_sub, Rat.mul_assoc, total_left, invStd, mean]
  grind

def numer (m : MathOps) (shift : Rat) (x : V ι) : V ι := fun i => m.exp (x i - shift)
def partition (m : MathOps) (s : List ι) (shift : Rat) (x : V ι) :=
  total s (numer m shift x)
def prob (m : MathOps) (s : List ι) (shift : Rat) (x : V ι) : V ι :=
  fun i => numer m shift x i / partition m s shift x
def loss (m : MathOps) (s : List ι) (shift : Rat) (x : V ι) (target : ι) :=
  shift + m.log (partition m s shift x) - x target
def attend (m : MathOps) (s : List ι) (visible : List τ) (scale shift : Rat)
    (q : V ι) (k v : τ → V ι) : V ι :=
  let x := fun t => scale * dot s q (k t)
  let z := partition m visible shift x
  fun i => total visible (fun t => (m.exp (x t - shift) / z) * v t i)

theorem attend_eq_mix (m : MathOps) (s : List ι) (visible : List τ) (scale shift : Rat)
    (q : V ι) (k v : τ → V ι) :
    attend m s visible scale shift q k v =
      mix visible (prob m visible shift (fun t => scale * dot s q (k t))) v := rfl

theorem partition_pos {m : MathOps} {s : List ι} {a : Rat} {x : V ι}
    (hs : s ≠ []) (h : ∀ i ∈ s, 0 < m.exp (x i - a)) :
    0 < partition m s a x := total_pos hs h
theorem prob_mass {m : MathOps} {s : List ι} {a : Rat} {x : V ι}
    (hz : 0 < partition m s a x) :
    total s (prob m s a x) = 1 := by
  unfold prob
  rw [show (fun i => numer m a x i / partition m s a x) =
    (fun i => numer m a x i * (partition m s a x)⁻¹) from rfl, total_right]
  exact Rat.mul_inv_cancel _ (nz hz)
theorem prob_pos {m : MathOps} {s : List ι} {a : Rat} {x : V ι} {i : ι}
    (hz : 0 < partition m s a x) (hi : 0 < m.exp (x i - a)) :
    0 < prob m s a x i := Rat.mul_pos hi (Rat.inv_pos.mpr hz)

/-- Shift stability is local to this row. No nontrivial rational exponential
satisfying transcendental identities everywhere is postulated. -/
theorem shift_stable {m : MathOps} {s : List ι} {a c : Rat} {x : V ι}
    (hc : 0 < c) (rebase : ∀ i ∈ s, m.exp (x i) = c * m.exp (x i - a)) :
    total s (fun i => m.exp (x i)) = c * partition m s a x ∧
    ∀ i ∈ s, prob m s a x i = m.exp (x i) / total s (fun j => m.exp (x j)) := by
  have hz : total s (fun i => m.exp (x i)) = c * partition m s a x := by
    unfold partition
    rw [← total_left]
    exact total_eq rebase
  refine ⟨hz, ?_⟩
  intro i hi
  rw [hz, rebase i hi, Rat.div_def, Rat.inv_mul_rev]
  change numer m a x i * (partition m s a x)⁻¹ =
    c * numer m a x i * ((partition m s a x)⁻¹ * c⁻¹)
  have e := Rat.mul_inv_cancel _ (nz hc)
  grind
theorem loss_stable {m : MathOps} {s : List ι} {a c : Rat} {x : V ι}
    (hc : 0 < c) (rebase : ∀ i ∈ s, m.exp (x i) = c * m.exp (x i - a))
    (logScale : m.log (c * partition m s a x) = a + m.log (partition m s a x))
    (target : ι) :
    loss m s a x target = m.log (total s (fun i => m.exp (x i))) - x target := by
  rw [(shift_stable hc rebase).1, logScale]
  rfl

def numeratorJ (m : MathOps) (a da : Rat) (x dx : V ι) (i : ι) :=
  J.exponential m (J.minus ⟨x i, dx i⟩ ⟨a, da⟩)
def partitionJ (m : MathOps) (s : List ι) (a da : Rat) (x dx : V ι) :=
  J.sum s (numeratorJ m a da x dx)
def probJ (m : MathOps) (s : List ι) (a da : Rat) (x dx : V ι) (i : ι) :=
  J.times (numeratorJ m a da x dx i) (J.recip (partitionJ m s a da x dx))
def lossJ (m : MathOps) (s : List ι) (a da : Rat) (x dx : V ι) (target : ι) :=
  J.minus (J.plus ⟨a, da⟩ (J.logarithm m (partitionJ m s a da x dx))) ⟨x target, dx target⟩

theorem log_partition_jet {m : MathOps} {s : List ι} {a : Rat} {x : V ι}
    (hz : 0 < partition m s a x) (da : Rat) (dx : V ι) :
    (partition m s a x)⁻¹ * (partitionJ m s a da x dx).d =
      dot s (prob m s a x) dx - da := by
  calc
    _ = total s (fun i => prob m s a x i * dx i - prob m s a x i * da) := by
      change _ * total s (fun i => numer m a x i * (dx i - da)) = _
      rw [← total_left]
      apply total_eq; intro i _
      unfold prob
      rw [Rat.div_def]
      grind
    _ = _ := by rw [total_sub, total_right, prob_mass hz, Rat.one_mul]; rfl

theorem softmax_jet {m : MathOps} {s : List ι} {a : Rat} {x : V ι}
    (hz : 0 < partition m s a x) (da : Rat) (dx : V ι) (i : ι) :
    probJ m s a da x dx i =
      ⟨prob m s a x i, prob m s a x i * (dx i - dot s (prob m s a x) dx)⟩ := by
  have h := log_partition_jet hz da dx
  apply J.mk.injEq .. |>.mpr
  constructor
  · rfl
  · change numer m a x i * (dx i - da) * (partition m s a x)⁻¹ +
      numer m a x i * (-((partition m s a x)⁻¹ * (partition m s a x)⁻¹) *
        (partitionJ m s a da x dx).d) =
        numer m a x i * (partition m s a x)⁻¹ * (dx i - dot s (prob m s a x) dx)
    grind

def softGrad (s : List ι) (p g : V ι) : V ι := fun i => p i * (g i - dot s p g)
theorem softmax_adj {m : MathOps} {s : List ι} {a : Rat} {x : V ι}
    (hz : 0 < partition m s a x) (da : Rat) (dx g : V ι) :
    dot s g (fun i => (probJ m s a da x dx i).d) =
      dot s (softGrad s (prob m s a x) g) dx := by
  simp only [softmax_jet hz]
  let p := prob m s a x
  calc
    _ = total s (fun i => p i * g i * dx i - (p i * g i) * dot s p dx) := by
      apply total_eq; intro i _
      unfold p
      grind
    _ = total s (fun i => p i * g i * dx i - (p i * dx i) * dot s p g) := by
      rw [total_sub, total_sub, total_right, total_right]
      unfold dot; grind
    _ = _ := by
      apply total_eq; intro i _
      unfold softGrad p
      grind

theorem loss_jet [DecidableEq ι] {m : MathOps} {s : List ι} {a : Rat} {x : V ι}
    (hz : 0 < partition m s a x) (nd : s.Nodup) {j : ι} (hj : j ∈ s)
    (da : Rat) (dx : V ι) :
    lossJ m s a da x dx j = ⟨loss m s a x j,
      dot s (fun i => prob m s a x i - hot j i) dx⟩ := by
  apply J.mk.injEq .. |>.mpr
  constructor
  · rfl
  · change da + (partition m s a x)⁻¹ * (partitionJ m s a da x dx).d - dx j = _
    rw [log_partition_jet hz]
    have hh : dot s (fun i => prob m s a x i - hot j i) dx =
        dot s (prob m s a x) dx - dot s (hot j) dx := by
      unfold dot
      rw [← total_sub]; apply total_eq; intro i _; grind
    rw [hh, dot_hot nd hj]
    grind
end GPT.NN
