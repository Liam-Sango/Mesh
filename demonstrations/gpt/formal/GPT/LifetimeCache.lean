import GPT.Lifetime
import GPT.Combined

/-! A session can retain one block of prepared suffix weights. Its owner
    and revision must both agree. Snapshot restoration is a replacement
    even when the weights and update count happen to be unchanged. -/
namespace GPT.Lifetime
open GPT.NN GPT.Rewrite GPT.Decoding

variable {ρ κ α : Type}

structure Packing (ρ κ : Type) where
  pack : V ρ → κ
  read : κ → V ρ → V ρ
  exactRead : ∀ w, read (pack w) w = w

/-- Pack the same local 4×16×16 matrices per head in parameter order.
    A slot external to the block continues to use the original address. -/
def suffix (n k : Nat) (fits : k ≤ n) : Packing (Fin n) (V (Fin k)) where
  pack w i := w ⟨n-k+i.val,by omega⟩
  read a w i := if h : n-k ≤ i.val then a ⟨i.val-(n-k),by omega⟩ else w i
  exactRead w := by
    funext i
    split
    · apply congrArg w
      apply Fin.ext
      dsimp only
      omega
    · rfl

abbrev Stamp := Nat × Nat

def lookup (expected : Stamp) (stored : Option (Stamp × κ)) :=
  match stored with
  | none => none
  | some (tag,payload) => if tag = expected then some payload else none

theorem ownership (a b : Stamp) (payload : κ) :
    (lookup a (some (b,payload)) = some payload ↔ b = a) ∧
    (lookup a (some (b,payload)) = none ↔ b.1 ≠ a.1 ∨ b.2 ≠ a.2) := by
  simp [lookup,Prod.ext_iff]
  grind

structure Engine (ρ κ α : Type) where
  state : Frame ρ
  owner : Nat
  revision : Nat
  saved : Option (Stamp × κ)
  rows : List α

def Engine.tag (x : Engine ρ κ α) : Stamp := (x.owner,x.revision)

variable (packing : Packing ρ κ) (row : V ρ → List Byte → α)

def cold (owner revision : Nat) (s : Frame ρ) : Engine ρ κ α :=
  ⟨s,owner,revision,none,Session.rows (row s.w) s.prompt⟩

def replace (x : Engine ρ κ α) (t : Frame ρ) : Engine ρ κ α :=
  cold row x.owner (x.revision+1) t

def acquire (x : Engine ρ κ α) :=
  (lookup x.tag x.saved).getD (packing.pack x.state.w)

def Related (h : Header) (s : Frame ρ) (x : Engine ρ κ α) :=
  Valid h s ∧ x.state = s ∧
  (∀ payload, lookup x.tag x.saved = some payload → payload = packing.pack s.w) ∧
  x.rows = Session.rows (row s.w) s.prompt

theorem initial (owner rev : Nat) (h : Header) (s : Frame ρ) (v : Valid h s) :
    Related packing row h s (cold row owner rev s) :=
  ⟨v,rfl,(fun _ he => by cases he),rfl⟩

theorem invalidation (x : Engine ρ κ α) (h : Header) (t : Frame ρ) (v : Valid h t)
    (old : κ) :
    let y := replace row x t
    Related packing row h t y ∧ y.saved = none ∧ lookup y.tag (some (x.tag,old)) = none := by
  refine ⟨initial packing row _ _ h t v,rfl,(ownership ..).2.mpr (Or.inr ?_)⟩
  exact Nat.ne_of_lt (Nat.lt_succ_self _)

theorem recover (h : Header) (s : Frame ρ) (x : Engine ρ κ α) (r : Related packing row h s x) :
    acquire packing x = packing.pack s.w ∧ packing.read (acquire packing x) x.state.w = s.w := by
  have eq : acquire packing x = packing.pack s.w := by
    unfold acquire
    cases e : lookup x.tag x.saved with
    | none => simp [r.2.1]
    | some payload => exact r.2.2.1 payload e
  exact ⟨eq, by rw [eq,r.2.1,packing.exactRead]⟩

def retain (x : Engine ρ κ α) (t : Frame ρ) (rows : List α) : Engine ρ κ α :=
  {x with state := t, saved := some (x.tag,acquire packing x), rows}

