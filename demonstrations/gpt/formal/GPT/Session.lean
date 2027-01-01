import GPT.Rewrite
import GPT.Decoding
import GPT.NN

namespace GPT.Session
open GPT.NN GPT.Rewrite GPT.Decoding

/-- Corpus, model and sampler all use the same byte codes. -/
def encode (s : List Byte) := s.map Fin.val
def decode (s : List Nat) : Option (List Byte) :=
  s.mapM fun i => if h : i < 256 then some ⟨i,h⟩ else none

theorem byte_roundtrip (s : List Byte) : decode (encode s) = some s := by
  induction s with
  | nil => rfl
  | cons i s ih =>
    simp only [encode,decode,List.map_cons,List.mapM_cons,i.isLt,↓reduceDIte] at *
    simp [ih]

def segment (s : List Byte) (off len : Nat) := (s.drop off).take (len+1)
def atByte (s : List Byte) (t : Nat) := s[t]?.getD (0 : Byte)

theorem next_byte (s : List Byte) (off len t : Nat) (ht : t < len) (ok : off+len < s.length) :
    (segment s off len).length = len+1 ∧
    (segment s off len)[t]? = some s[off+t] ∧
    (segment s off len)[t+1]? = some s[off+(t+1)] := by
  unfold segment
  rw [List.length_take,List.length_drop,List.getElem?_take_of_lt (by omega),
    List.getElem?_take_of_lt (by omega),List.getElem?_drop,List.getElem?_drop,
    List.getElem?_eq_getElem (by omega),List.getElem?_eq_getElem (by omega)]
  exact ⟨by omega,rfl,rfl⟩

theorem split (s : List Byte) (b : Nat) (hb : b ≤ s.length) :
    s.take b ++ s.drop b = s ∧ (s.take b).length = b :=
  ⟨List.take_append_drop ..,by simp [Nat.min_eq_left hb]⟩

def seedAt (seed : Nat) : Nat → Nat
  | 0 => seed
  | i+1 => next (seedAt seed i)

def initial (radius : Rat) (seed i : Nat) :=
  radius * (ticket (seedAt seed i) * 2 - 1)

theorem init_bound (r : Rat) (hr : 0 ≤ r) (seed i : Nat) :
    -r ≤ initial r seed i ∧ initial r seed i ≤ r := by
  obtain ⟨l,u⟩ := draw_bounds (seedAt seed i)
  unfold initial
  have h1 := Rat.mul_le_mul_of_nonneg_left l hr
  have h2 := Rat.mul_le_mul_of_nonneg_left (Rat.le_of_lt u) hr
  grind

/-- A cache row is a function of the prefix ending at its own position.
This includes contextual keys and values, never a future token. -/
def rows {α : Type} (row : List Byte → α) (s : List Byte) :=
  (List.range s.length).map fun i => row (s.take (i+1))

theorem extend {α : Type} (row : List Byte → α) (s : List Byte) (b : Byte) :
    rows row (s++[b]) = rows row s ++ [row (s++[b])] := by
  simp only [rows,List.length_append,List.length_singleton,List.range_succ,List.map_append,
    List.map_singleton]
  congr 1
  · apply List.map_congr_left
    intro i hi
    rw [List.take_append_of_le_length (by have := List.mem_range.mp hi; omega)]
  · rw [List.take_of_length_le (by simp)]

def append (k : Nat) (s : List Byte) (b : Byte) :=
  if s.length < k then s++[b] else (s++[b]).drop 1

def update {α : Type} (row : List Byte → α) (k : Nat) (s : List Byte) (b : Byte) (cache : List α) :=
  if s.length < k then cache++[row (s++[b])] else rows row (append k s b)

theorem invalidate {α : Type} (row : List Byte → α) (k : Nat) (s : List Byte) (b : Byte)
    (h : s.length ≤ k) :
    update row k s b (rows row s) = rows row (append k s b) ∧ (append k s b).length ≤ k := by
  unfold update
  split
  · rename_i small
    rw [append,ite_eq_left small,extend]
    exact ⟨rfl,by simp only [List.length_append,List.length_singleton]; omega⟩
  · exact ⟨rfl, by simp [append, *]⟩

/-- Caches and host pointers are absent from the checkpoint. The dense
side can recover every matrix and ephemeral row from the same addresses. -/
structure State (ρ : Type) where
  w : V ρ
  u : V ρ
  v : V ρ
  step : Nat
  cursor : Nat
  seed : Nat
  prompt : List Byte

variable {ρ : Type} [DecidableEq ρ] (p : Axis ρ) {n r : Nat}
variable {m : MathOps} (hm : Signs m) (shape : Spec) (rnd : Rat → Rat)

/-- The layout assigns each projection entry a shared parameter address.
It can be arbitrary, but it must be the same one for both interpreters. -/
structure Layout (p : Axis ρ) (n r : Nat) where
  family : Family
  weights : (ρ → Node p.rows) → Special p n r
  layer : (ρ → Node p.rows) → Layer p
  network : (ρ → Node p.rows) → Net p

def nodes (s : State ρ) := fun i => Node.param p.rows p.unique s.w i (p.full i)
def inspect (route : Bool) (spec : Layout p n r) (s : State ρ) (input : List Byte) : V C :=
  let z := nodes p s
  Node.vals (model p hm shape rnd route spec.family (spec.weights z) (spec.layer z)
    (spec.network z) (atByte input) (input.length-1))

