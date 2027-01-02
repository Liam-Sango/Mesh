import Volume.Bounds

/-! Contracting one axis can leave a compact two-dimensional field.
S49 absorbs the reduced axis into the first surviving factor. -/
namespace Volume

variable {X Y Z : Type}

def project (ks : List Z) (r : CP X Y Z) : List ((X → Rat) × (Y → Rat)) :=
  r.map fun t => (fun i => dot t.z (unitWeights ks) * t.x i, t.y)

def plane (i : X) (j : Y) : List ((X → Rat) × (Y → Rat)) → Rat
  | [] => 0
  | (u,v) :: rest => u i * v j + plane i j rest

theorem project_correct (ks : List Z) (r : CP X Y Z) (i : X) (j : Y) :
    plane i j (project ks r) = compact (pick i) (pick j) (unitWeights ks) r := by
  induction r with
  | nil => rfl
  | cons t r ih =>
    unfold project at *
    simp only [List.map_cons, plane, ih, compact, dot_pick]
    rw [Rat.mul_assoc, Rat.mul_comm (dot t.z _)]

theorem projected_tile (ss : List (Step X Y Z)) (r : CP X Y Z) (ks : List Z)
    (points : List (X × Y)) :
    points.map (fun p => plane p.1 p.2 (project ks (evolve ss r))) =
    points.map (fun p => (ks.map (conventional ss (decode r) p.1 p.2)).sum) := by
  simp only [project_correct, depth]

theorem project_terms (ss : List (Step X Y Z)) (r : CP X Y Z) (ks : List Z) :
    (project ks (evolve ss r)).length = r.length := by
  rw [project, List.length_map, rank_bound]

/-- Coexisting source, temporary and copied destination at publication.
These are counts of coefficient slots, not byte or allocator bounds. -/
theorem filter_publication {a b c : Nat} (r : Grid a b c) (s : Pass a b c) :
    perTerm (a+b+c) r + perTerm (a+b+c) (applyCP s r) + perTerm (a+b+c) (applyCP s r) =
    3 * (r.length * (a+b+c)) := by
  simp only [count, applyCP, List.length_map]
  omega

theorem projection_publication {a b c : Nat} (ss : List (Pass a b c)) (r : Grid a b c)
    (ks : List (Fin c)) :
    perTerm (a+b+c) (evolve ss r) + 2 * ((project ks (evolve ss r)).length * (a+b)) =
    r.length * (a+b+c) + 2 * (r.length * (a+b)) := by
  rw [coefficients, project_terms]

theorem total (ss : List (Step X Y Z)) (r : CP X Y Z) (xs : List X) (ys : List Y) (zs : List Z) :
    compact (unitWeights xs) (unitWeights ys) (unitWeights zs) (evolve ss r) =
    (xs.map fun i => (ys.map fun j => (zs.map (conventional ss (decode r) i j)).sum).sum).sum := by
  simp only [readout, dense, dot_sum]

/-- A change of observation can reuse an evolved state, while appending
steps must give the same field as replaying the history. -/
theorem resume (first next : List (Step X Y Z)) (r : CP X Y Z) :
    evolve next (evolve first r) = evolve (first ++ next) r := by
  simp [evolve, List.foldl_append]

/-- Count visits to surviving taps, including repeated coordinates. -/
def loads {n : Nat} (b : Boundary) (t : Taps) (js : List (Fin n)) :=
  (js.map (fun j => (stencil b t j).length)).sum

theorem axis_bound {n : Nat} (b : Boundary) (t : Taps) (js : List (Fin n)) :
    loads b t js ≤ js.length * t.length := by
  induction js with
  | nil => simp [loads]
  | cons j js ih =>
    simp only [loads, List.map_cons, List.sum_cons, List.length_cons, Nat.succ_mul] at *
    rw [Nat.add_comm]
    exact Nat.add_le_add ih (List.length_filterMap_le _ _)

theorem pass_bound {a b c : Nat} (mode : Boundary) (x y z : Taps) (r : Grid a b c) :
    perTerm (loads mode x (List.finRange a) + loads mode y (List.finRange b) +
        loads mode z (List.finRange c)) r ≤ r.length * (a*x.length + b*y.length + c*z.length) := by
  rw [count]
  apply Nat.mul_le_mul_left
  simpa only [List.length_finRange] using Nat.add_le_add
    (Nat.add_le_add (axis_bound mode x (List.finRange a)) (axis_bound mode y (List.finRange b)))
    (axis_bound mode z (List.finRange c))

end Volume
