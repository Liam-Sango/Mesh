import Inference.Incremental
import Inference.Optimization
import Inference.Reliability

namespace Inference

-- The slot set contains all model, observation and query-indicator
-- factors for this pass. Include every axis in the mass and MPE calls.
structure Job where
  d : Domains
  s : Scopes
  f : Model
  ids : List Nat
  axes : List Nat
  localRows : respects s f
  nonnegative : Positive f

structure Request (j : Job) where
  eliminated : List Nat
  plan : Plan
  valid : Valid j.s j.ids eliminated plan
  retained : Env
  mode : Mode

abbrev Store := Mode → Cache
def fresh (j : Job) : Store := fun m => run m j.d j.f

def explicit (j : Job) (q : Request j) : Rat :=
  collect q.mode (worlds j.d q.eliminated q.retained) (product j.f j.ids)

def answer (j : Job) (c : Store) (q : Request j) : Rat :=
  c q.mode q.plan q.retained

theorem ordered (j : Job) (qs : List (Request j)) :
    qs.map (answer j (fresh j)) = qs.map (explicit j) := by
  apply List.map_congr_left
  intro q _
  exact pipeline _ _ j.localRows j.nonnegative q.valid _

-- Semantic field includes unrequested assignments. A raw point query
-- requires no hidden variables and yields its exact unnormalized weight.
theorem all_points (j : Job) (p : Plan) (h : Valid j.s j.ids [] p) (x : Env) :
    fresh j .total p x = product j.f j.ids x := by
  change run _ _ _ _ _ = _
  rw [subtree _ _ j.localRows j.nonnegative _ h.localTest, ownership _ h.owners,
    any_order _ _ h.variables]
  rfl

def point (j : Job) (p : Plan) (x : Env) (z : Rat) :=
  normal z (fresh j .total p x)

theorem joint_law (j : Job) (raw whole : Plan)
    (hr : Valid j.s j.ids [] raw) (hw : Valid j.s j.ids j.axes whole) (x base : Env) :
    point j raw x (fresh j .total whole base) =
    normal (collect .total (worlds j.d j.axes base) (product j.f j.ids)) (product j.f j.ids x) := by
  unfold point
  rw [all_points _ _ hr]
  exact congrArg (fun z => normal z (product j.f j.ids x))
    (pipeline .total _ j.localRows j.nonnegative hw base)

-- Reads, save and rejected actions preserve the job. A new topology,
-- reset or restore may replace the entire certified job and discard caches.
inductive Action where
  | keep
  | reload (next : Job)
  | edit (next : Job) (dirty : List Nat)

def nextJob (j : Job) : Action → Job
  | .keep => j
  | .reload n | .edit n _ => n

def legal (j : Job) : Action → Prop
  | .edit n dirty => j.d = n.d ∧ Covers j.f n.f dirty
  | _ => True

def step (c : Store) : Action → Store
  | .keep => c
  | .reload n => fresh n
  | .edit n dirty => fun m => refresh m n.d (c m) n.f dirty

theorem advance (j : Job) (a : Action) (h : legal j a) :
    step (fresh j) a = fresh (nextJob j a) := by
  cases a with
  | keep | reload => rfl
  | edit n dirty =>
    obtain ⟨dom,covered⟩ := h
    funext m
    simp only [step,nextJob,fresh,dom,reprepare _ _ covered]

-- A frame can request different probes, orders or modes, with duplicates.
structure Frame where
  action : Action
  queries : (j : Job) → List (Request j)

def allowed (j : Job) : List Frame → Prop
  | [] => True
  | r::rs => legal j r.action ∧ allowed (nextJob j r.action) rs

def trace (j : Job) (c : Store) : List Frame → List (List Rat)
  | [] => []
  | r::rs => let n := nextJob j r.action
             let u := step c r.action
             (r.queries n).map (answer n u) :: trace n u rs

def direct (j : Job) : List Frame → List (List Rat)
  | [] => []
  | r::rs => let n := nextJob j r.action
             (r.queries n).map (explicit n) :: direct n rs

theorem sequence_equal (j : Job) (rs : List Frame) (h : allowed j rs) :
    trace j (fresh j) rs = direct j rs := by
  induction rs generalizing j with
  | nil => rfl
  | cons r rs ih =>
    simp only [trace,direct, advance j r.action h.1, ordered, ih _ h.2]

theorem restore (j : Job) (c : Store) (rs : List Frame) (h : allowed j rs) :
    trace j (step c (.reload j)) rs = direct j rs := sequence_equal _ _ h

theorem presentation {α : Type} (j : Job) (rs : List Frame) (h : allowed j rs)
    (display : List (List Rat) → α) :
    display (trace j (fresh j) rs) = display (direct j rs) := congrArg display (sequence_equal j rs h)

end Inference
