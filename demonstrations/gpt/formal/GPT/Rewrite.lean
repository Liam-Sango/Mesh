import GPT.NNGraph
import GPT.TensorHead

/-! Rewrite the scalar graph itself. Equality here includes cotangents at
every shared address, not just the current values of the projections. -/
namespace GPT.Rewrite
open GPT.NN GPT.NN.Node
variable {ρ ι κ : Type} [DecidableEq ρ] (p : Axis ρ)
local notation "N" => Node p.rows
local infixl:70 " ⊗ " => Node.times

theorem reassoc (a b c : N) : (a ⊗ b) ⊗ c = a ⊗ (b ⊗ c) := by
  apply extensional p.unique p.full
  · exact Rat.mul_assoc ..
  · intro d; simp only [times]; grind

theorem flip (a b : N) : a ⊗ b = b ⊗ a := by
  apply extensional p.unique p.full
  · exact Rat.mul_comm ..
  · intro d; simp only [times]; grind

theorem left (s : List ι) (a : N) (x : ι → N) :
    a ⊗ sum s x = sum s (fun i => a ⊗ x i) := by
  apply extensional p.unique p.full
  · exact (total_left ..).symm
  · intro d; simp only [times, sum, total_add, total_left]

theorem right (s : List ι) (a : N) (x : ι → N) :
    sum s x ⊗ a = sum s (fun i => x i ⊗ a) := by
  rw [flip p, left p]
  exact congrArg (sum s) (funext fun _ => flip p ..)

theorem swap (s : List ι) (t : List κ) (x : ι → κ → N) :
    sum s (fun i => sum t (x i)) = sum t (fun j => sum s (fun i => x i j)) := by
  apply extensional p.unique p.full
  · exact exchange s t (fun i j => (x i j).x)
  · exact fun d => exchange s t (fun i j => (x i j).push d)

variable {d n a b c e r : Nat}
abbrev Matrix (a b : Nat) := Fin a → Fin b → N
abbrev Bundle (d n : Nat) := Fin d → Fin n → N
abbrev Weights (d n : Nat) := Fin d → Matrix p n n
def ids (n : Nat) := List.finRange n

/-- Sum over every row and column tuple, interleaved by axis.
No division by a factor. Rank-zero empty product is one. -/
def expand (s : List (Fin d)) (A : Weights p d n) (q k : Bundle p d n) : N :=
  match s with
  | [] => const p.rows 1
  | i :: t => sum (ids n) fun u => sum (ids n) fun v =>
      (q i u ⊗ (A i u v ⊗ k i v)) ⊗ expand t A q k

def localKey (A : Weights p d n) (k : Bundle p d n) : Bundle p d n :=
  fun i => linear (ids n) (A i) (k i)

def contract (s : List (Fin d)) (q z : Bundle p d n) : N :=
  match s with
  | [] => const p.rows 1
  | i :: t => (sum (ids n) fun u => q i u ⊗ z i u) ⊗ contract t q z

theorem score (s : List (Fin d)) (A : Weights p d n) (q k : Bundle p d n) :
    contract p s q (localKey p A k) = expand p s A q k := by
  induction s with
  | nil => rfl
  | cons i s ih =>
    rw [contract,expand,ih]
    simp only [localKey,linear,left p,right p]

def dense (A : Fin r → Matrix p c a) (B : Fin r → Matrix p e b)
    (x : Matrix p a b) : Matrix p c e :=
  fun i j => sum (ids a) fun u => sum (ids b) fun v =>
    (sum (ids r) fun h => A h i u ⊗ B h j v) ⊗ x u v

def factored (A : Fin r → Matrix p c a) (B : Fin r → Matrix p e b)
    (x : Matrix p a b) : Matrix p c e :=
  fun i j => sum (ids r) fun h => sum (ids a) fun u =>
    A h i u ⊗ (sum (ids b) fun v => B h j v ⊗ x u v)

theorem map_eq (A : Fin r → Matrix p c a) (B : Fin r → Matrix p e b)
    (x : Matrix p a b) : factored p A B x = dense p A B x := by
  funext i j
  simp only [factored,dense,left p,right p,reassoc p]
  rw [swap p (ids r) (ids a)]
  apply congrArg (sum (ids a))
  funext u
  exact swap p (ids r) (ids b) _

/-- The actual first pre-normalized block. D and F use row-major product
addresses. All ordinary heads keep their original projections. -/
abbrev D := Fin 8 × Fin 12
abbrev F := Fin 16 × Fin 24
abbrev H := Fin 4
abbrev R := Fin 24
abbrev C := Fin 256
abbrev Spec := Shape D H R F C
abbrev Net := Network N D H R F C
abbrev Layer := Block N D H R F

