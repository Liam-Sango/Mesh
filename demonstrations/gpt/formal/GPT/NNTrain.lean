import GPT.NNLayers

namespace GPT.NN
variable {ι τ ρ : Type}

def norm2 (s : List ι) (g : V ι) := dot s g g
def clip (m : MathOps) (s : List ι) (limit : Rat) (x : V ι) : V ι :=
  let len := m.sqrt (norm2 s x)
  smul (if len > limit then limit / len else 1) x
theorem norm2_domain (s : List ι) (g : V ι) : 0 ≤ norm2 s g :=
  total_nonneg (fun _ _ => square_nonneg _)
theorem clip_small {m : MathOps} {s : List ι} {limit : Rat} {x : V ι}
    (h : m.sqrt (norm2 s x) ≤ limit) : clip m s limit x = x := by
  have no : ¬ m.sqrt (norm2 s x) > limit := by grind
  funext i
  simp [clip, no, smul]
theorem clip_large {m : MathOps} {s : List ι} {limit : Rat} {x : V ι}
    (pos : 0 < limit) (large : m.sqrt (norm2 s x) > limit)
    (sq : m.sqrt (norm2 s x) * m.sqrt (norm2 s x) = norm2 s x) :
    0 < limit / m.sqrt (norm2 s x) ∧ limit / m.sqrt (norm2 s x) < 1 ∧
      norm2 s (clip m s limit x) = limit * limit := by
  let len := m.sqrt (norm2 s x)
  have hlen : 0 < len := by unfold len; grind
  refine ⟨Rat.mul_pos pos (Rat.inv_pos.mpr hlen), (Rat.div_lt_iff hlen).mpr ?_, ?_⟩
  · rw [Rat.one_mul]; exact large
  · let a := limit / len
    have sc : clip m s limit x = smul a x := by simp [clip, large, a, len]
    have hs : norm2 s (smul a x) = (a*a) * norm2 s x := by
      unfold norm2 dot
      rw [← total_left]
      apply total_eq; intro i _
      unfold smul; grind
    have exactLen : a * len = limit := Rat.div_mul_cancel (nz hlen)
    rw [sc, hs, ← sq]
    change a*a * (len * len) = limit * limit
    grind
theorem clip_bound {m : MathOps} {s : List ι} {limit : Rat} {x : V ι}
    (pos : 0 < limit) (nonneg : 0 ≤ m.sqrt (norm2 s x))
    (sq : m.sqrt (norm2 s x) * m.sqrt (norm2 s x) = norm2 s x) :
    norm2 s (clip m s limit x) ≤ limit * limit := by
  by_cases h : m.sqrt (norm2 s x) > limit
  · rw [(clip_large pos h sq).2.2]; exact Rat.le_refl
  · have small : m.sqrt (norm2 s x) ≤ limit := by grind
    rw [clip_small small, ← sq]
    exact Rat.le_trans (Rat.mul_le_mul_of_nonneg_right small nonneg)
      (Rat.mul_le_mul_of_nonneg_left small (Rat.le_of_lt pos))

def beta1 : Rat := 9 / 10
def beta2 : Rat := 999 / 1000
def lr : Rat := 1 / 1000
def weightDecay : Rat := 1 / 100
def adamEps : Rat := 1 / 100000000
def ema (β old x : Rat) := β * old + (1 - β) * x
def corrected (β : Rat) (n : Nat) (v : Rat) := v / (1 - β^n)
def adam (m : MathOps) (t : Nat) (decay x g u v : Rat) : Rat × Rat × Rat :=
  let a := ema beta1 u g
  let b := ema beta2 v (g*g)
  let step := corrected beta1 (t+1) a / (m.sqrt (corrected beta2 (t+1) b) + adamEps)
  (x - lr * (step + decay*x), a, b)

