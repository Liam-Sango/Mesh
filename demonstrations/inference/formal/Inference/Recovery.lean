import Inference.Probes

namespace Inference

-- A suffix plan computes the best completion at the fixed outside prefix.
-- pin_query also permits rerunning a whole plan with that prefix masked.
def descend (j : Job) (plan : List Nat → Plan) (b : Rat) :
    List Nat → Env → Option Env
  | [], x => some x
  | i::rest, x =>
    let states := List.range (j.d i)
    let score := fun v => fresh j .best (plan rest) (put x i v)
    (states.find? (fun v => decide (score v = b))).bind
      (fun v => descend j plan b rest (put x i v))

theorem first_completion (j : Job) (plan : List Nat → Plan)
    (cert : ∀ l, Valid j.s j.ids l (plan l))
    (b : Rat) (hb : 0 < b) (axes : List Nat) (x : Env)
    (root : fresh j .best (plan axes) x = b) :
    ∃ a, descend j plan b axes x = some a ∧
      First (fun y => product j.f j.ids y = b) (worlds j.d axes x) a := by
  induction axes generalizing x with
  | nil =>
    unfold fresh at root
    rw [subtree _ _ j.localRows j.nonnegative _ (cert []).localTest,
      ownership _ (cert []).owners,any_order _ _ (cert []).variables] at root
    exact ⟨x,rfl,[],[],rfl,root,by simp⟩
  | cons i rest ih =>
    let states := List.range (j.d i)
    let rows := fun v => worlds j.d rest (put x i v)
    let f := product j.f j.ids
    let score := fun v => fresh j .best (plan rest) (put x i v)
    have eq : score = fun v => collect .best (rows v) f :=
      funext fun _ => pipeline _ _ j.localRows j.nonnegative (cert rest) _
    have top : collect .best states score = b := by
      rw [eq,← flatten]
      exact (pipeline _ _ j.localRows j.nonnegative (cert (i::rest)) x).symm.trans root
    cases h : states.find? (fun v => decide (score v = b)) with
    | none =>
      obtain ⟨v,hv,hit⟩ := attained states score (by rw [top]; exact hb)
      exact False.elim ((List.find?_eq_none.mp h v hv) (decide_eq_true (hit.trans top)))
    | some v =>
      obtain ⟨win,l,r,split,skip⟩ := List.find?_eq_some_iff_append.mp h
      have best : score v = b := of_decide_eq_true win
      obtain ⟨a,runOk,first⟩ := ih (put x i v) best
      refine ⟨a,?_,first_block rows states f b ?_ v ?_ a first⟩
      · change Option.bind (states.find? (fun v => decide (score v = b))) _ = _
        rw [h]
        exact runOk
      · intro w hw
        rw [← top,eq]
        exact upper _ _ w hw
      · rw [eq] at best skip
        exact ⟨l,r,split,best,fun w hw => by simpa using skip w hw⟩

def recover (j : Job) (plan : List Nat → Plan) (x : Env) :=
  let b := fresh j .best (plan j.axes) x
  if 0 < b then descend j plan b j.axes x else none

theorem recover_positive (j : Job) (plan : List Nat → Plan)
    (cert : ∀ l, Valid j.s j.ids l (plan l))
    (x : Env) (pos : 0 < fresh j .total (plan j.axes) x) :
    ∃ a, recover j plan x = some a ∧
      First (fun y => product j.f j.ids y = fresh j .best (plan j.axes) x)
        (worlds j.d j.axes x) a := by
  have best : 0 < fresh j .best (plan j.axes) x := by
    unfold fresh at *
    rw [pipeline _ _ j.localRows j.nonnegative (cert _)] at pos ⊢
    exact positive_best _ _ pos
  simp only [recover,ite_eq_left best]
  exact first_completion _ _ cert _ best _ _ rfl

theorem recover_zero (j : Job) (plan : List Nat → Plan)
    (x : Env) (zero : fresh j .best (plan j.axes) x = 0) : recover j plan x = none := by
  simp [recover,zero]

-- All summands are nonnegative, so a zero total excludes a positive maximum.
theorem best_at_zero (xs : List Env) (f : Field) (hp : ∀ x, 0 ≤ f x)
    (zero : collect .total xs f = 0) : collect .best xs f = 0 := by
  induction xs with
  | nil => rfl
  | cons x xs ih =>
    change f x + collect .total xs f = 0 at zero
    change mix .best (f x) (collect .best xs f) = 0
    have := collect_positive .total xs f hp
    have := hp x
    rw [ih (by grind),mix]
    grind

theorem no_explanation (j : Job) (plan : List Nat → Plan)
    (cert : Valid j.s j.ids j.axes (plan j.axes))
    (x : Env) (zero : fresh j .total (plan j.axes) x = 0) :
    recover j plan x = none := by
  apply recover_zero
  unfold fresh at zero ⊢
  rw [pipeline _ _ j.localRows j.nonnegative cert] at zero ⊢
  exact best_at_zero _ _ (product_pos _ j.nonnegative _) zero

end Inference