structure Special (n r : Nat) where
  query : Fin 4 → Fin n → D → N
  key : Fin 4 → Fin n → D → N
  A : Weights p 4 n
  U : Fin r → Matrix p 16 8
  V : Fin r → Matrix p 24 12
  Y : Fin r → Matrix p 8 16
  Z : Fin r → Matrix p 12 24

inductive Family where | standard | expanded | structured deriving DecidableEq
variable {m : MathOps} (hm : Signs m) (shape : Spec)
include hm in
theorem admissible_scale (n : Nat) (hn : 0 < n) : 0 < m.sqrt (n : Rat) :=
  hm.root _ (by exact_mod_cast hn)

/-- The smooth specification uses id. The common finite pass stores
the rounded activation and propagates the smooth local pullback. -/
def store (rnd : Rat → Rat) (x : N) : N := x.unary (rnd x.x) 1

variable (rnd : Rat → Rat)
def tensor (compact : Bool) (s : Spec) (m : MathOps) (a : Special p n r)
    (x : Nat → D → N) (t u : Nat) : N :=
  let factors := fun (w : Fin 4 → Fin n → D → N) j i l =>
    squash m (linear s.model.rows (w i) (x j) l)
  let q := factors a.query t
  let k := factors a.key u
  let z := if compact then contract p (ids 4) q (localKey p a.A k)
           else expand p (ids 4) a.A q k
  store p rnd (const p.rows (1 / ((n : Rat)*n)) ⊗ z)

def structured (compact : Bool) (m : MathOps) (a : Special p n r) (x : D → N) : D → N :=
  let input := fun i j => x (i,j)
  let up := if compact then factored p a.U a.V input else dense p a.U a.V input
  let activated := fun i j => activation m (store p rnd (up i j))
  let down := if compact then factored p a.Y a.Z activated else dense p a.Y a.Z activated
  fun i => store p rnd (down i.1 i.2)

theorem tensor_eq (a : Special p n r) (x : Nat → D → N) :
    tensor p rnd true shape m a x = tensor p rnd false shape m a x := by
  funext t u
  simp only [tensor, ↓reduceIte, Bool.false_eq_true, score p]

theorem structured_eq (a : Special p n r) :
    structured p rnd true m a = structured p rnd false m a := by
  funext x
  simp only [structured, ↓reduceIte, Bool.false_eq_true, map_eq p]

def first (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    (x : Graph.State N D) : Graph.State N D :=
  let pre := fun t => normalize m shape.model w.γ₁ w.b₁ (x t)
  let proj := fun (A : H → R → D → N) h t => linear shape.model.rows (A h) (pre t)
  let scoreAt := fun h t u =>
    if family = .expanded ∧ h = (0 : H) then tensor p rnd route shape m a pre t u
    else const p.rows (shape.scale m) ⊗
      sum shape.width.rows (fun i => proj w.query h t i ⊗ proj w.key h u i)
  let att := fun t (j : H × R) =>
    aggregate hm (visible t) (visible_nonempty t) (scoreAt j.1 t)
      (fun u => proj w.value j.1 u j.2)
  let mid := fun t i => plus (linear shape.channels w.output (att t) i) (x t i)
  let pre2 := fun t => normalize m shape.model w.γ₂ w.b₂ (mid t)
  let ffn := fun t =>
    if family = .structured then structured p rnd route m a (pre2 t)
    else linear shape.hidden.rows w.down (fun i =>
      activation m (linear shape.model.rows w.up (pre2 t) i))
  fun t i => plus (ffn t i) (mid t i)

theorem first_eq (family : Family) (a : Special p n r) (w : Layer p)
    (x : Graph.State N D) :
    first p hm shape rnd true family a w x = first p hm shape rnd false family a w x := by
  unfold first
  simp only [tensor_eq p shape rnd, structured_eq p]

def model (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (input : Nat → C) (t : Nat) :=
  let y := first p hm shape rnd route family a w (Graph.embed net input)
  let z := Graph.stack hm shape net.blocks y
  linear shape.model.rows net.token (normalize m shape.model net.γ net.b (z t))

theorem logits (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (input : Nat → C) :
    model p hm shape rnd true family a w net input = model p hm shape rnd false family a w net input := by
  unfold model
  simp only [first_eq]

def objective (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (input target : Nat → C) (ts : List Nat) :=
  batchMean ts (fun t => nll hm shape.vocab
    (model p hm shape rnd route family a w net input t) (target t))

theorem train_graph (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (input target : Nat → C) (ts : List Nat) :
    objective p hm shape rnd true family a w net input target ts =
    objective p hm shape rnd false family a w net input target ts := by
  unfold objective
  simp only [logits]

end GPT.Rewrite
