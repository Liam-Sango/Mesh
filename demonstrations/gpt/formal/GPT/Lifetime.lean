import GPT.ScheduledGraph
import GPT.ScheduleCost

/-! Persistent training and decode state. The mathematical identity of a
    corpus is its byte sequence, independently of the file representation.
    All counters here are naturals, with refusals for failed machine checks. -/
namespace GPT.Lifetime
open GPT.NN GPT.Rewrite GPT.Decoding
variable {ρ : Type}

structure Window where
  len : Nat
  count : Nat
  deriving DecidableEq

namespace Window
variable (q : Window)

def size := q.count * q.len
def perPass (n : Nat) := (n-1)/q.size

def Good (n : Nat) :=
  0 < q.len ∧ q.len ≤ 256 ∧ 0 < q.count ∧ q.count ≤ 64 ∧ q.size < n

instance (n : Nat) : Decidable (q.Good n) := by unfold Good; infer_instance

theorem capacity {n : Nat} (h : q.Good n) :
    0 < q.size ∧ 0 < q.perPass n ∧ q.perPass n * q.size < n ∧
    n-1 = q.perPass n * q.size + (n-1)%q.size ∧ (n-1)%q.size < q.size := by
  have pos : 0 < q.size := Nat.mul_pos h.2.2.1 h.1
  have fit := h.2.2.2.2
  unfold perPass
  have mt := Nat.mod_lt (n-1) pos
  have rem := Nat.div_add_mod (n-1) q.size
  rw [Nat.mul_comm] at rem
  refine ⟨pos, (Nat.le_div_iff_mul_le pos).mpr ?_, by omega,rem.symm,mt⟩
  simp only [Nat.one_mul]
  omega

/-- The quotient/remainder check models validation on a checkpoint.
    The runtime uses an addition and a fit check on each commit. -/
def Aligned (n step epoch cursor : Nat) :=
  epoch = step / q.perPass n ∧ cursor = (step % q.perPass n)*q.size

instance (n step epoch cursor : Nat) : Decidable (q.Aligned n step epoch cursor) := by
  unfold Aligned
  infer_instance

def advance (n epoch cursor : Nat) :=
  if cursor + q.size + q.size < n then (epoch,cursor + q.size) else (epoch+1,0)

theorem offset {n step epoch cursor : Nat} (h : q.Good n)
    (ok : q.Aligned n step epoch cursor) :
    ∃ j, j < q.perPass n ∧ step = epoch*q.perPass n+j ∧ cursor = j*q.size ∧
      cursor + q.size < n := by
  obtain ⟨_,hp,fit,_⟩ := q.capacity h
  have hj := Nat.mod_lt step hp
  have le := Nat.mul_le_mul_right q.size hj
  rw [Nat.succ_mul] at le
  refine ⟨step % q.perPass n, hj, ?_, ok.2, ?_⟩
  · rw [ok.1, Nat.mul_comm, Nat.div_add_mod]
  · rw [ok.2]
    omega

theorem next {n step epoch cursor : Nat} (h : q.Good n)
    (ok : q.Aligned n step epoch cursor) :
    let d := q.advance n epoch cursor
    q.Aligned n (step+1) d.1 d.2 := by
  obtain ⟨_,hp,fit,rem,small⟩ := q.capacity h
  obtain ⟨j,hj,eq,atj,_⟩ := q.offset h ok
  have eq' : step+1 = (j+1) + q.perPass n*epoch := by rw [eq,Nat.mul_comm]; omega
  dsimp only [advance,Aligned]
  by_cases last : j+1 = q.perPass n
  · have endPos : cursor+q.size = q.perPass n*q.size := by
      rw [atj, ← last,Nat.succ_mul]
    have reset : ¬ cursor+q.size+q.size < n := by omega
    rw [ite_eq_right reset,eq',last, Nat.add_mul_div_left _ _ hp, Nat.add_mul_mod_self_left,
      Nat.div_self hp,Nat.mod_self]
    simp [Nat.add_comm]
  · have bound : j+1 < q.perPass n := by omega
    have le := Nat.mul_le_mul_right q.size bound
    rw [Nat.succ_mul,Nat.succ_mul,← atj] at le
    rw [ite_eq_left (show cursor+q.size+q.size < n by omega),eq', Nat.add_mul_div_left _ _ hp,
      Nat.add_mul_mod_self_left, Nat.div_eq_of_lt bound,Nat.mod_eq_of_lt bound]
    simp [Nat.succ_mul,atj]

