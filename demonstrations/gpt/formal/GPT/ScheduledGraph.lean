import GPT.Retained
import GPT.Session

/- Plug the two changed evaluation orders into the actual pre-normalized
   block. Equality of nodes includes the directional and reverse maps,
   even if several factors use the same parameter address. -/
namespace GPT.Scheduled
open GPT.NN GPT.NN.Node GPT.Rewrite

variable {ρ : Type} [DecidableEq ρ] (p : Axis ρ)
local notation "N" => Node p.rows
local infixl:70 " ⊗ " => Node.times
variable {a b c e n r : Nat}

/-- Output contraction uses the left intermediate. For the expansion
    we already have the right intermediate in Rewrite.factored. -/
def leftMap (A : Fin r → Matrix p c a) (B : Fin r → Matrix p e b)
    (x : Matrix p a b) : Matrix p c e :=
  let z := fun h i v => sum (ids a) fun u => A h i u ⊗ x u v
  fun i j => sum (ids r) fun h => sum (ids b) fun v => z h i v ⊗ B h j v

theorem left_map (A : Fin r → Matrix p c a) (B : Fin r → Matrix p e b)
    (x : Matrix p a b) : leftMap p A B x = dense p A B x := by
  rw [← map_eq]
  funext i j
  simp only [leftMap,factored,right p,left p,reassoc p]
  apply congrArg (sum (ids r))
  funext h
  rw [swap p (ids b) (ids a)]
  apply congrArg (sum (ids a))
  funext u
  apply congrArg (sum (ids b))
  funext v
  rw [flip p (x u v)]

variable {m : MathOps} (hm : Signs m) (shape : Spec) (rnd : Rat → Rat)

def maps (m : MathOps) (w : Special p n r) (x : D → N) : D → N :=
  let y := factored p w.U w.V (fun i j => x (i,j))
  let z := leftMap p w.Y w.Z (fun i j => activation m (store p rnd (y i j)))
  fun i => store p rnd (z i.1 i.2)

theorem maps_eq (w : Special p n r) :
    maps p rnd m w = structured p rnd false m w := by
  funext x
  simp only [maps, structured, left_map, map_eq, Bool.false_eq_true, ↓reduceIte]

def row (m : MathOps) (w : Special p n r) (x : Nat → D → N) (t : Nat) :=
  let projection := fun (W : Fin 4 → Fin n → D → N) j i l =>
    squash m (linear shape.model.rows (W i) (x j) l)
  let q := projection w.query t
  let keys := fun u => localKey p w.A (projection w.key u)
  fun u => store p rnd (const p.rows (1/((n : Rat)*n)) ⊗ contract p (ids 4) q (keys u))

theorem row_eq (w : Special p n r) (x : Nat → D → N) :
    row p shape rnd m w x = tensor p rnd false shape m w x := by
  funext t u
  simp only [row,tensor,Bool.false_eq_true,↓reduceIte,score p]

/-- Explicit schedule on the first block. Other heads and values
    in the expanded head retain the original conventional projections. -/
def block (family : Family) (w : Special p n r) (l : Layer p)
    (x : Graph.State N D) : Graph.State N D :=
  let pre := fun t => normalize m shape.model l.γ₁ l.b₁ (x t)
  let proj := fun (A : H → R → D → N) h t => linear shape.model.rows (A h) (pre t)
  let scoreAt := fun h t u =>
    if family = .expanded ∧ h = (0 : H) then row p shape rnd m w pre t u
    else const p.rows (shape.scale m) ⊗
      sum shape.width.rows (fun i => proj l.query h t i ⊗ proj l.key h u i)
  let att := fun t (j : H × R) =>
    aggregate hm (visible t) (visible_nonempty t) (scoreAt j.1 t)
      (fun u => proj l.value j.1 u j.2)
  let mid := fun t i => plus (linear shape.channels l.output (att t) i) (x t i)
  let pre2 := fun t => normalize m shape.model l.γ₂ l.b₂ (mid t)
  let ffn := fun t =>
    if family = .structured then maps p rnd m w (pre2 t)
    else linear shape.hidden.rows l.down (fun i =>
      activation m (linear shape.model.rows l.up (pre2 t) i))
  fun t i => plus (ffn t i) (mid t i)

