import Inference.Reports

namespace Inference

-- One-hot selection works for both the sum and maximum reductions.
theorem collect_ext {α : Type} (m : Mode) (xs : List α) (f g : α → Rat)
    (h : ∀ x ∈ xs, f x = g x) : collect m xs f = collect m xs g := by
  induction xs with
  | nil => rfl
  | cons a xs ih =>
    change mix _ (f a) (collect _ xs _) = mix _ (g a) (collect _ xs _)
    rw [h a (by simp),ih (fun x hx => h x (by simp [hx]))]

theorem pick_one (m : Mode) (xs : List Env) (a : Env) (g : Field)
    (nd : xs.Nodup) (mem : a ∈ xs) (ha : 0 ≤ g a)
    (zero : ∀ y ∈ xs, y ≠ a → g y = 0) : collect m xs g = g a := by
  induction xs with
  | nil => simp at mem
  | cons y xs ih =>
    obtain ⟨out,tail⟩ := List.nodup_cons.mp nd
    change mix m (g y) (collect m xs g) = _
    by_cases h : y = a
    · subst y
      have z := collect_ext m xs g (fun _ => 0)
        (fun x hx => zero x (by simp [hx]) (by grind))
      rw [z,collect_zero]
      cases m <;> simp only [mix] <;> grind
    · rw [zero y (by simp) h,ih tail (by grind) (fun x hx => zero x (by simp [hx]))]
      cases m <;> simp only [mix] <;> grind

-- Pin all requested coordinates by multiplying unary observation factors.
def selectRow (q : List Nat) (a x : Env) : Rat :=
  if q.map x = q.map a then 1 else 0

theorem pin_step (q : List Nat) (a x : Env) (i : Nat) :
    selectRow (i::q) a x = evidence i (some (a i)) x * selectRow q a x := by
  simp only [selectRow,evidence,List.map_cons,List.cons.injEq]
  grind

theorem pin_query (m : Mode) (d : Domains) (q rest : List Nat) (x a : Env)
    (f : Field) (hp : ∀ y, 0 ≤ f y) (nd : (q ++ rest).Nodup)
    (mem : a ∈ worlds d q x) :
    aggregate m d (q ++ rest) (fun y => f y * selectRow q a y) x =
      aggregate m d rest f a := by
  obtain ⟨nq,_,sep⟩ := List.nodup_append.mp nd
  have pin : independent rest (selectRow q a) := by
    intro i hi y v
    have eq : q.map (put y i v) = q.map y := by
      apply List.map_congr_left
      intro j hj
      have ne : i ≠ j := fun e => sep j hj i hi e.symm
      simp [put,ne]
    simp only [selectRow,eq]
  have hpin : ∀ y, 0 ≤ selectRow q a y := by intro y; unfold selectRow; split <;> decide
  have inside : aggregate m d rest (fun y => f y * selectRow q a y) =
      fun y => aggregate m d rest f y * selectRow q a y :=
    funext (outside m d rest _ _ pin hpin)
  have good : ∀ y, 0 ≤ aggregate m d rest f y * selectRow q a y :=
    fun y => Rat.mul_nonneg (aggregate_pos _ _ _ _ hp y) (hpin y)
  rw [series,inside,enumerate _ _ _ _ good,
    pick_one _ _ a _ (no_duplicates _ _ _ nq) mem (good a)]
  · simp [selectRow]
  intro y hy ne
  have diff : q.map y ≠ q.map a := by
    intro eq
    apply ne
    funext i
    by_cases hi : i ∈ q
    · exact List.map_inj_left.mp eq i hi
    · rw [outside_coordinate _ _ _ _ hy _ hi, outside_coordinate _ _ _ _ mem _ hi]
  simp [selectRow,diff]

-- Retained order is independent of the order used inside the schedule.
-- An indicator pass incurs a separate solve for *every* tuple, including zeros.
theorem spanning_query (j : Job) (q rest : List Nat) (p : Plan) (base : Env)
    (cert : Valid j.s j.ids rest p) (order : j.axes.Perm (q ++ rest))
    (nd : (q ++ rest).Nodup) (m : Mode) :
    (worlds j.d q base).map (fresh j m p) =
      (worlds j.d q base).map (fun a => collect m (worlds j.d j.axes base)
        (fun y => product j.f j.ids y * selectRow q a y)) := by
  apply List.map_congr_left
  intro a ha
  have hp := product_pos _ j.nonnegative j.ids
  have pos : ∀ y, 0 ≤ product j.f j.ids y * selectRow q a y := by
    intro y
    apply Rat.mul_nonneg (hp y)
    unfold selectRow
    split <;> decide
  unfold fresh
  rw [pipeline _ _ j.localRows j.nonnegative cert, ← enumerate _ _ _ _ hp,
    ← enumerate _ _ _ _ pos, any_order _ _ order, pin_query _ _ _ _ _ _ _ hp nd ha]

-- Keep both private outputs in the join, or sum out either side first.
-- A clean side is read unchanged even if its incoming context has changed.
theorem boundary_join (j : Job) (old : Model) (dirty shared : List Nat)
    (left right : Plan) (hiddenAxes : List Nat)
    (cert : Valid j.s j.ids hiddenAxes (.hide shared (.join left right)))
    (cover : Covers old j.f dirty) (hit : clean dirty left) (x : Env) :
    aggregate .total j.d shared
      (fun y => run .total j.d old left y * run .total j.d j.f right y) x =
    collect .total (worlds j.d hiddenAxes x) (product j.f j.ids) := by
  rw [cache_hit _ _ cover _ hit]
  exact pipeline _ _ j.localRows j.nonnegative cert x

end Inference