/-- The targets, in forward order. The boundary byte between adjacent
    windows is the final label of one and first input of the next. -/
def chunks (len count : Nat) : List (List (Nat × Nat)) :=
  (List.range count).map fun b => (List.range len).map fun t => (b,t)

theorem ordered (len count : Nat) :
    (chunks len count).flatten.map (fun bt => bt.1*len + bt.2) = List.range (count*len) := by
  induction count with
  | zero => simp [chunks]
  | succ b ih =>
    unfold chunks at *
    rw [List.range_succ,List.map_append,List.flatten_append,List.map_append,ih,
        Nat.succ_mul,List.range_add]
    simp [Function.comp_def]

theorem cardinal :
    (chunks q.len q.count).flatten.length = q.size := by
  simpa only [size,List.length_map,List.length_range] using congrArg List.length (ordered q.len q.count)

theorem pass_order (n : Nat) :
    (((List.range (q.perPass n)).map fun j =>
      (chunks q.len q.count).flatten.map fun bt =>
        j*q.size + (bt.1*q.len+bt.2) + 1)).flatten =
        (List.range (q.perPass n*q.size)).map (· + 1) := by
  have one (j : Nat) :
      (chunks q.len q.count).flatten.map (fun bt => j*q.size + (bt.1*q.len+bt.2) + 1) =
      (List.range q.size).map (fun t => j*q.size+t+1) := by
    conv => rhs; rw [size,← ordered]
    simp [size,Function.comp_def]
  simp only [one]
  generalize q.perPass n = k
  induction k with
  | zero => simp
  | succ k ih =>
    rw [List.range_succ,List.map_append,List.flatten_append,ih,Nat.succ_mul,
      List.range_add,List.map_append]
    simp [Function.comp_def]

theorem labels (data : List Byte) (cursor : Nat) (fit : cursor+q.size < data.length)
    {bt : Nat × Nat} (h : bt ∈ (chunks q.len q.count).flatten) :
    let off := cursor+bt.1*q.len
    let text := Session.segment data off q.len
    text.length = q.len+1 ∧ text[bt.2]? = data[off+bt.2]? ∧
      text[bt.2+1]? = data[off+(bt.2+1)]? := by
  simp only [chunks,List.mem_flatten,List.mem_map,List.mem_range] at h
  obtain ⟨_,⟨b,hb,rfl⟩,mem⟩ := h
  simp only [List.mem_map,List.mem_range] at mem
  obtain ⟨t,ht,rfl⟩ := mem
  have le := Nat.mul_le_mul_right q.len hb
  rw [Nat.succ_mul] at le
  unfold size at fit
  have ok : cursor+b*q.len+q.len < data.length := by omega
  obtain ⟨l,x,y⟩ := Session.next_byte data _ _ t ht ok
  dsimp only
  rw [x,y, List.getElem?_eq_getElem (by omega), List.getElem?_eq_getElem (by omega)]
  exact ⟨l,rfl,rfl⟩

theorem small_pass :
    let d := Window.mk 3 2
    d.Good 17 ∧ d.perPass 17 = 2 ∧ d.advance 17 0 0 = (0,6) ∧
    d.advance 17 0 6 = (1,0) ∧ d.Aligned 17 5 2 6 ∧ ¬d.Aligned 17 5 1 6 ∧
    ¬d.Good 6 := by decide +kernel

end Window


/-- Graph coordinates are the learned parameters. Both value and reverse
    maps must agree at every input and every weight vector. -/
abbrev Graph (p : Axis ρ) := V ρ → (Nat → C) → Nat → C → Node p.rows

inductive Model | standard | expanded | combined deriving DecidableEq

def Model.heads : Model → Nat | .standard => 0 | .expanded => 1 | .combined => 9
def Model.params : Model → Nat | .standard => 493248 | .expanded => 501952 | .combined => 499520

/-- Model denotes a fixed layout including n=16 and (for Combined) R=2.
    Equality of header identities means equality of all supplied bytes. -/
structure Header where
  model : Model
  corpus : List Byte
  split : Nat
  batch : Window
  initSeed : Nat
  freeze : Bool
  deriving DecidableEq

