import GPT.NNGraph

namespace GPT.NN
variable {ι κ τ ρ : Type}

/-- A repeated input lookup and the output projection contribute to the
same table, while each position receives its own residual cotangent. -/
theorem tied_adj [DecidableEq κ] {rows : List κ} (s : List ι) (ts : List τ)
    (idx : τ → κ) (nd : rows.Nodup) (valid : ∀ t ∈ ts, idx t ∈ rows)
    (W dW : κ → V ι) (dPos seed : τ → V ι) (x dx : V ι) (g : V κ) :
    total ts (fun t => dot s (seed t) (add (dW (idx t)) (dPos t))) +
      dot rows g (add (mat s dW x) (mat s W dx)) =
      total rows (fun j =>
        dot s (add (scatter ts idx seed j) (outer g x j)) (dW j)) +
      total ts (fun t => dot s (seed t) (dPos t)) +
      dot s (mat rows (transpose W) g) dx := by
  have split : ∀ a b c : V ι, dot s a (add b c) = dot s a b + dot s a c := by
    intros; simp only [dot, add, Rat.mul_add, total_add]
  rw [dense_adj]
  simp only [split, dot_add, total_add]
  rw [gather_adj s ts idx nd valid]
  grind

theorem gradient_components [DecidableEq ρ] (p : Axis ρ) (z : Node p.rows) :
    z.back 1 = fun k => z.push (hot k) := by
  funext k
  rw [Node.back_component p.unique (p.full k), Rat.one_mul]

/-- A full optimizer invocation on arbitrary nonempty microbatch chunks.
Every token receives the same reciprocal of the global token count. -/
theorem grouped_step [DecidableEq ρ] (p : Axis ρ) (m : MathOps) (t : Nat)
    (w u v : V ρ) (chunks : List (List ι)) (ne : chunks.flatten ≠ [])
    (z : ι → Node p.rows) :
    let g := vsum chunks (fun s => vsum s
      (fun i => (z i).back ((chunks.flatten.length : Rat)⁻¹)))
    0 < (chunks.flatten.length : Rat) ∧
    trainStep m p.rows t w g u v =
      trainStep m p.rows t w (fun k => mean chunks.flatten
        (fun i => (z i).push (hot k))) u v := by
  refine ⟨width_pos ne, ?_⟩
  rw [← accumulate, gradient_components]
  have h : (fun k => (batchMean chunks.flatten z).push (hot k)) =
      (fun k => mean chunks.flatten (fun i => (z i).push (hot k))) := by
    funext k
    exact Rat.mul_comm _ _
  rw [h]

/-- The loss has a unit reverse seed. This turns the previous equality
of directional derivatives into a literal matrix of parameter entries. -/
theorem reverse_transformer {D H R F C : Type} [DecidableEq D] [DecidableEq C]
    [DecidableEq ρ] (p : Axis ρ) {m : MathOps} (hm : Signs m) (s : Shape D H R F C)
    (net : Network (Node p.rows) D H R F C) (input target : Nat → C)
    {ts : List Nat} (ne : ts ≠ []) :
    let obj := Graph.objective hm s net input target ts
    obj.x = mean ts (fun t =>
      let y := Graph.forward m s net input t
      loss m s.vocab.rows (peak y s.vocab.rows) y (target t)) ∧
    obj.back 1 = (fun k => obj.push (hot k)) := by
  exact ⟨(Graph.transformer hm s net input target ne (fun _ => 0)).1,
    gradient_components p _⟩

theorem total_ge {s : List ι} {f : V ι} {j : ι} (hj : j ∈ s)
    (nonneg : ∀ i ∈ s, 0 ≤ f i) : f j ≤ total s f := by
  induction s with
  | nil => contradiction
  | cons k s ih =>
    have h : 0 ≤ f k := nonneg k (by simp)
    have tail : ∀ i ∈ s, 0 ≤ f i := fun i hi => nonneg i (by simp [hi])
    rw [total_cons]
    rcases List.mem_cons.mp hj with eq|hm
    · subst k; have := total_nonneg tail; grind
    · have := ih hm tail; grind

