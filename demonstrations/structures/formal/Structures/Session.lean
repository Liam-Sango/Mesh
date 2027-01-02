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

-- M04, M09. Scan the assembled entries between distinct interiors
-- before consulting any local key. A coupled partition has no usable
-- private responses. Returning from it is a cold build.
structure PartitionKeys (K : Type) where
  components : Keys K
  cross : List Rat

def coupled (entries : List Rat) := entries.any (fun x => decide (x ≠ 0))

theorem coupled_spec (entries : List Rat) :
    coupled entries = true ↔ ∃ x ∈ entries, x ≠ 0 := by simp [coupled]

def retainedKey {K : Type} (p : PartitionKeys K) : Keys (Option K) :=
  fun i => if coupled p.cross then none else some (p.components i)

def partitionDirty {K : Type} [DecidableEq K] (old next : PartitionKeys K) (i : Nat) :=
  coupled next.cross || coupled old.cross || decide (old.components i ≠ next.components i)

theorem partition_cover {K : Type} [DecidableEq K] (old next : PartitionKeys K)
    (i : Nat) (hit : partitionDirty old next i = false) :
    retainedKey old i = retainedKey next i := by
  simp [partitionDirty] at hit
  simp [retainedKey,hit.1.1,hit.1.2,hit.2]

theorem partition_refresh {K C : Type} [DecidableEq K] (old next : PartitionKeys K)
    (build : K → C) :
    refresh (table (retainedKey old) (Option.map build)) (retainedKey next)
      (Option.map build) (partitionDirty old next) =
        table (retainedKey next) (Option.map build) :=
  reuse _ _ _ _ (partition_cover old next)

theorem retire_partition {K C : Type} [DecidableEq K] (old next : PartitionKeys K)
    (build : K → C) (link : ∃ x ∈ next.cross, x ≠ 0) (i : Nat) :
    partitionDirty old next i = true ∧ partitionDirty next old i = true ∧
    refresh (table (retainedKey old) (Option.map build)) (retainedKey next)
      (Option.map build) (partitionDirty old next) i = none := by
  rw [partition_refresh]
  simp [partitionDirty,table,retainedKey,(coupled_spec _).mpr link]

-- T08. In (end, upper, lower) order, sum spring forces less the
-- applied load. Independent cuts eliminate the end from both paths.
def guideResidual (p q k y x z : Rat) : Rat × Rat × Rat :=
  (4*y-2*x-2*z-4, (p+2+k)*x-2*y-k*z, (q+2+k)*z-2*y-k*x)

theorem guide_cuts (p q k y x z : Rat) :
    guideResidual p q k y x z = (0,0,0) ↔
      p*x + q*z = 4 ∧ (p+2+2*k)*x = (q+2+2*k)*z ∧ 2*y = 2+x+z := by
  simp only [guideResidual,Prod.mk.injEq]
  grind

theorem link_field (y x z : Rat) :
    guideResidual 6 2 2 y x z = (0,0,0) ↔ y = 14/9 ∧ x = 4/9 ∧ z = 2/3 := by
  rw [guide_cuts]
  grind

theorem link_witness :
    coupled [-2,-2] = true ∧
    guideResidual 6 2 0 (8/5) (2/5) (4/5) = (0,0,0) ∧
    guideResidual 6 2 2 (8/5) (2/5) (4/5) = (0,-4/5,4/5) := by
  refine ⟨by decide,?_⟩
  simp only [guideResidual,Prod.mk.injEq]
  grind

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