def Header.train (h : Header) := h.corpus.take h.split
def Header.valid (h : Header) := h.corpus.drop h.split

def Header.Good (h : Header) :=
  h.split < h.corpus.length ∧ h.batch.Good h.train.length ∧ h.initSeed < 2^32

theorem partition (h : Header) (ok : h.Good) :
    h.train ++ h.valid = h.corpus ∧ h.train.length = h.split ∧
    h.valid.length = h.corpus.length - h.split :=
  ⟨(Session.split _ _ (Nat.le_of_lt ok.1)).1, (Session.split _ _ (Nat.le_of_lt ok.1)).2,
    List.length_drop⟩

def factor (family : Model) (i : Fin family.params) : Bool :=
  decide (family.params - 1024*family.heads ≤ i.val)

theorem shape :
    (Model.expanded.params - 1024*Model.expanded.heads = 500928) ∧
    (Model.combined.params - 1024*Model.combined.heads = 490304) ∧
    (∀ i, factor .standard i = false) := by
  refine ⟨rfl,rfl,?_⟩
  intro i
  simp [factor, Model.heads,Nat.not_le.mpr i.isLt]

variable {p : Axis ρ} {m : MathOps} (hm : Signs m) (vocab : Axis C)
    (graph : Graph p)

def token (w : V ρ) (data : List Byte) (start len : Nat) (bt : Nat × Nat) :=
  let text := Session.segment data (start+bt.1*len) len
  Node.nll hm vocab (graph w (Session.atByte text) bt.2) (Session.atByte text (bt.2+1))

def batch (w : V ρ) (data : List Byte) (start : Nat) (q : Window) :=
  batchMean (Window.chunks q.len q.count).flatten (token hm vocab graph w data start q.len)

theorem multiwindow [DecidableEq ρ] (w : V ρ) (data : List Byte) (start : Nat) (q : Window) :
    let chunks := Window.chunks q.len q.count
    let z := token hm vocab graph w data start q.len
    let y := batch hm vocab graph w data start q
    y.x = total chunks (fun s => total s (fun i => (z i).x)) / q.size ∧
    y.back 1 = vsum chunks (fun s => vsum s (fun i => (z i).back ((q.size : Rat)⁻¹))) ∧
    y.back 1 = fun k => mean chunks.flatten (fun i => (z i).push (hot k)) := by
  dsimp only [batch]
  refine ⟨?_,?_,?_⟩
  · simp only [batchMean, Node.unary, mean, total_flatten, q.cardinal,Rat.div_def]
  · rw [accumulate,q.cardinal]
  · rw [gradient_components p]
    funext i
    exact Rat.mul_comm ..

structure Frame (ρ : Type) extends Session.State ρ where
  epoch : Nat

def Valid (h : Header) (s : Frame ρ) :=
  h.batch.Aligned h.train.length s.step s.epoch s.cursor ∧
  s.prompt.length ≤ 256 ∧ s.seed < 2^32 ∧ ∀ i, 0 ≤ s.v i

def start (w : V ρ) (seed : Nat) : Frame ρ :=
  ⟨⟨w,fun _ => 0,fun _ => 0,0,0,seed,[]⟩,0⟩

theorem entry (h : Header) (ok : h.Good) (w : V ρ) :
    Valid h (start w h.initSeed) := by
  simp [Valid,start,Window.Aligned,ok.2.2]

def mask (lock : ρ → Bool) (g : V ρ) : V ρ := fun i => if lock i then 0 else g i

theorem active_norm (lock : ρ → Bool) (ids : List ρ) (g : V ρ) :
    norm2 ids (mask lock g) = norm2 (ids.filter (fun i => !lock i)) g := by
  unfold norm2 dot
  induction ids with
  | nil => rfl
  | cons i t ih =>
    rw [total_cons,ih]
    cases e : lock i <;> simp [mask,e,total_cons,Rat.zero_add]

variable (p : Axis ρ) (rnd : Rat → Rat) (lock : ρ → Bool)

def result (m : MathOps) (s : Frame ρ) (g : V ρ) (i : ρ) :=
  if lock i then (s.w i,s.u i,s.v i) else
    let a := trainStep m p.rows s.step s.w (mask lock g) s.u s.v i
    (rnd a.1,a.2)