theorem retained (h : Header) (s : Frame ρ) (x : Engine ρ κ α) (r : Related packing row h s x)
    (t : Frame ρ) (v : Valid h t) (eq : t.w = s.w) (rows : List α)
    (ok : rows = Session.rows (row t.w) t.prompt) :
    Related packing row h t (retain packing x t rows) ∧
    lookup (retain packing x t rows).tag (retain packing x t rows).saved =
      some (acquire packing x) := by
  have hit : lookup (retain packing x t rows).tag (retain packing x t rows).saved =
      some (acquire packing x) := by simp [lookup,retain,Engine.tag]
  refine ⟨⟨v,rfl,?_,ok⟩,hit⟩
  intro payload same
  rw [hit] at same
  rw [← Option.some.inj same, eq,(recover packing row h s x r).1]

/-- A rejected call is atomic. A validation changes no prompt. Eviction
    uses Session.update to rebuild all rows at shifted positions. -/
def finish (x : Engine ρ κ α) (t : Frame ρ) : Reply → Engine ρ κ α
  | .refused => x
  | .trained _ | .restored => replace row x t
  | .loss .. => retain packing x t x.rows
  | .logits .. => retain packing x t (Session.rows (row t.w) t.prompt)
  | .emitted b _ _ =>
    retain packing x t (Session.update (row x.state.w) 256 x.state.prompt b x.rows)

theorem preserves (lock : ρ → Bool) (h : Header) (s : Frame ρ) (x : Engine ρ κ α)
    (r : Related packing row h s x) (t : Frame ρ) (a : Reply) (ok : Law lock h s (t,a)) :
    Related packing row h t (finish packing row x t a) := by
  obtain ⟨v,e,_⟩ := ok
  cases a <;> simp only [finish,Effect] at e ⊢
  case refused => rw [e]; exact r
  case trained | restored => exact initial packing row _ _ h t v
  case loss =>
    rw [e]
    exact (retained packing row h s x r s r.1 rfl _ r.2.2.2).1
  case logits => exact (retained packing row h s x r t v e.1 _ rfl).1
  case emitted =>
    apply (retained packing row h s x r t v e.1 _ ?_).1
    rw [r.2.1,r.2.2.2,e.1,e.2]
    exact (Session.invalidate (row s.w) 256 s.prompt _ r.1.2.1).1

variable {p : Axis ρ} {m : MathOps} (hm : Signs m) (vocab : Axis C)
    (compact direct : Graph p) (rnd : Rat → Rat) (lock : ρ → Bool)

def execute (h : Header) (x : Engine ρ κ α) (a : Action) :=
  let s := {x.state with w := packing.read (acquire packing x) x.state.w}
  let y := command hm vocab compact rnd lock h s a
  (finish packing row x y.1 y.2,y.2)

theorem action (same : compact = direct) (h : Header) (ok : h.Good) (s : Frame ρ)
    (x : Engine ρ κ α) (r : Related packing row h s x) (a : Action) :
    let y := execute packing row hm vocab compact rnd lock h x a
    let z := command hm vocab direct rnd lock h s a
    Related packing row h z.1 y.1 ∧ y.2 = z.2 := by
  dsimp only [execute]
  rw [(recover packing row h s x r).2,r.2.1,same]
  exact ⟨preserves packing row lock h s x r _ _ (law hm vocab direct rnd lock h ok s r.1 a),rfl⟩

theorem trajectory (same : compact = direct) (h : Header) (ok : h.Good) (s : Frame ρ)
    (x : Engine ρ κ α) (r : Related packing row h s x) (as : List Action) :
    let y := run (execute packing row hm vocab compact rnd lock h) x as
    let z := run (command hm vocab direct rnd lock h) s as
    Related packing row h z.1 y.1 ∧ y.2 = z.2 := by
  induction as generalizing x s with
  | nil => exact ⟨r,rfl⟩
  | cons a as ih =>
    obtain ⟨link,answer⟩ := action packing row hm vocab compact direct rnd lock same h ok s x r a
    obtain ⟨last,tail⟩ := ih _ _ link
    exact ⟨last,congr (congrArg List.cons answer) tail⟩


/-- Specialize the suffix packing to the concrete four-block graph. -/
def pairPacking : Packing Combined.Param (V (Fin 1664)) where
  pack w i := w ⟨109440+i.val,by omega⟩
  read a w i := if h : 109440 ≤ i.val ∧ i.val < 111104 then a ⟨i.val-109440,by omega⟩ else w i
  exactRead w := by
    funext i
    split
    · apply congrArg w
      apply Fin.ext
      dsimp only
      omega
    · rfl