theorem stable_denominator {m : MathOps} (hm : Signs m) (zero : m.exp 0 = 1)
    {s : List ι} (ne : s ≠ []) (x : V ι) :
    1 ≤ partition m s (peak x s) x := by
  obtain ⟨i, hi, h⟩ := (stable_arguments x ne).1
  have bound := total_ge (f := numer m (peak x s) x) hi
    (fun _ _ => Rat.le_of_lt (hm.exp _))
  unfold numer at bound
  rw [h, zero] at bound
  exact bound

/-- Explicit power at each observation age. The recurrence for moments
has the same result without revisiting this list. -/
def aged (β : Rat) : Nat → List Rat → List Rat
  | _, [] => []
  | t, g :: gs => ((1-β) * β^t * g) :: aged β (t+1) gs
theorem aged_sum (β : Rat) (gs : List Rat) (t : Nat) :
    (aged β t gs).sum = β^t * geometric β gs := by
  induction gs generalizing t with
  | nil => simp [aged, geometric]
  | cons g gs ih =>
    rw [aged, List.sum_cons, ih, geometric, Rat.pow_succ]; grind
theorem adam_expanded (m : MathOps) (x g : Rat) (gs : List Rat) :
    let all := g::gs
    let a := (aged beta1 0 all).sum
    let b := (aged beta2 0 (all.map (fun z => z*z))).sum
    let u := a / mass beta1 all.length
    let v := b / mass beta2 all.length
    adam m gs.length weightDecay x g (past1 gs) (past2 gs) =
      ((1 - lr * weightDecay) * x - lr * (u / (m.sqrt v + adamEps)), a, b) := by
  rw [adam_history]
  simp only [fromHistory, past1, past2, aged_sum, Rat.pow_zero, Rat.one_mul]

namespace Worked

def two : Axis Bool := ⟨[false, true], by decide, by intro i; cases i <;> decide, by decide⟩
def one : Axis Unit := ⟨[()], by decide, by intro i; cases i; decide, by decide⟩
def row (x y : Rat) : V Bool := fun i => if i then y else x

/-- A finite ledger with exact rational square roots at the arguments used
below. exp and tanh are sampled at zero. log 2 stays symbolic. This extension
outside those inputs witnesses Signs, not a transcendental implementation. -/
def ledger (logTwo : Rat) : MathOps where
  exp _ := 1
  log x := if x = 2 then logTwo else 0
  tanh _ := 0
  sqrt x := if x = 0 then 0 else if x = 25 then 5 else
    if x = 121 / 4000000 then 11 / 2000 else 1

theorem signs (l : Rat) : Signs (ledger l) := by
  constructor
  · intro z; exact (by decide : (0 : Rat) < 1)
  · intro z hz
    simp only [ledger]
    split
    · grind
    · split
      · decide
      · split <;> decide +kernel

def token := Node.param two.rows two.unique (row 2 1) false (two.full false)
def pos := Node.param two.rows two.unique (row 2 1) true (two.full true)
def tied := token.times (token.plus pos)
theorem shared_table :
    tied.x = 6 ∧ tied.back 1 false = 5 ∧ tied.back 1 true = 2 ∧
    scatter [0,1] (fun _ => false) (fun t => row t 1) false true = 2 := by
  decide +kernel

theorem normalized :
    let x := row (-9/2000) (9/2000)
    let m := ledger 0
    let arg := variance two.rows x + epsilon
    m.sqrt arg * m.sqrt arg = arg ∧
    norm m two.rows (row 1 1) (row 0 0) x false = -9 / 11 ∧
    norm m two.rows (row 1 1) (row 0 0) x true = 9 / 11 ∧
    (geluJ m ⟨0, 1⟩).d = 1/2 := by
  decide +kernel

theorem tied_scores (l : Rat) :
    let m := ledger l
    let q := row 2 (-1)
    let k := fun _ : Bool => row 1 2
    let v := fun i : Bool => if i then row 8 6 else row 2 4
    let y := attend m two.rows two.rows 1 0 q k v
    y false = 5 ∧ y true = 5 ∧
      (lossJ m two.rows 0 7 (row 0 0) (row 1 0) true).d = 1/2 ∧
      loss m two.rows 0 (row 0 0) true = l := by
  refine ⟨?_, ?_, ?_, ?_⟩
  · change attend (ledger 0) two.rows two.rows 1 0 (row 2 (-1))
      (fun _ => row 1 2) (fun i : Bool => if i then row 8 6 else row 2 4) false = 5
    decide +kernel
  · change attend (ledger 0) two.rows two.rows 1 0 (row 2 (-1))
      (fun _ => row 1 2) (fun i : Bool => if i then row 8 6 else row 2 4) true = 5
    decide +kernel
  · change (lossJ (ledger 0) two.rows 0 7 (row 0 0) (row 1 0) true).d = 1/2
    decide +kernel
  · have hz : partition (ledger l) two.rows 0 (row 0 0) = 2 := by
      change partition (ledger 0) two.rows 0 (row 0 0) = 2
      decide +kernel
    unfold loss
    rw [hz]
    simp only [ledger, row]
    simp [Rat.zero_add, Rat.sub_eq_add_neg, Rat.add_zero]