theorem block_eq (family : Family) (w : Special p n r) (l : Layer p)
    (x : Graph.State N D) :
    block p hm shape rnd family w l x = first p hm shape rnd false family w l x := by
  unfold block first
  simp only [row_eq p shape rnd, maps_eq p rnd]

def outputs (family : Family) (w : Special p n r) (l : Layer p) (net : Net p)
    (input : Nat → C) (t : Nat) :=
  let y := block p hm shape rnd family w l (Graph.embed net input)
  let z := Graph.stack hm shape net.blocks y
  linear shape.model.rows net.token (normalize m shape.model net.γ net.b (z t))

theorem output_eq (family : Family) (w : Special p n r) (l : Layer p) (net : Net p)
    (input : Nat → C) :
    outputs p hm shape rnd family w l net input =
    model p hm shape rnd false family w l net input := by
  unfold outputs model
  simp only [block_eq]

open GPT.Session
variable (spec : Layout p n r) (s : State ρ) (data : List Decoding.Byte)

def windowBatch (len count : Nat) :=
  let z := nodes p s
  batchMean (List.range count) fun b =>
    let text := segment data (s.cursor+b*len) len
    let y := outputs p hm shape rnd spec.family (spec.weights z) (spec.layer z)
      (spec.network z) (atByte text)
    batchMean (List.range len) fun t => nll hm shape.vocab (y t) (atByte text (t+1))

theorem update (len count : Nat) :
    let z := windowBatch p hm shape rnd spec s data len count
    let d := batch p hm shape rnd false spec s data len count
    z.x = d.x ∧ z.back 1 = d.back 1 ∧
      optimize p (m:=m) rnd s z (count*len) = optimize p (m:=m) rnd s d (count*len) := by
  have h : windowBatch p hm shape rnd spec s data len count =
      batch p hm shape rnd false spec s data len count := by
    simp only [windowBatch, batch, objective, output_eq]
  simp only [h, and_self]

/-- Substitute the projected results at every prediction, including
    empty/invalid sampling requests, top-k ties and CDF boundaries. -/
theorem sample_eq (k : Nat) (temp : Rat) :
    let z := nodes p s
    let y := outputs p hm shape rnd spec.family (spec.weights z) (spec.layer z)
      (spec.network z) (atByte s.prompt) (s.prompt.length-1)
    Decoding.generate m (vals y) shape.vocab.rows k temp s.seed =
      Decoding.generate m (inspect p hm shape rnd false spec s s.prompt)
        shape.vocab.rows k temp s.seed := by
  simp only [output_eq, inspect]

def readout (text : List Decoding.Byte) :=
  let z := nodes p s
  vals (outputs p hm shape rnd spec.family (spec.weights z) (spec.layer z)
    (spec.network z) (atByte text) (text.length-1))

def command (act : Action) :=
  stepWith p (m:=m) shape rnd (windowBatch p hm shape rnd spec)
    (readout p hm shape rnd spec) data s act

theorem command_eq (act : Action) :
    command p hm shape rnd spec s data act = step p hm shape rnd false spec data s act := by
  have loss : windowBatch p hm shape rnd spec = batch p hm shape rnd false spec := by
    funext state corpus len count
    simp only [windowBatch,batch,objective,output_eq]
  have logits_eq : readout p hm shape rnd spec = inspect p hm shape rnd false spec := by
    funext state text
    simp only [readout,inspect,output_eq]
  rw [command, loss, logits_eq]
  rfl

def commands (s : State ρ) (data : List Decoding.Byte) : List Action → State ρ × List Answer
  | [] => (s,[])
  | act::rest =>
    let (next,y) := command p hm shape rnd spec s data act
    let (last,ys) := commands next data rest
    (last,y::ys)

theorem trajectory (acts : List Action) :
    commands p hm shape rnd spec s data acts = run p hm shape rnd false spec data s acts := by
  induction acts generalizing s with
  | nil => rfl
  | cons act rest ih => simp only [commands,command_eq,run,ih]

theorem reload (before after : List Action) :
    let x := run p hm shape rnd false spec data s before
    (load (save x.1)).map (fun restored =>
      let y := commands p hm shape rnd spec restored data after
      (y.1,x.2++y.2)) = some (run p hm shape rnd false spec data s (before++after)) := by
  have h := resume p hm shape rnd spec data s before after
  simp only [trajectory]
  simp only [pipeline] at h
  exact h

end GPT.Scheduled