/-- The inclusive count is positive even on the first optimizer call. -/
theorem correction_pos {β : Rat} (h : 0 < β) (lt : β < 1) (t : Nat) :
    0 < 1 - β^(t+1) := by
  rw [← Rat.lt_iff_sub_pos]
  induction t with
  | zero => simpa only [Nat.zero_add, Rat.pow_one] using lt
  | succ t ih =>
    have a := Rat.mul_lt_mul_of_pos_left lt (Rat.pow_pos (n := t+1) h)
    rw [Rat.mul_one] at a
    rw [Rat.pow_succ]
    grind
theorem corrections (t : Nat) : 0 < 1 - beta1^(t+1) ∧ 0 < 1 - beta2^(t+1) :=
  ⟨correction_pos (by decide +kernel) (by decide +kernel) t,
   correction_pos (by decide +kernel) (by decide +kernel) t⟩

theorem second_domain {v : Rat} (hv : 0 ≤ v) (g : Rat) (t : Nat) :
    0 ≤ ema beta2 v (g*g) ∧ 0 ≤ corrected beta2 (t+1) (ema beta2 v (g*g)) := by
  have h : 0 ≤ ema beta2 v (g*g) := Rat.add_nonneg
    (Rat.mul_nonneg (by decide +kernel) hv)
    (Rat.mul_nonneg (by decide +kernel) (square_nonneg g))
  exact ⟨h, Rat.mul_nonneg h (Rat.le_of_lt (Rat.inv_pos.mpr (corrections t).2))⟩
theorem adam_den {m : MathOps} {y : Rat} (h : 0 ≤ m.sqrt y) : 0 < m.sqrt y + adamEps := by
  have : 0 < adamEps := by decide +kernel
  grind

/-- Newest observation first. This is the independently expanded history
of each trainable coordinate, including the zero initial condition. -/
def geometric (β : Rat) : List Rat → Rat
  | [] => 0
  | g :: gs => (1 - β)*g + β*geometric β gs
def mass (β : Rat) : Nat → Rat
  | 0 => 0
  | t+1 => (1 - β) + β*mass β t
theorem geometric_mass (β : Rat) (t : Nat) : mass β t = 1 - β^t := by
  induction t with
  | zero => simp [mass, Rat.sub_self]
  | succ t ih => rw [mass, ih, Rat.pow_succ]; grind

def past1 (gs : List Rat) := geometric beta1 gs
def past2 (gs : List Rat) := geometric beta2 (gs.map (fun g => g*g))
def fromHistory (m : MathOps) (x : Rat) (gs : List Rat) :=
  let a := past1 gs / mass beta1 gs.length
  let b := past2 gs / mass beta2 gs.length
  ((1 - lr * weightDecay) * x - lr * (a / (m.sqrt b + adamEps)), past1 gs, past2 gs)
theorem adam_history (m : MathOps) (x g : Rat) (gs : List Rat) :
    adam m gs.length weightDecay x g (past1 gs) (past2 gs) =
      fromHistory m x (g::gs) := by
  have h₁ : past1 (g::gs) = ema beta1 (past1 gs) g := Rat.add_comm _ _
  have h₂ : past2 (g::gs) = ema beta2 (past2 gs) (g*g) := Rat.add_comm _ _
  simp only [fromHistory, h₁, h₂, List.length_cons, geometric_mass, adam, corrected,
    Prod.mk.injEq, and_true]
  grind
theorem first_step (m : MathOps) (x g : Rat) :
    (adam m 0 weightDecay x g 0 0).1 =
      (1 - lr*weightDecay)*x - lr * (g / (m.sqrt (g*g) + adamEps)) := by
  have one : ∀ (β z : Rat), 0 < 1 - β →
      corrected β 1 (ema β 0 z) = z := by
    intro β z h
    simp only [corrected, ema, Rat.mul_zero, Rat.zero_add, Rat.pow_one]
    rw [Rat.mul_comm]
    exact Rat.mul_div_cancel (nz h)
  simp only [adam, one beta1 g (by decide +kernel), one beta2 (g*g) (by decide +kernel)]
  grind