def batch (route : Bool) (spec : Layout p n r) (s : State ρ) (data : List Byte)
    (len count : Nat) :=
  let z := nodes p s
  batchMean (List.range count) fun b =>
    let text := segment data (s.cursor+b*len) len
    objective p hm shape rnd route spec.family (spec.weights z) (spec.layer z)
      (spec.network z) (atByte text) (fun i => atByte text (i+1)) (List.range len)

theorem batch_equivalence (spec : Layout p n r) (s : State ρ) (data : List Byte)
    (len count : Nat) :
    batch p hm shape rnd true spec s data len count =
    batch p hm shape rnd false spec s data len count := by
  unfold batch
  simp only [train_graph]

def optimize (s : State ρ) (objectiveNode : Node p.rows) (used : Nat) : State ρ :=
  let result := trainStep m p.rows s.step s.w (objectiveNode.back 1) s.u s.v
  ⟨fun i => rnd (result i).1, fun i => (result i).2.1, fun i => (result i).2.2,
    s.step+1,s.cursor+used,s.seed,[]⟩

inductive Action where
  | train (len count : Nat)
  | validate (text : List Byte)
  | prefill (text : List Byte)
  | sample (top : Nat) (temp : Rat)
  | reject

inductive Answer where
  | loss (value : Rat)
  | logits (value : V C)
  | generated (byte : Byte) (value : V C)
  | refused

/-- Common command semantics parameterized by the loss node and ordered
    readout. Changing a schedule never changes the transition rules. -/
def stepWith (lossNode : State ρ → List Byte → Nat → Nat → Node p.rows)
    (readout : State ρ → List Byte → V C) (data : List Byte) (s : State ρ) :
    Action → State ρ × Answer
  | .train len count =>
    if len = 0 ∨ count = 0 ∨ 256 < len ∨ data.length ≤ s.cursor+count*len then (s,.refused)
    else
      let z := lossNode s data len count
      (optimize p (m:=m) rnd s z (count*len),.loss z.x)
  | .validate text =>
    if text.length < 2 ∨ 257 < text.length then (s,.refused)
    else
      let q := {s with cursor := 0}
      (s,.loss (lossNode q text (text.length-1) 1).x)
  | .prefill text =>
    if text = [] ∨ 256 < text.length then (s,.refused)
    else ({s with prompt:=text},.logits (readout s text))
  | .sample k temp =>
    if s.prompt = [] ∨ k = 0 ∨ 256 < k ∨ temp < 0 then (s,.refused)
    else
      let x := readout s s.prompt
      match generate m x shape.vocab.rows k temp s.seed with
      | (none,_) => (s,.refused)
      | (some b,seed) => ({s with seed, prompt:=append 256 s.prompt b}, .generated b x)
  | .reject => (s,.refused)

def step (route : Bool) (spec : Layout p n r) (data : List Byte) (s : State ρ) :=
  stepWith p (m:=m) shape rnd (batch p hm shape rnd route spec)
    (inspect p hm shape rnd route spec) data s

theorem action (spec : Layout p n r) (data : List Byte) (s : State ρ) (a : Action) :
    step p hm shape rnd true spec data s a = step p hm shape rnd false spec data s a := by
  cases a <;> simp only [step,stepWith,inspect,batch_equivalence,logits]

def run (route : Bool) (spec : Layout p n r) (data : List Byte) (s : State ρ) :
    List Action → State ρ × List Answer
  | [] => (s,[])
  | a::t =>
    let (s',y) := step p hm shape rnd route spec data s a
    let (s'',ys) := run route spec data s' t
    (s'',y::ys)

theorem pipeline (spec : Layout p n r) (data : List Byte) (s : State ρ) (a : List Action) :
    run p hm shape rnd true spec data s a = run p hm shape rnd false spec data s a := by
  induction a generalizing s with
  | nil => rfl
  | cons a l ih => simp only [run,action,ih]

abbrev Snapshot (ρ : Type) := V ρ × V ρ × V ρ × Nat × Nat × Nat × List Nat
def save (s : State ρ) : Snapshot ρ :=
  (s.w,s.u,s.v,s.step,s.cursor,s.seed,encode s.prompt)
def load (t : Snapshot ρ) : Option (State ρ) :=
  (decode t.2.2.2.2.2.2).map fun bs =>
    ⟨t.1,t.2.1,t.2.2.1,t.2.2.2.1,t.2.2.2.2.1,t.2.2.2.2.2.1,bs⟩

omit [DecidableEq ρ] in
theorem restore (s : State ρ) : load (save s) = some s := by
  simp [load,save,byte_roundtrip]

theorem resume (spec : Layout p n r) (data : List Byte) (s : State ρ) (a b : List Action) :
    let x := run p hm shape rnd true spec data s a
    (load (save x.1)).map (fun s' =>
      let y := run p hm shape rnd false spec data s' b
      (y.1,x.2++y.2)) = some (run p hm shape rnd false spec data s (a++b)) := by
  simp only [restore,Option.map_some,pipeline]
  induction a generalizing s with
  | nil => rfl
  | cons a t ih =>
    simp only [List.cons_append,run,List.cons_append]
    have h := ih (step p hm shape rnd false spec data s a).1
    simp only [Option.some.injEq,Prod.mk.injEq] at h ⊢
    rw [← h]
    simp

end GPT.Session