theorem frozen (s : Frame ρ) (g : V ρ) (i : ρ) (hi : lock i) :
    result p rnd lock m s g i = (s.w i,s.u i,s.v i) ∧
    clip m p.rows 1 (mask lock g) i = 0 := by
  simp [result,hi,clip,smul,mask]

theorem active (s : Frame ρ) (g : V ρ) (i : ρ) (hi : lock i = false) :
    let r := trainStep m (p.rows.filter (fun k => !lock k)) s.step s.w g s.u s.v i
    result p rnd lock m s g i = (rnd r.1,r.2) := by
  simp only [result,hi, Bool.false_eq_true,↓reduceIte,trainStep,clip, active_norm, smul]
  simp [mask,hi]

theorem nonnegative (s : Frame ρ) (g : V ρ) (i : ρ) (hi : 0 ≤ s.v i) :
    0 ≤ (result p rnd lock m s g i).2.2 := by
  unfold result
  split
  · exact hi
  · exact (second_domain hi (clip m p.rows 1 (mask lock g) i) s.step).1

def optimize (m : MathOps) (h : Header) (s : Frame ρ) (g : V ρ) : Frame ρ :=
  let r := result p rnd lock m s g
  let d := h.batch.advance h.train.length s.epoch s.cursor
  ⟨⟨fun i => (r i).1, fun i => (r i).2.1,fun i => (r i).2.2,
     s.step+1,d.2,s.seed,[]⟩,d.1⟩

theorem commit (h : Header) (ok : h.Good) (s : Frame ρ) (valid : Valid h s) (g : V ρ) :
    let t := optimize p rnd lock m h s g
    Valid h t ∧ t.step = s.step+1 ∧ t.step*h.batch.size = s.step*h.batch.size+h.batch.size ∧
    (∀ i, lock i → (t.w i,t.u i,t.v i) = (s.w i,s.u i,s.v i)) :=
  ⟨⟨h.batch.next ok.2.1 valid.1, Nat.zero_le 256,valid.2.2.1,
    fun i => nonnegative p rnd lock s g i (valid.2.2.2 i)⟩,
    rfl,Nat.succ_mul ..,fun i hi => (frozen p rnd lock s g i hi).1⟩


/-- Training images carry the header and both optimizer accumulators.
    Inference retains neither data identity nor optimizer state. -/
structure Image (ρ : Type) where
  header : Header
  state : Session.Snapshot ρ
  epoch : Nat

def save (h : Header) (s : Frame ρ) : Image ρ :=
  ⟨h,Session.save s.toState,s.epoch⟩

def load (h : Header) (i : Image ρ) : Option (Frame ρ) := do
  if h ≠ i.header then none else
  let t ← Session.load i.state
  let s : Frame ρ := ⟨t,i.epoch⟩
  if h.batch.Aligned h.train.length s.step s.epoch s.cursor ∧ s.prompt.length ≤ 256 ∧
      s.seed < 2^32 ∧ ∀ k ∈ p.rows, 0 ≤ s.v k then some s else none

theorem checked (h : Header) (i : Image ρ) (s : Frame ρ) :
    load p h i = some s ↔ h = i.header ∧ Session.load i.state = some s.toState ∧
      i.epoch = s.epoch ∧ Valid h s := by
  have all (t : Session.State ρ) :
      (∀ k ∈ p.rows, 0 ≤ t.v k) ↔ ∀ k, 0 ≤ t.v k :=
    ⟨fun f k => f k (p.full k),fun f k _ => f k⟩
  cases s
  by_cases same : h = i.header
  · cases e : Session.load i.state with
    | none => simp [load,e,same]
    | some t =>
      simp [load,e,same,Valid,all]
      grind
  · simp [load,same]

theorem roundtrip (h : Header) (s : Frame ρ) (v : Valid h s) :
    load p h (save h s) = some s :=
  (checked p h _ s).mpr ⟨rfl,Session.restore _,rfl,v⟩

structure View (ρ : Type) where
  model : Model
  w : V ρ
  prompt : List Byte
  seed : Nat

def project (family : Model) (s : Frame ρ) : View ρ :=
  ⟨family,s.w,s.prompt,s.seed⟩

abbrev Export (ρ : Type) := Model × V ρ × List Nat × Nat

def exportView (v : View ρ) : Export ρ :=
  (v.model,v.w,Session.encode v.prompt,v.seed)