def trainStep (m : MathOps) (p : List ρ) (t : Nat) (w g u v : V ρ) :=
  let clipped := clip m p 1 g
  fun i => adam m t weightDecay (w i) (clipped i) (u i) (v i)
theorem train_history (m : MathOps) (p : List ρ) (t : Nat) (w g : V ρ)
    (history : ρ → List Rat) (count : ∀ i, (history i).length = t) (k : ρ) :
    trainStep m p t w g (fun i => past1 (history i)) (fun i => past2 (history i)) k =
      fromHistory m (w k) (clip m p 1 g k :: history k) := by
  rw [← adam_history, count]
  rfl

/-- Mean over all scored tokens. Grouping may be uneven. No per-group
division occurs before accumulation. -/
def batchMean {p : List ρ} (s : List ι) (f : ι → Node p) :=
  let z := Node.sum s f
  z.unary (mean s (fun i => (f i).x)) (s.length : Rat)⁻¹
theorem batch_mean_adj {p : List ρ} {s : List ι} (hs : s ≠ []) (f : ι → Node p)
    (d : V ρ) :
    0 < (s.length : Rat) ∧ mean s (fun i => (f i).push d) =
      dot p (vsum s (fun i => (f i).back ((s.length : Rat)⁻¹))) d := by
  refine ⟨width_pos hs, ?_⟩
  rw [dot_vsum]
  simp only [← Node.paired, mean, total_left]
  exact Rat.mul_comm _ _
theorem total_flatten (chunks : List (List ι)) (z : V ι) :
    total chunks.flatten z = total chunks (fun s => total s z) := by
  induction chunks with
  | nil => rfl
  | cons s ss ih =>
    rw [List.flatten_cons, total_cons, ← ih]
    simp [total, List.sum_append]
theorem accumulate {p : List ρ} (chunks : List (List ι)) (f : ι → Node p) :
    (batchMean chunks.flatten f).back 1 =
      vsum chunks (fun s => vsum s (fun i =>
        (f i).back ((chunks.flatten.length : Rat)⁻¹))) := by
  funext k
  simp only [batchMean, Node.unary, Node.sum, vsum, Rat.one_mul]
  exact total_flatten chunks _
theorem scaled_nll (m : MathOps) (ts : List τ) (s : List ι) (a : V τ)
    (x : τ → V ι) (target : τ → ι) (weights : V τ)
    (logExp : ∀ t ∈ ts, m.log (m.exp (x t (target t) - a t)) = x t (target t) - a t)
    (logDiv : ∀ t ∈ ts, m.log (prob m s (a t) (x t) (target t)) =
      m.log (m.exp (x t (target t) - a t)) - m.log (partition m s (a t) (x t))) :
    dot ts weights (fun t => loss m s (a t) (x t) (target t)) =
      -dot ts weights (fun t => m.log (prob m s (a t) (x t) (target t))) := by
  have h : ∀ y : Rat, -y = (-1)*y := by intro y; grind
  rw [h, dot, dot, ← total_left]
  apply total_eq; intro t ht
  rw [logDiv t ht, logExp t ht]; unfold loss; grind

def bpb (m : MathOps) (s : List ι) (nll : V ι) := mean s nll / m.log 2
def perplexity (m : MathOps) (s : List ι) (nll : V ι) := m.exp (mean s nll)
theorem validation {m : MathOps} {s : List ι} (hs : s ≠ []) (nll : V ι)
    (log2 : 0 < m.log 2) (inverse : m.log (m.exp (mean s nll)) = mean s nll) :
    bpb m s nll = mean s (fun i => nll i / m.log 2) ∧
    m.log (perplexity m s nll) * s.length = total s nll ∧
    bpb m s nll * m.log 2 = m.log (perplexity m s nll) := by
  unfold bpb perplexity
  rw [inverse]
  refine ⟨?_, ?_, Rat.div_mul_cancel (nz log2)⟩
  · simp only [mean, Rat.div_def, total_right]; grind
  · exact Rat.div_mul_cancel (nz (width_pos hs))
end GPT.NN