def mixedPacking : Packing Combined.Param (V (Fin 9216) × V (Fin 1664)) where
  pack w := ((suffix 499520 9216 (by decide)).pack w,pairPacking.pack w)
  read a w := pairPacking.read a.2 ((suffix 499520 9216 (by decide)).read a.1 w)
  exactRead w := by rw [Packing.exactRead,Packing.exactRead]
def mixedLock (h : Header) (i : Combined.Param) := h.freeze && factor .combined i

theorem combined (h : Header) (ok : h.Good) (owner : Nat) (s : Frame Combined.Param)
    (v : Valid h s) (as : List Action) :
    let shape := Combined.shapeSpec
    let row := Combined.lastRow Combined.axis hm shape rnd true
    let graph := Combined.logits Combined.axis hm shape rnd
    let y := run (execute mixedPacking row hm shape.vocab (graph true) rnd (mixedLock h) h)
      (cold row owner 0 s) as
    let z := run (command hm shape.vocab (graph false) rnd (mixedLock h) h) s as
    Related mixedPacking row h z.1 y.1 ∧ y.2 = z.2 ∧
      y.1.rows = Combined.cache Combined.axis hm shape rnd false z.1.w z.1.prompt := by
  let row := Combined.lastRow Combined.axis hm Combined.shapeSpec rnd true
  let graph := Combined.logits Combined.axis hm Combined.shapeSpec rnd
  obtain ⟨rel,eq⟩ := trajectory mixedPacking row hm Combined.shapeSpec.vocab
    (graph true) (graph false) rnd (mixedLock h)
    (Combined.logits_eq Combined.axis hm Combined.shapeSpec rnd) h ok s _
    (initial mixedPacking row owner 0 h s v) as
  refine ⟨rel,eq,?_⟩
  rw [rel.2.2.2,Combined.cache_rows]
  have e (w : V Combined.Param) : row w = Combined.lastRow Combined.axis hm Combined.shapeSpec rnd false w := by
    funext text
    simp only [row,Combined.lastRow,Combined.forward_eq]
  rw [e]

abbrev Wide := Fin 501952
def wideAxis := Combined.ordered 501952 (by decide)
def widePacking := suffix 501952 1024 (by decide)
def wideLock (h : Header) (i : Wide) := h.freeze && factor .expanded i

def wideSlot (a : Fin 4) (i j : Fin 16) : Wide :=
  ⟨500928+256*a.val+16*i.val+j.val,by omega⟩

variable (layout : Session.Layout wideAxis 16 2)

def wideSpecial (z : Wide → Node wideAxis.rows) : Special wideAxis 16 2 :=
  {layout.weights z with A := fun a i j => z (wideSlot a i j)}

def wideGraph (route : Bool) : Graph wideAxis :=
  fun w =>
    let z := Session.nodes wideAxis (start w 0).toState
    model wideAxis hm Combined.shapeSpec rnd route .expanded (wideSpecial layout z)
      (layout.layer z) (layout.network z)

def wideRow (w : V Wide) :=
  let z := Session.nodes wideAxis (start w 0).toState
  Prefix.lastRow wideAxis hm Combined.shapeSpec rnd true .expanded (wideSpecial layout z)
    (layout.layer z) (layout.network z)

theorem wide_eq : wideGraph hm rnd layout true = wideGraph hm rnd layout false := by
  funext w input
  apply Rewrite.logits

theorem expanded (h : Header) (ok : h.Good) (owner : Nat) (s : Frame Wide)
    (v : Valid h s) (as : List Action) :
    let row := wideRow hm rnd layout
    let graph := wideGraph hm rnd layout
    let y := run (execute widePacking row hm Combined.shapeSpec.vocab (graph true) rnd
      (wideLock h) h) (cold row owner 0 s) as
    let z := run (command hm Combined.shapeSpec.vocab (graph false) rnd (wideLock h) h) s as
    Related widePacking row h z.1 y.1 ∧ y.2 = z.2 :=
  trajectory widePacking (wideRow hm rnd layout) hm Combined.shapeSpec.vocab
    _ _ rnd (wideLock h) (wide_eq hm rnd layout) h ok s _
    (initial widePacking _ owner 0 h s v) as

theorem wide_cache (w : V Wide) (s : List Byte) :
    let z := Session.nodes wideAxis (start w 0).toState
    Session.rows (wideRow hm rnd layout w) s =
      Prefix.cache wideAxis hm Combined.shapeSpec rnd false .expanded (wideSpecial layout z)
        (layout.layer z) (layout.network z) s := by
  dsimp only [wideRow]
  rw [← Prefix.cache_routes,Prefix.cache_eq]

end GPT.Lifetime
