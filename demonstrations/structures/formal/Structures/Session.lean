import Structures.Condensation
import Structures.Analysis

namespace Structures

-- A product stores the complete immutable physical description D alongside
-- each reduction certificate. The original solution is selected by
-- uniqueness. Loss of rank and other negative results are explicit events.
structure Job (D X Y : Type) where
  model : D
  physical : X → Prop
  condensed : Y → Prop
  law : Reduction X Y physical condensed
  determinate : ∀ x z, physical x → physical z → x = z
  direct : X
  check : physical direct
  reducedAnswer : Y
  accepted : condensed reducedAnswer

variable {D X Y O : Type}
def restore (j : Job D X Y) := j.law.lift j.reducedAnswer

theorem recover_all (j : Job D X Y) : restore j = j.direct :=
  j.determinate _ _ (j.law.sound _ j.accepted) j.check

-- Each cached item has an explicit key. For an interior this includes
-- every constituent record, layout, and the RHS when caching a load.
-- Indexing by Nat permits reused members and nested ancestors.
abbrev Keys (K : Type) := Nat → K
def table {K C : Type} (keys : Keys K) (compute : K → C) := fun i => compute (keys i)
def refresh {K C : Type} (cache : Nat → C) (next : Keys K) (compute : K → C)
    (dirty : Nat → Bool) := fun i => if dirty i then compute (next i) else cache i

theorem reuse {K C : Type} (old next : Keys K) (build : K → C) (dirty : Nat → Bool)
    (cover : ∀ i, dirty i = false → old i = next i) :
    refresh (table old build) next build dirty = table next build := by
  funext i
  unfold refresh table
  cases h : dirty i with
  | true => simp
  | false => simp [cover i h]

theorem same_block {ι κ : Type} (m n : Interior ι κ) (same : m = n)
    (y : V ι) : recover m y = recover n y := by rw [same]

inductive Action (D X Y O : Type) where
  | commit (job : Job D X Y)
  | query (read : D → X → O)
  | reject (report : O)

abbrev Session (D X Y O : Type) := Job D X Y × List O

def act (solve : Job D X Y → X) (s : Session D X Y O) : Action D X Y O → Session D X Y O
  | .commit j => (j,s.2)
  | .query read => (s.1,s.2 ++ [read s.1.model (solve s.1)])
  | .reject report => (s.1,s.2 ++ [report])

theorem step (s : Session D X Y O) (a : Action D X Y O) :
    act restore s a = act Job.direct s a := by
  cases a <;> simp only [act,recover_all]

theorem pipeline (s : Session D X Y O) (as : List (Action D X Y O)) :
    as.foldl (act restore) s = as.foldl (act Job.direct) s := by
  induction as generalizing s with
  | nil => rfl
  | cons a as ih => rw [List.foldl_cons,List.foldl_cons,step,ih]

theorem checkpoint (s : Session D X Y O) (pre post : List (Action D X Y O)) :
    post.foldl (act restore) (pre.foldl (act Job.direct) s) =
      (pre++post).foldl (act restore) s := by rw [List.foldl_append,pipeline s pre]

theorem rejected (s : Session D X Y O) (err : O) :
    (act restore s (.reject err)).1.model = s.1.model := rfl

theorem unchanged {ι κ : Type} (T : Op ι κ) (x y : V ι) (h : x = y) :
    T x = T y := congrArg T h

-- Convert an arbitrary rank-one correction into an actual solution
-- certificate. No assumption of equality of the two solutions is needed.
def rank_reduction {ι : Type} (A : Op ι ι) (s : List ι) (b w u f : V ι) (t : Rat)
    (lin : Lin A) (dir : A w = b) (base : A u = f)
    (safe : 1+t*dot s b w ≠ 0) (pos : PD s (edited s A b t)) :
    Reduction (V ι) Unit (fun x => edited s A b t x = f) (fun _ => True) where
  lift _ := ax u (correction t (dot s b u) (dot s b w)) w
  project _ := ()
  sound _ _ := rank_one s lin base dir t safe
  complete x h := by
    have le : Lin (edited s A b t) := by
      intro v r y
      unfold edited
      rw [lin,dot_ax]
      funext i
      unfold ax
      grind
    exact ⟨trivial,unique le pos ((rank_one s lin base dir t safe).trans h.symm)⟩

-- A trace of selective refreshes has the same cache observations as
-- fresh evaluation after every edit, including repeated and empty edits.
structure Edit (K : Type) where
  next : Keys K
  dirty : Nat → Bool

variable {K C : Type}

def validEdits (old : Keys K) : List (Edit K) → Prop
  | [] => True
  | e::es => (∀ i, e.dirty i = false → old i = e.next i) ∧ validEdits e.next es

def replay (build : K → C) (store : Nat → C) : List (Edit K) → List (Nat → C)
  | [] => []
  | e::es =>
    let v := refresh store e.next build e.dirty
    v::replay build v es

theorem refresh_all (build : K → C) (old : Keys K) (es : List (Edit K))
    (ok : validEdits old es) :
    replay build (table old build) es = es.map (fun e => table e.next build) := by
  induction es generalizing old with
  | nil => rfl
  | cons e es ih =>
    rw [validEdits] at ok
    rw [replay,reuse old e.next build e.dirty ok.1,ih _ ok.2,List.map_cons]

theorem damage_response {ι : Type} (s : List ι) (A : Op ι ι) (w b : V ι)
    (t : Rat) (dir : A w = b) (loss : 1+t*dot s b w = 0)
    (nonzero : w ≠ fun _ => 0) : ¬ PD s (edited s A b t) := by
  intro hp
  have h := hp w nonzero
  rw [loss_mode s w b t dir loss] at h
  have z : ∀ l : List ι, dot l w (fun _ => 0) = 0 := by
    intro l
    induction l with
    | nil => rfl
    | cons i l ih =>
      simp only [dot,total,List.map_cons,List.sum_cons] at ih ⊢
      rw [ih]
      grind
  rw [z] at h
  exact absurd h (by decide)

end Structures
