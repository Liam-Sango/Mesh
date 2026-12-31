import GPT.NNLayers

namespace GPT.NN
variable {ι τ ρ : Type}

/-- The C implementation reuses normalized activations in its covariance.
This is the same derivative as differentiating mean, variance and reciprocal. -/
theorem norm_back_loop {s : List ι} (hs : s ≠ []) (m : MathOps) (γ x g : V ι) (i : ι) :
    let r := invStd m s x
    let z := fun j => center s x j * r
    let w := fun j => g j * γ j
    normGrad m s γ x g i =
      r * (w i - mean s w - z i * mean s (fun j => w j * z j)) := by
  let r := invStd m s x
  let w := fun j => g j * γ j
  let c := center s x
  have zc : total s c = 0 := center_zero hs x
  have avg : mean s (fun j => w j * (c j * r)) =
      mean s (fun j => w j * c j) * r := by
    simp only [mean, ← Rat.mul_assoc, total_right]
    grind
  change r * w i - r*r*r * mean s (fun j => w j * c j) * c i -
      mean s (fun k => r * w k - r*r*r * mean s (fun j => w j * c j) * c k) =
    r * (w i - mean s w - c i * r * mean s (fun j => w j * (c j * r)))
  rw [avg]
  simp only [mean, total_sub, total_left, zc, Rat.mul_zero]
  grind

theorem softmax_zero {s : List τ} {p : V τ} (hp : total s p = 1) (g : V τ) :
    total s (softGrad s p g) = 0 := by
  calc
    _ = total s (fun t => p t * g t - p t * dot s p g) := by
      apply total_eq; intro t _; unfold softGrad; grind
    _ = _ := by rw [total_sub, total_right, hp, Rat.one_mul]; exact Rat.sub_self

theorem mix_adj (s : List ι) (ts : List τ) (v dv : τ → V ι) (p dp : V τ) (g : V ι) :
    dot s g (add (mix ts dp v) (mix ts p dv)) =
      dot ts (fun t => dot s g (v t)) dp +
      total ts (fun t => dot s (smul (p t) g) (dv t)) := by
  simp only [dot, add, mix, Rat.mul_add, total_add, ← total_left, ← total_right]
  rw [exchange s ts (fun i t => g i * (dp t * v t i)),
      exchange s ts (fun i t => g i * (p t * dv t i))]
  congr 1
  · apply total_eq; intro t _
    apply total_eq; intro i _
    grind
  · apply total_eq; intro t _
    apply total_eq; intro i _
    unfold smul
    grind

def scores (s : List ι) (scale : Rat) (q : V ι) (k : τ → V ι) : V τ :=
  fun t => scale * dot s q (k t)
def scorePush (s : List ι) (scale : Rat) (q dq : V ι) (k dk : τ → V ι) : V τ :=
  fun t => scale * (dot s dq (k t) + dot s q (dk t))
theorem score_adj (s : List ι) (ts : List τ) (scale : Rat) (q dq : V ι)
    (k dk : τ → V ι) (g : V τ) :
    dot ts g (scorePush s scale q dq k dk) =
      dot s (mix ts (smul scale g) k) dq +
      total ts (fun t => dot s (smul (scale * g t) q) (dk t)) := by
  have a : dot s (mix ts (smul scale g) k) dq =
      total ts (fun t => scale * g t * dot s dq (k t)) := by
    unfold dot mix smul
    simp only [← total_right, ← total_left]
    rw [exchange s ts (fun i t => scale * g t * k t i * dq i)]
    apply total_eq; intro t _
    apply total_eq; intro i _
    grind
  rw [a]
  simp only [dot_smul, ← total_add]
  apply total_eq; intro t _
  unfold scorePush
  grind

/-- One visible row, with a cotangent for every key/value use. No
assumption on the directional change of the stabilizing shift is needed. -/
theorem attend_adj {m : MathOps} {s : List ι} {ts : List τ} {scale a : Rat}
    {q : V ι} {k : τ → V ι} (hz : 0 < partition m ts a (scores s scale q k))
    (v : τ → V ι) (da : Rat) (dq : V ι) (dk dv : τ → V ι) (g : V ι) :
    let p := prob m ts a (scores s scale q k)
    let dp := fun t => (probJ m ts a da (scores s scale q k)
      (scorePush s scale q dq k dk) t).d
    let bar := softGrad ts p (fun t => dot s g (v t))
    dot s g (add (mix ts dp v) (mix ts p dv)) =
      (dot s (mix ts (smul scale bar) k) dq +
      total ts (fun t => dot s (smul (scale * bar t) q) (dk t))) +
      total ts (fun t => dot s (smul (p t) g) (dv t)) := by
  simp only
  rw [mix_adj, softmax_adj hz, score_adj]

def visible (t : Nat) := List.range (t+1)
theorem visible_iff (t u : Nat) : u ∈ visible t ↔ u ≤ t := by
  simp [visible, Nat.lt_succ_iff]
theorem visible_nonempty (t : Nat) : visible t ≠ [] := by
  have h := (visible_iff t t).mpr (Nat.le_refl _)
  exact List.ne_nil_of_mem h
theorem causal_mix (m : MathOps) (t : Nat) (a : Rat) {x x' : V Nat} {v v' : Nat → V ι}
    (hx : ∀ u, u ≤ t → x u = x' u) (hv : ∀ u, u ≤ t → v u = v' u) :
    mix (visible t) (prob m (visible t) a x) v =
      mix (visible t) (prob m (visible t) a x') v' := by
  have hz : partition m (visible t) a x = partition m (visible t) a x' := by
    apply total_eq; intro u hu
    unfold numer
    rw [hx u ((visible_iff t u).mp hu)]
  funext i
  apply total_eq; intro u hu
  have h := (visible_iff t u).mp hu
  unfold prob numer
  rw [hx u h, hv u h, hz]

/-- Swap the query-major edge traversal with the key-major accumulation.
The zero extension is only an algebraic device, never an input to exp. -/
theorem causal_back (n : Nat) (edge : Nat → Nat → V ι) (i : ι) :
    total (List.range n) (fun t => total (visible t) (fun u => edge t u i)) =
      total (List.range n) (fun u => total (List.range n)
        (fun t => if u ≤ t then edge t u i else 0)) := by
  rw [← exchange (List.range n) (List.range n)
    (fun t u => if u ≤ t then edge t u i else 0)]
  apply total_eq; intro t ht
  have h : t < n := List.mem_range.mp ht
  have extend : ∀ k, t < k →
      total (visible t) (fun u => edge t u i) =
      total (List.range k) (fun u => if u ≤ t then edge t u i else 0) := by
    intro k
    induction k with
    | zero => omega
    | succ k ih =>
      intro hk
      by_cases htk : t = k
      · subst k
        apply total_eq; intro u hu
        simp [(visible_iff t u).mp hu]
      · have hlt : t < k := by omega
        rw [ih hlt, List.range_succ]
        simp [total, List.sum_append, show ¬ k ≤ t by omega, Rat.add_zero]
  exact extend n h
end GPT.NN
