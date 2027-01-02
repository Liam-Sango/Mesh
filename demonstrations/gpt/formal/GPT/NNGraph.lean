import GPT.NNAttention
import GPT.NNTrain

/-! Composition over a single parameter address space. The reverse interpreter
may repeat a pull at fan-out. Node.shared_component allows one accumulated
pull per address instead. The independent value interpretation uses plain rows. -/
namespace GPT.NN
variable {ι κ τ ρ H R D F C : Type}

structure Axis (ι : Type) where
  rows : List ι
  unique : rows.Nodup
  full : ∀ i, i ∈ rows
  nonempty : rows ≠ []

def peak (x : V ι) : List ι → Rat
  | [] => 0
  | [i] => x i
  | i::j::s => let r := peak x (j::s); if x i < r then r else x i

theorem peak_max (x : V ι) {s : List ι} (hs : s ≠ []) :
    (∃ i ∈ s, x i = peak x s) ∧ (∀ i ∈ s, x i ≤ peak x s) := by
  induction s with
  | nil => contradiction
  | cons i s ih =>
    cases s with
    | nil => simp [peak]
    | cons j s =>
      obtain ⟨⟨k, hk, ek⟩, upper⟩ := ih (by simp)
      rw [peak]
      split
      · refine ⟨⟨k, List.mem_cons_of_mem _ hk, ek⟩, ?_⟩
        intro u hu
        rcases List.mem_cons.mp hu with e|h
        · subst u; grind
        · exact upper u h
      · refine ⟨⟨i, by simp, rfl⟩, ?_⟩
        intro u hu
        rcases List.mem_cons.mp hu with e|h
        · subst u; exact Rat.le_refl
        · have := upper u h
          grind

theorem stable_arguments (x : V ι) {s : List ι} (hs : s ≠ []) :
    (∃ i ∈ s, x i - peak x s = 0) ∧ (∀ i ∈ s, x i - peak x s ≤ 0) := by
  obtain ⟨⟨i, hi, e⟩, h⟩ := peak_max x hs
  refine ⟨⟨i, hi, by rw [e, Rat.sub_self]⟩, ?_⟩
  intro j hj
  have := h j hj
  grind

/-- Only a sign contract is needed to discharge divisions in the graph.
The analytic interpretation is local to arguments actually encountered. -/
structure Signs (m : MathOps) : Prop where
  exp : ∀ z, 0 < m.exp z
  root : ∀ z, 0 < z → 0 < m.sqrt z

namespace Node
variable {p : List ρ}
theorem back_component [DecidableEq ρ] (nd : p.Nodup) {k : ρ} (hk : k ∈ p)
    (a : Node p) (g : Rat) : a.back g k = g * a.push (hot k) := by
  rw [a.paired]
  exact (dot_hot nd hk (a.back g)).symm.trans (total_eq (fun _ _ => Rat.mul_comm ..))

theorem extensional [DecidableEq ρ] (nd : p.Nodup) (full : ∀ k, k ∈ p)
    {a b : Node p} (hx : a.x = b.x) (hd : ∀ d, a.push d = b.push d) : a = b := by
  have hpush : a.push = b.push := funext hd
  have hback : a.back = b.back := by
    funext g k
    rw [back_component nd (full k), back_component nd (full k), hd]
  cases a
  cases b
  simp only at hx hpush hback
  subst_vars
  rfl

def vals (z : ι → Node p) : V ι := fun i => (z i).x
def tangents (z : ι → Node p) (d : V ρ) : V ι := fun i => (z i).push d
def linear (s : List ι) (W : κ → ι → Node p) (x : ι → Node p) (j : κ) :=
  sum s (fun i => times (W j i) (x i))
theorem linear_value (s : List ι) (W : κ → ι → Node p) (x : ι → Node p) :
    vals (linear s W x) = mat s (fun j => vals (W j)) (vals x) := rfl
theorem linear_push (s : List ι) (W : κ → ι → Node p) (x : ι → Node p) (d : V ρ) :
    tangents (linear s W x) d =
      add (mat s (fun j => tangents (W j) d) (vals x))
        (mat s (fun j => vals (W j)) (tangents x d)) := by
  funext j
  simp only [tangents, linear, sum, times, total_add, add, mat, dot, vals]

def activation (m : MathOps) (z : Node p) :=
  z.unary (gelu m z.x) (geluSlope m z.x)
theorem activation_eval (m : MathOps) (z : Node p) (d : V ρ) :
    (activation m z).eval d = geluJ m (z.eval d) := (gelu_jet m z.x (z.push d)).symm
def squash (m : MathOps) (z : Node p) :=
  z.unary (m.tanh z.x) (1 - m.tanh z.x * m.tanh z.x)
theorem squash_eval (m : MathOps) (z : Node p) (d : V ρ) :
    (squash m z).eval d = J.th m (z.eval d) := rfl