def importView (family : Model) (i : Export ρ) : Option (View ρ) := do
  let bytes ← Session.decode i.2.2.1
  if family = i.1 ∧ bytes.length ≤ 256 ∧ i.2.2.2 < 2^32 then
    some ⟨family,i.2.1,bytes,i.2.2.2⟩ else none

theorem inference (h : Header) (s : Frame ρ) (v : Valid h s) :
    importView h.model (exportView (project h.model s)) = some (project h.model s) := by
  simp [importView,exportView,project,Session.byte_roundtrip,v.2.1,v.2.2.1]

/-- All fields accessible to a read-only operation are explicit in View. -/
inductive Read
  | validate (offset : Nat) (q : Window)
  | prefill (text : List Byte)
  | sample (k : Nat) (temp : Rat)
  | reject

inductive Reply
  | loss (nats bits perplexity : Rat)
  | logits (x pr : V C)
  | emitted (b : Byte) (x pr : V C)
  | trained (loss : Rat)
  | restored
  | refused

def probabilities (m : MathOps) (v : Axis C) (x : V C) :=
  prob m v.rows (peak x v.rows) x

def logits (w : V ρ) (text : List Byte) : V C :=
  Node.vals (graph w (Session.atByte text) (text.length-1))

def observe (held : List Byte) (s : View ρ) : Read → View ρ × Reply
  | .validate offset q =>
    let held := held.drop offset
    if q.Good held.length then
      let j := (batch hm vocab graph s.w held 0 q).x
      (s,.loss j (j/m.log 2) (m.exp j))
    else (s,.refused)
  | .prefill text =>
    if text = [] ∨ 256 < text.length then (s,.refused)
    else
      let x := logits graph s.w text
      ({s with prompt := text},.logits x (probabilities m vocab x))
  | .sample k temp =>
    if s.prompt = [] ∨ k = 0 ∨ 256 < k ∨ temp < 0 then (s,.refused)
    else
      let x := logits graph s.w s.prompt
      match generate m x vocab.rows k temp s.seed with
      | (none,_) => (s,.refused)
      | (some b,seed) =>
        ({s with seed,prompt := Session.append 256 s.prompt b},.emitted b x (probabilities m vocab x))
  | .reject => (s,.refused)

theorem validation (held : List Byte) (s : View ρ) (offset : Nat) (q : Window) :
    (observe hm vocab graph held s (.validate offset q)).1 = s := by
  simp only [observe]
  split <;> rfl

include hm in
theorem stream (x : V C) (k : Nat) (temp : Rat) (seed : Nat)
    (hk : 0 < k) (ht : 0 ≤ temp) :
    ∃ b, generate m x vocab.rows k temp seed =
      (some b, if temp = 0 then seed else next seed) := by
  have len := (top_k x vocab.rows k).1
  have nonempty : (order x vocab.rows).take k ≠ [] := by
    have := List.length_pos_iff.mpr vocab.nonempty
    intro e
    rw [e,List.length_nil] at len
    omega
  unfold generate
  cases e : (order x vocab.rows).take k with
  | nil => contradiction
  | cons i t =>
    simp only [show ¬temp < 0 by grind,↓reduceIte]
    by_cases z : temp = 0
    · exact ⟨i,by simp [z]⟩
    · obtain ⟨b,_,_,_,draw,_⟩ :=
        select (i::t) (weight m x i temp) seed (by simp) (fun _ _ => hm.exp _)
      exact ⟨b,by simp [z,draw]⟩


end GPT.Lifetime

namespace GPT.Lifetime
open GPT.NN GPT.Rewrite GPT.Decoding
variable {ρ : Type} {p : Axis ρ} {m : MathOps} (hm : Signs m)
    (vocab : Axis C) (graph : Graph p) (rnd : Rat → Rat) (lock : ρ → Bool)

inductive Action
  | train (certified : Bool)
  | read (op : Read)
  | reload

def applyView (s : Frame ρ) (v : View ρ) :=
  { s with prompt := v.prompt, seed := v.seed }

def command (h : Header) (s : Frame ρ) : Action → Frame ρ × Reply
  | .train certified =>
    if certified ∧ h.batch.Good h.train.length ∧ s.cursor+h.batch.size < h.train.length then
      let z := batch hm vocab graph s.w h.train s.cursor h.batch
      (optimize p rnd lock m h s (z.back 1),.trained z.x)
    else (s,.refused)
  | .read op =>
    let y := observe hm vocab graph h.valid (project h.model s) op
    (applyView s y.1,y.2)
  | .reload =>
    match load p h (save h s) with
    | none => (s,.refused)
    | some t => (t,.restored)

