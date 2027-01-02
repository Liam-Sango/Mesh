import Inference.Composition
import Inference.Coverage

namespace Inference

-- A flat table may be decoded from a portable row or a native vector.
-- The named axis order is retained even when a solver permutes its bags.
def restoreTable (d : Domains) (s : List Nat) (a : List Rat) (x : Env) :=
  a[offset d x s]?

theorem ordered_lookup (d : Domains) (s : List Nat) (x : Env) (v : Nat → Rat)
    (ok : inRange d x s) :
    restoreTable d s ((List.range (cells d s)).map v) x = some (v (offset d x s)) := by
  have b := index_bound d x s ok
  unfold restoreTable
  rw [List.getElem?_eq_getElem (by simp [b]),List.getElem_map,List.getElem_range]

theorem compact_conditional (j : Job) (query whole : Plan) (outside : List Nat)
    (hq : Valid j.s j.ids outside query) (hz : Valid j.s j.ids j.axes whole)
    (x base : Env) :
    normal (fresh j .total whole base) (fresh j .total query x) =
    normal (collect .total (worlds j.d j.axes base) (product j.f j.ids))
      (collect .total (worlds j.d outside x) (product j.f j.ids)) := by
  unfold fresh
  rw [pipeline _ _ j.localRows j.nonnegative hz,pipeline _ _ j.localRows j.nonnegative hq]

-- Stronger than equality of selected marginals. If two encoded jobs
-- disagree at even one normalized point, their laws are distinguishable.
theorem distinguishes (p q : Field) (a b : Rat) (x : Env)
    (h : normal a (p x) ≠ normal b (q x)) :
    (fun y => normal a (p y)) ≠ (fun y => normal b (q y)) :=
  fun equal => h (congrFun equal x)

theorem explanation (j : Job) (p : Plan) (cert : Valid j.s j.ids j.axes p)
    (x : Env) (h : 0 < fresh j .best p x) :
    ∃ a, First (fun y => product j.f j.ids y = fresh j .best p x)
      (worlds j.d j.axes x) a ∧
      ∀ y ∈ worlds j.d j.axes x, product j.f j.ids y ≤ product j.f j.ids a := by
  have hp := product_pos _ j.nonnegative j.ids
  have score := pipeline .best j.d j.localRows j.nonnegative cert x
  have eq : aggregate .best j.d j.axes (product j.f j.ids) x = fresh j .best p x :=
    (enumerate .best _ _ _ hp _).trans score.symm
  obtain ⟨a,first⟩ := traceback _ _ _ hp _ _ h eq
  refine ⟨a,first,?_⟩
  obtain ⟨_,_,_,win,_⟩ := first
  intro y hy
  rw [win]
  unfold fresh
  rw [score]
  exact upper _ _ y hy

-- Replay at a committed frame boundary. Rehydrate a fresh cache using
-- the immutable snapshot and resume after the acknowledged prefix.
def afterFrames (j : Job) : List Frame → Job
  | [] => j
  | r::rs => afterFrames (nextJob j r.action) rs

theorem resume_log (j : Job) (a b : List Frame) :
    direct j (a ++ b) = direct j a ++ direct (afterFrames j a) b := by
  induction a generalizing j with
  | nil => rfl
  | cons r a ih => simp only [List.cons_append,direct,afterFrames,ih]

theorem checkpoint (j : Job) (a b : List Frame) (ha : allowed j a)
    (hb : allowed (afterFrames j a) b) :
    trace j (fresh j) a ++ trace (afterFrames j a) (fresh (afterFrames j a)) b =
    direct j (a ++ b) := by
  rw [sequence_equal _ _ ha,sequence_equal _ _ hb,resume_log]

-- All exact labels, event colors and ranked rows are derived from the
-- same result stream. Rounding is deferred until after comparison.
theorem labels {α : Type} (j : Job) (qs : List (Request j)) (render : Rat → α) :
    (qs.map (answer j (fresh j))).map render = (qs.map (explicit j)).map render := by
  rw [ordered]

theorem positive_best (xs : List Env) (f : Field) (h : 0 < collect .total xs f) :
    0 < collect .best xs f := by
  induction xs with
  | nil => exact False.elim ((show ¬ (0:Rat) < 0 by decide) h)
  | cons x xs ih =>
    change 0 < f x + collect .total xs f at h
    change 0 < mix .best (f x) (collect .best xs f)
    simp only [mix]
    grind

theorem explain_possible (j : Job) (p : Plan) (cert : Valid j.s j.ids j.axes p)
    (x : Env) (h : 0 < fresh j .total p x) :
    ∃ a, First (fun y => product j.f j.ids y = fresh j .best p x)
      (worlds j.d j.axes x) a ∧
      ∀ y ∈ worlds j.d j.axes x, product j.f j.ids y ≤ product j.f j.ids a := by
  apply explanation j p cert x
  unfold fresh at *
  rw [pipeline _ _ j.localRows j.nonnegative cert] at h ⊢
  exact positive_best _ _ h

end Inference

namespace Inference

/-- The same cut is used for the denominator and the masked numerator.
    The predicate can read a cut coordinate. No positivity of the
    denominator is needed, since normal rejects impossible evidence. -/
theorem conditioned_readout (d : Domains) (cut residual : List Nat)
    (w : Field) (hw : ∀ x, 0 ≤ w x) (q : Env → Bool) (base : Env) :
    let solve := fun f => aggregate .total d cut (aggregate .total d residual f) base
    let rows := worlds d (cut ++ residual) base
    normal (solve w) (solve (mask q w)) =
      normal (collect .total rows w) (collect .total rows (mask q w)) := by
  have hq : ∀ x, 0 ≤ mask q w x := by
    intro x
    unfold mask
    split
    · exact hw x
    · exact Rat.le_refl
  dsimp only
  rw [condition .total d cut residual w hw, condition .total d cut residual _ hq]

end Inference
