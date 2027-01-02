import Volume.Rows

/-! A CP term is one outer product. A row can be a convolution, a sample,
a weighted interpolation, or a reduction. The proof uses no positivity. -/
namespace Volume

structure Term (X Y Z : Type) where
  x : X → Rat
  y : Y → Rat
  z : Z → Rat

abbrev Field (X Y Z : Type) := X → Y → Z → Rat
abbrev CP (X Y Z : Type) := List (Term X Y Z)

variable {X Y Z : Type}

def outer (a : Term X Y Z) : Field X Y Z :=
  fun i j k => a.x i * a.y j * a.z k

def decode : CP X Y Z → Field X Y Z
  | [] => fun _ _ _ => 0
  | a :: rest => fun i j k => outer a i j k + decode rest i j k

def dense (x : Row X) (y : Row Y) (z : Row Z) (f : Field X Y Z) : Rat :=
  dot (fun i => dot (fun j => dot (f i j) z) y) x

def compact (x : Row X) (y : Row Y) (z : Row Z) : CP X Y Z → Rat
  | [] => 0
  | a :: rest => dot a.x x * dot a.y y * dot a.z z + compact x y z rest

theorem dense_add (x : Row X) (y : Row Y) (z : Row Z) (f g : Field X Y Z) :
    dense x y z (fun i j k => f i j k + g i j k) = dense x y z f + dense x y z g := by
  simp only [dense, dot_add]

theorem dense_outer (x : Row X) (y : Row Y) (z : Row Z) (a : Term X Y Z) :
    dense x y z (outer a) = dot a.x x * dot a.y y * dot a.z z := by
  unfold dense outer
  simp only [dot_scale, dot_right]

theorem observation (x : Row X) (y : Row Y) (z : Row Z) (r : CP X Y Z) :
    compact x y z r = dense x y z (decode r) := by
  induction r with
  | nil => simp only [compact, decode, dense, dot_zero]
  | cons a r ih => rw [compact, decode, dense_add, dense_outer, ih]

structure Step (X Y Z : Type) where
  x : X → Row X
  y : Y → Row Y
  z : Z → Row Z

def transform (s : Step X Y Z) (a : Term X Y Z) : Term X Y Z :=
  ⟨fun i => dot a.x (s.x i), fun j => dot a.y (s.y j), fun k => dot a.z (s.z k)⟩

def applyCP (s : Step X Y Z) (r : CP X Y Z) := r.map (transform s)

def applyDense (s : Step X Y Z) (f : Field X Y Z) : Field X Y Z :=
  fun i j k => dense (s.x i) (s.y j) (s.z k) f

theorem step_correct (s : Step X Y Z) (r : CP X Y Z) :
    decode (applyCP s r) = applyDense s (decode r) := by
  funext i j k
  unfold applyDense
  rw [← observation]
  induction r with
  | nil => rfl
  | cons a r ih =>
    change outer (transform s a) i j k + decode (applyCP s r) i j k = _
    rw [ih]
    rfl

def evolve (ss : List (Step X Y Z)) (r : CP X Y Z) :=
  ss.foldl (fun state s => applyCP s state) r

def conventional (ss : List (Step X Y Z)) (f : Field X Y Z) :=
  ss.foldl (fun state s => applyDense s state) f

theorem pipeline (ss : List (Step X Y Z)) (r : CP X Y Z) :
    decode (evolve ss r) = conventional ss (decode r) := by
  induction ss generalizing r with
  | nil => rfl
  | cons s ss ih => exact (ih (applyCP s r)).trans (by rw [step_correct]; rfl)

theorem rank_bound (ss : List (Step X Y Z)) (r : CP X Y Z) :
    (evolve ss r).length = r.length := by
  induction ss generalizing r with
  | nil => rfl
  | cons s ss ih => exact (ih (applyCP s r)).trans (List.length_map _)

theorem readout (ss : List (Step X Y Z)) (r : CP X Y Z) (x : Row X) (y : Row Y) (z : Row Z) :
    compact x y z (evolve ss r) = dense x y z (conventional ss (decode r)) := by
  rw [observation, pipeline]

theorem depth (ss : List (Step X Y Z)) (r : CP X Y Z) (i : X) (j : Y) (ks : List Z) :
    compact (pick i) (pick j) (unitWeights ks) (evolve ss r) =
      (ks.map (conventional ss (decode r) i j)).sum := by
  rw [readout, dense, dot_pick, dot_pick, dot_sum]

theorem tile (ss : List (Step X Y Z)) (r : CP X Y Z) (points : List (X × Y × Z)) :
    points.map (fun p => compact (pick p.1) (pick p.2.1) (pick p.2.2) (evolve ss r)) =
      points.map (fun p => conventional ss (decode r) p.1 p.2.1 p.2.2) := by
  simp only [readout, dense, dot_pick]

/-- A finite sum of separately observed branches, e.g. the three
second differences of the same evolved state. No rank closure for a sum
of operators on a materialized volume is assumed. -/
theorem branches (paths : List (List (Step X Y Z))) (r : CP X Y Z)
    (x : Row X) (y : Row Y) (z : Row Z) :
    (paths.map (fun ss => compact x y z (evolve ss r))).sum =
    (paths.map (fun ss => dense x y z (conventional ss (decode r)))).sum := by
  simp only [readout]

end Volume