def updates : Reply → Nat | .trained _ => 1 | _ => 0

/-- The reply determines the required invalidation and the only legal
    writes to state. An accepted reload starts a new cache generation. -/
def Effect (s t : Frame ρ) : Reply → Prop
  | .trained _ => t.prompt = [] ∧ t.seed = s.seed
  | .logits _ _ => t.w = s.w ∧ t.seed = s.seed
  | .emitted b _ _ => t.w = s.w ∧ t.prompt = Session.append 256 s.prompt b
  | _ => t = s

def Law (h : Header) (s : Frame ρ) (y : Frame ρ × Reply) :=
  Valid h y.1 ∧ Effect s y.1 y.2 ∧ y.1.step = s.step + updates y.2 ∧
  ∀ i, lock i → (y.1.w i,y.1.u i,y.1.v i) = (s.w i,s.u i,s.v i)

theorem read_law (h : Header) (s : Frame ρ) (v : Valid h s) (op : Read) :
    Law lock h s (command hm vocab graph rnd lock h s (.read op)) := by
  obtain ⟨a,b,c,d⟩ := v
  cases op with
  | reject => exact ⟨⟨a,b,c,d⟩,rfl,rfl,fun _ _ => rfl⟩
  | validate _ q =>
    simp only [command,observe]
    split <;> exact ⟨⟨a,b,c,d⟩,rfl,rfl,fun _ _ => rfl⟩
  | prefill t =>
    simp only [command,observe]
    split
    · exact ⟨⟨a,b,c,d⟩,rfl,rfl,fun _ _ => rfl⟩
    · rename_i valid
      exact ⟨⟨a,show t.length ≤ 256 by omega,c,d⟩,⟨rfl,rfl⟩,rfl,fun _ _ => rfl⟩
  | sample k temp =>
    simp only [command,observe,project]
    by_cases invalid : s.prompt = [] ∨ k = 0 ∨ 256 < k ∨ temp < 0 <;> simp only [invalid,↓reduceIte]
    · exact ⟨⟨a,b,c,d⟩,rfl,rfl,fun _ _ => rfl⟩
    · obtain ⟨j,gen⟩ := stream hm vocab (logits graph s.w s.prompt) k temp s.seed
        (by omega) (by grind)
      rw [gen]
      have len := (Session.invalidate (fun _ => ()) 256 s.prompt j b).2
      have seed : (if temp = 0 then s.seed else next s.seed) < 2^32 := by
        split
        · exact c
        · exact Nat.mod_lt _ (by decide)
      exact ⟨⟨a,len,seed,d⟩,⟨rfl,rfl⟩,rfl,fun _ _ => rfl⟩

theorem law (h : Header) (ok : h.Good) (s : Frame ρ) (v : Valid h s) (a : Action) :
    Law lock h s (command hm vocab graph rnd lock h s a) := by
  cases a with
  | read op => exact read_law hm vocab graph rnd lock h s v op
  | reload =>
    rw [command,roundtrip p h s v]
    exact ⟨v,rfl,rfl,fun _ _ => rfl⟩
  | train accepted =>
    simp only [command]
    split
    · let z := batch hm vocab graph s.w h.train s.cursor h.batch
      obtain ⟨next,step,_,freeze⟩ := commit p rnd lock (m:=m) h ok s v (z.back 1)
      exact ⟨next,⟨rfl,rfl⟩,step,freeze⟩
    · exact ⟨v,rfl,rfl,fun _ _ => rfl⟩

theorem trained (h : Header) (ok : h.Good) (s : Frame ρ) (v : Valid h s) (certified : Bool) :
    updates (command hm vocab graph rnd lock h s (.train certified)).2 =
      if certified then 1 else 0 := by
  obtain ⟨_,_,_,_,fit⟩ := h.batch.offset ok.2.1 v.1
  cases certified <;> simp [command,fit,ok.2.1,updates]

def run {S A B : Type} (step : S → A → S × B) (s : S) : List A → S × List B
  | [] => (s,[])
  | a::as =>
    let (t,y) := step s a
    let (last,ys) := run step t as
    (last,y::ys)