theorem optimizer :
    let m := ledger 0
    let g := clip m two.rows 1 (row 3 4)
    let step := adam m 0 weightDecay 0 1 0 0
    g false = 3/5 ∧ g true = 4/5 ∧ norm2 two.rows g = 1 ∧
    clip m two.rows 1 (row 0 0) false = 0 ∧
    step = (-100000/100000001, 1/10, 1/1000) := by
  decide +kernel

/-- A tiny graph with a shared trainable token row, one head and a block.
At these parameters the branch projections vanish, leaving the skip path.
The other examples independently exercise a nonzero attention mixture. -/
def shape : Shape Bool Unit Unit Bool Bool := ⟨two, one, one, two, two⟩
def fixed (x : Rat) := Node.const two.rows x
def block : Block (Node two.rows) Bool Unit Unit Bool where
  γ₁ _ := fixed 1
  b₁ _ := fixed 0
  query _ _ _ := fixed 0
  key _ _ _ := fixed 0
  value _ _ _ := fixed 0
  output _ _ := fixed 0
  γ₂ _ := fixed 1
  b₂ _ := fixed 0
  up _ _ := fixed 0
  down _ _ := fixed 0
def model : Network (Node two.rows) Bool Unit Unit Bool Bool where
  token _ i := Node.param two.rows two.unique (row (-9/2000) (9/2000)) i (two.full i)
  position _ _ := fixed 0
  blocks := [block]
  γ _ := fixed 1
  b _ := fixed 0
theorem one_block (l : Rat) :
    let z := Graph.objective (signs l) shape model (fun _ => false) (fun _ => true) [0,1]
    z.back 1 false = z.push (hot false) := by
  exact congrFun (reverse_transformer two (signs l) shape model (fun _ => false)
    (fun _ => true) (ts := [0,1]) (by decide)).2 false

/-- l stands for log 2. Only the listed finite inverse and ratio identities
are used. There is no claim about transcendental functions on all of ℚ. -/
def pairOps (l : Rat) : MathOps :=
  { ledger l with
    exp := fun x => if x = l then 2 else 1
    log := fun x => if x = 2 then l else if x = 1/2 then -l else 0 }
theorem validation_pair (l : Rat) (hl : 0 < l) :
    let m := pairOps l
    let nll := fun _ : Bool => loss m two.rows 0 (row 0 0) true
    bpb m two.rows nll = 1 ∧ perplexity m two.rows nll = 2 ∧
    m.log (prob m two.rows 0 (row 0 0) true) = -l := by
  have nl : (0 : Rat) ≠ l := (nz hl).symm
  have hz : partition (pairOps l) two.rows 0 (row 0 0) = 2 := by
    simp [partition, numer, two, total_cons, total_nil, row, pairOps,
      Rat.sub_self, nl]
    decide +kernel
  have mean₀ : mean two.rows (fun _ => loss (pairOps l) two.rows 0 (row 0 0) true) = l := by
    have he : loss (pairOps l) two.rows 0 (row 0 0) true = l := by
      unfold loss
      rw [hz]
      simp [pairOps, row, Rat.zero_add, Rat.sub_eq_add_neg, Rat.add_zero]
    simp only [mean, he, total_const]
    rw [Rat.mul_comm _ l, Rat.mul_assoc, Rat.mul_inv_cancel _ (nz (width_pos two.nonempty)),
        Rat.mul_one]
  dsimp only
  unfold bpb perplexity prob
  rw [mean₀, hz]
  have ne : (2 : Rat)⁻¹ ≠ 2 := by decide +kernel
  simp [pairOps, numer, row, nl, ne, Rat.sub_self, Rat.div_def, Rat.mul_inv_cancel _ (nz hl)]

end Worked
end GPT.NN