def normalize [DecidableEq ι] (m : MathOps) (axis : Axis ι)
    (γ b x : ι → Node p) (i : ι) : Node p :=
  let s := axis.rows
  let g := hot i
  { x := norm m s (vals γ) (vals b) (vals x) i
    push := fun d => (normJ m s (vals γ) (vals b) (vals x)
        (tangents γ d) (tangents b d) (tangents x d) i).d
    back := fun w =>
      let a := pull s γ (gainGrad m s (vals x) g)
      let c := pull s x (normGrad m s (vals γ) (vals x) g)
      smul w (add (add a (pull s b g)) c)
    paired := by
      intro w d
      have h := norm_adj m s (vals γ) (vals b) (vals x)
        (tangents γ d) (tangents b d) (tangents x d) g
      unfold g at h
      rw [dot_hot axis.unique (axis.full i)] at h
      unfold tangents at *
      rw [dot_smul, dot_add, dot_add, ← pull_paired, ← pull_paired, ← pull_paired, h] }

theorem normalize_domain {m : MathOps} (hm : Signs m) (axis : Axis ι) (x : ι → Node p) :
    0 < m.sqrt (variance axis.rows (vals x) + epsilon) :=
  hm.root _ (variance_domain axis.nonempty _)

/-- One output channel of a head, for any upstream score generator.
The stabilizing shift is detached. softmax_adj also proves the same
result for every hypothetical tangent of the shift. -/
def aggregate {m : MathOps} (hm : Signs m) (ts : List τ) (ne : ts ≠ [])
    (x v : τ → Node p) : Node p :=
  let a := peak (vals x) ts
  let pr := prob m ts a (vals x)
  let ds := softGrad ts pr (vals v)
  { x := dot ts pr (vals v)
    push := fun d =>
      dot ts (vals v) (fun t => (probJ m ts a 0 (vals x) (tangents x d) t).d) +
      dot ts pr (tangents v d)
    back := fun g => smul g (add (pull ts x ds) (pull ts v pr))
    paired := by
      intro g d
      have hz : 0 < partition m ts a (vals x) := partition_pos ne (fun _ _ => hm.exp _)
      rw [softmax_adj hz, dot_smul, dot_add, ← pull_paired, ← pull_paired]
      rfl }

def nll [DecidableEq ι] {m : MathOps} (hm : Signs m) (vocab : Axis ι)
    (x : ι → Node p) (j : ι) : Node p :=
  let s := vocab.rows
  let a := peak (vals x) s
  let bar := fun i => prob m s a (vals x) i - hot j i
  { x := loss m s a (vals x) j
    push := fun d => (lossJ m s a 0 (vals x) (tangents x d) j).d
    back := fun g => pull s x (smul g bar)
    paired := by
      intro g d
      have hz : 0 < partition m s a (vals x) :=
        partition_pos vocab.nonempty (fun _ _ => hm.exp _)
      rw [loss_jet hz vocab.unique (vocab.full j), ← pull_paired, dot_smul]
      rfl }

end Node

/-- Ordinary multi-head pre-normalized transformer. Coordinates of a head
are paired with that head, so concatenation never mixes their positions. -/
structure Shape (D H R F C : Type) where
  model : Axis D
  heads : Axis H
  width : Axis R
  hidden : Axis F
  vocab : Axis C

structure Block (A D H R F : Type) where
  γ₁ : D → A
  b₁ : D → A
  query : H → R → D → A
  key : H → R → D → A
  value : H → R → D → A
  output : D → H × R → A
  γ₂ : D → A
  b₂ : D → A
  up : F → D → A
  down : D → F → A

structure Network (A D H R F C : Type) where
  token : C → D → A
  position : Nat → D → A
  blocks : List (Block A D H R F)
  γ : D → A
  b : D → A

namespace Shape
def channels (s : Shape D H R F C) :=
  s.heads.rows.flatMap (fun h => s.width.rows.map (fun r => (h, r)))
def scale (s : Shape D H R F C) (m : MathOps) := (m.sqrt s.width.rows.length)⁻¹
theorem scale_domain (s : Shape D H R F C) {m : MathOps} (hm : Signs m) :
    0 < s.scale m := Rat.inv_pos.mpr (hm.root _ (width_pos s.width.nonempty))
end Shape

namespace Graph
open Node
variable [DecidableEq D]
variable {p : List ρ} {m : MathOps}
abbrev State (A D : Type) := Nat → D → A

def embed (net : Network (Node p) D H R F C) (input : Nat → C) : State (Node p) D :=
  fun t i => plus (net.token (input t) i) (net.position t i)
def block (hm : Signs m) (s : Shape D H R F C) (w : Block (Node p) D H R F)
    (x : State (Node p) D) : State (Node p) D :=
  let norm1 := fun t => normalize m s.model w.γ₁ w.b₁ (x t)
  let affine := fun (A : H → R → D → Node p) h t => linear s.model.rows (A h) (norm1 t)
  let score := fun h t u => times (const p (s.scale m))
    (sum s.width.rows (fun r => times (affine w.query h t r) (affine w.key h u r)))
  let att := fun t (j : H × R) =>
    aggregate hm (visible t) (visible_nonempty t) (score j.1 t)
      (fun u => affine w.value j.1 u j.2)
  let mid := fun t i => plus (linear s.channels w.output (att t) i) (x t i)
  let norm2 := fun t => normalize m s.model w.γ₂ w.b₂ (mid t)
  let hidden := fun t j => activation m (linear s.model.rows w.up (norm2 t) j)
  fun t i => plus (linear s.hidden.rows w.down (hidden t) i) (mid t i)