theorem compose {S A B : Type} (step : S → A → S × B) (s : S) (a b : List A) :
    let x := run step s a
    let y := run step x.1 b
    run step s (a++b) = (y.1,x.2++y.2) := by
  induction a generalizing s with
  | nil => rfl
  | cons i is ih => simp only [List.cons_append,run,ih]

def trainedCount : Action → Nat | .train true => 1 | _ => 0

theorem history (h : Header) (ok : h.Good) (s : Frame ρ) (v : Valid h s) (as : List Action) :
    let y := run (command hm vocab graph rnd lock h) s as
    Valid h y.1 ∧ y.1.step = s.step + (as.map trainedCount).sum ∧
    (y.2.map updates).sum = (as.map trainedCount).sum ∧
    ∀ i, lock i → (y.1.w i,y.1.u i,y.1.v i) = (s.w i,s.u i,s.v i) := by
  induction as generalizing s with
  | nil => exact ⟨v,rfl,rfl,fun _ _ => rfl⟩
  | cons a as ih =>
    let y := command hm vocab graph rnd lock h s a
    obtain ⟨v',_,st,f⟩ := law hm vocab graph rnd lock h ok s v a
    obtain ⟨v'',st',ans,f'⟩ := ih y.1 v'
    have matchCount : updates y.2 = trainedCount a := by
      cases a with
      | train c => cases c <;> exact trained hm vocab graph rnd lock h ok s v _
      | reload => simp [y,command,roundtrip p h s v,updates,trainedCount]
      | read op =>
        have le := (read_law hm vocab graph rnd lock h s v op).2.2.1
        exact (Nat.add_left_cancel (show s.step + updates
          (command hm vocab graph rnd lock h s (.read op)).2 = s.step + 0 from le.symm))
    refine ⟨v'',?_,?_,fun i hi => (f' i hi).trans (f i hi)⟩
    · simp only [run,List.map_cons,List.sum_cons]
      exact st'.trans (by unfold y; rw [st,matchCount,Nat.add_assoc])
    · simp only [run,List.map_cons,List.sum_cons]
      rw [ans,matchCount]


theorem readback (h : Header) (s : Frame ρ) (op : Read) :
    let y := command hm vocab graph rnd lock h s (.read op)
    observe hm vocab graph h.valid (project h.model s) op = (project h.model y.1,y.2) := by
  cases op with
  | reject => rfl
  | validate _ q | prefill q =>
    simp only [command,observe]
    split <;> rfl
  | sample k temp =>
    simp only [command,observe,project]
    by_cases invalid : s.prompt = [] ∨ k = 0 ∨ 256 < k ∨ temp < 0
    · simp only [invalid,↓reduceIte]; rfl
    · simp only [invalid,↓reduceIte]
      cases generate m (logits graph s.w s.prompt) vocab.rows k temp s.seed with
      | mk ch seed => cases ch <;> rfl

theorem inference_trace (h : Header) (s : Frame ρ) (v : Valid h s) (ops : List Read) :
    let y := run (command hm vocab graph rnd lock h) s (ops.map Action.read)
    (importView h.model (exportView (project h.model s))).map
      (fun t => run (observe hm vocab graph h.valid) t ops) = some (project h.model y.1,y.2) := by
  rw [inference h s v]
  suffices ∀ t : Frame ρ, let a := run (command hm vocab graph rnd lock h) t (ops.map Action.read)
      run (observe hm vocab graph h.valid) (project h.model t) ops = (project h.model a.1,a.2)
      from congrArg some (this s)
  clear s v
  induction ops with
  | nil => intro t; rfl
  | cons a as ih =>
    intro t
    simp only [List.map_cons,run,readback hm vocab graph rnd lock h,ih]

theorem resume (h : Header) (ok : h.Good) (s : Frame ρ) (v : Valid h s)
    {direct : Graph p} (same : graph = direct) (before after : List Action) :
    let x := run (command hm vocab graph rnd lock h) s before
    (load p h (save h x.1)).map (fun t =>
      let y := run (command hm vocab direct rnd lock h) t after
      (y.1,x.2++y.2)) =
      some (run (command hm vocab direct rnd lock h) s (before++after)) := by
  subst direct
  have entry' := (history hm vocab graph rnd lock h ok s v before).1
  dsimp only
  rw [roundtrip p _ _ entry',compose]
  rfl

end GPT.Lifetime