def stack (hm : Signs m) (s : Shape D H R F C) (bs : List (Block (Node p) D H R F))
    (x : State (Node p) D) := bs.foldl (fun z w => block hm s w z) x

def logits (hm : Signs m) (s : Shape D H R F C) (net : Network (Node p) D H R F C)
    (input : Nat → C) (t : Nat) :=
  let x := stack hm s net.blocks (embed net input)
  linear s.model.rows net.token (normalize m s.model net.γ net.b (x t))

def objective [DecidableEq C] (hm : Signs m) (s : Shape D H R F C) (net : Network (Node p) D H R F C)
    (input target : Nat → C) (ts : List Nat) :=
  batchMean ts (fun t => nll hm s.vocab (logits hm s net input t) (target t))

/-- Plain finite-row specification. No differential or reverse interpreter. -/
def plain (m : MathOps) (s : Shape D H R F C) (w : Block (Node p) D H R F)
    (x : State Rat D) : State Rat D :=
  let y := fun t => norm m s.model.rows (vals w.γ₁) (vals w.b₁) (x t)
  let proj := fun (A : H → R → D → Node p) h t =>
    mat s.model.rows (fun r => vals (A h r)) (y t)
  let att := fun t (j : H × R) =>
    let q := proj w.query j.1 t
    let k := proj w.key j.1
    let a := peak (scores s.width.rows (s.scale m) q k) (visible t)
    attend m s.width.rows (visible t) (s.scale m) a q k (proj w.value j.1) j.2
  let mid := fun t => add (mat s.channels (fun i => vals (w.output i)) (att t)) (x t)
  let b := fun t => norm m s.model.rows (vals w.γ₂) (vals w.b₂) (mid t)
  let h := fun t j => gelu m (mat s.model.rows (fun f => vals (w.up f)) (b t) j)
  fun t => add (mat s.hidden.rows (fun i => vals (w.down i)) (h t)) (mid t)

theorem block_value (hm : Signs m) (s : Shape D H R F C) (w : Block (Node p) D H R F)
    (x : State (Node p) D) :
    (fun t => vals (block hm s w x t)) = plain m s w (fun t => vals (x t)) := rfl

theorem stack_value (hm : Signs m) (s : Shape D H R F C)
    (bs : List (Block (Node p) D H R F)) (x : State (Node p) D) :
    (fun t => vals (stack hm s bs x t)) =
      bs.foldl (fun z w => plain m s w z) (fun t => vals (x t)) := by
  induction bs generalizing x with
  | nil => rfl
  | cons w bs ih =>
    change (fun t => vals (stack hm s bs (block hm s w x) t)) = _
    rw [ih, block_value]
    rfl

def forward (m : MathOps) (s : Shape D H R F C) (net : Network (Node p) D H R F C)
    (input : Nat → C) (t : Nat) :=
  let initial := fun u => add (vals (net.token (input u))) (vals (net.position u))
  let x := net.blocks.foldl (fun z w => plain m s w z) initial
  mat s.model.rows (fun j => vals (net.token j))
    (norm m s.model.rows (vals net.γ) (vals net.b) (x t))

theorem logits_value (hm : Signs m) (s : Shape D H R F C) (net : Network (Node p) D H R F C)
    (input : Nat → C) (t : Nat) :
    vals (logits hm s net input t) = forward m s net input t := by
  have e := congrFun (stack_value hm s net.blocks (embed net input)) t
  change mat s.model.rows (fun j => vals (net.token j))
    (norm m s.model.rows (vals net.γ) (vals net.b)
      (vals (stack hm s net.blocks (embed net input) t))) = _
  rw [e]
  rfl

theorem transformer [DecidableEq C] (hm : Signs m) (s : Shape D H R F C) (net : Network (Node p) D H R F C)
    (input target : Nat → C) {ts : List Nat} (ne : ts ≠ []) (d : V ρ) :
    let obj := objective hm s net input target ts
    obj.x = mean ts (fun t =>
      let y := forward m s net input t
      loss m s.vocab.rows (peak y s.vocab.rows) y (target t)) ∧
    obj.push d = dot p (obj.back 1) d ∧
    0 < (ts.length : Rat) := by
  let obj := objective hm s net input target ts
  refine ⟨?_, ?_, width_pos ne⟩
  · change mean ts (fun t =>
      let y := vals (logits hm s net input t)
      loss m s.vocab.rows (peak y s.vocab.rows) y (target t)) = _
    simp only [logits_value]
  · exact (Rat.one_mul _).symm.trans (obj.paired 1 d)
end Graph
end GPT.NN
