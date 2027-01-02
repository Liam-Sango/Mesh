import Inference.Messages

namespace Inference

variable {α : Type}

def First (test : α → Prop) (xs : List α) (a : α) :=
  ∃ l r, xs = l ++ a :: r ∧ test a ∧ ∀ b ∈ l, ¬ test b

theorem earliest (test : α → Prop) (xs : List α) (h : ∃ a ∈ xs, test a) :
    ∃ a, First test xs a := by
  induction xs with
  | nil => simp at h
  | cons x xs ih =>
    by_cases yes : test x
    · exact ⟨x,[],xs,rfl,yes,by simp⟩
    obtain ⟨b,hb,tb⟩ := h
    have mem : b ∈ xs := by simp at hb; grind
    obtain ⟨a,l,r,e,ha,hl⟩ := ih ⟨b,mem,tb⟩
    exact ⟨a,x::l,r,by simp [e],ha,by simp; exact ⟨yes,hl⟩⟩

theorem upper (xs : List α) (f : α → Rat) (a : α) (ha : a ∈ xs) :
    f a ≤ collect .best xs f := by
  induction xs with
  | nil => simp at ha
  | cons x xs ih =>
    change f a ≤ mix .best (f x) (collect .best xs f)
    simp only [mix]
    simp at ha
    grind

theorem attained (xs : List α) (f : α → Rat) (h : 0 < collect .best xs f) :
    ∃ a ∈ xs, f a = collect .best xs f := by
  induction xs with
  | nil => exact False.elim ((show ¬ (0:Rat) < 0 by decide) h)
  | cons x xs ih =>
    change 0 < mix .best (f x) (collect .best xs f) at h
    change ∃ a ∈ x :: xs, f a = mix .best (f x) (collect .best xs f)
    simp only [mix] at *
    split
    · obtain ⟨a,ha,eq⟩ := ih (by grind)
      exact ⟨a,by simp [ha],eq⟩
    · exact ⟨x,by simp,rfl⟩

theorem first_block (rows : Nat → List Env) (vs : List Nat) (f : Field) (z : Rat)
    (bound : ∀ v ∈ vs, collect .best (rows v) f ≤ z) (v : Nat)
    (pick : First (fun i => collect .best (rows i) f = z) vs v)
    (a : Env) (next : First (fun x => f x = z) (rows v) a) :
    First (fun x => f x = z) (vs.flatMap rows) a := by
  obtain ⟨l,r,h,_,earlier⟩ := pick
  obtain ⟨u,w,hv,ha,hu⟩ := next
  refine ⟨l.flatMap rows ++ u, w ++ r.flatMap rows, ?_, ha, ?_⟩
  · simp [h,hv,List.append_assoc]
  · intro x hx eq
    rcases List.mem_append.mp hx with hx|hx
    · obtain ⟨i,hi,hm⟩ := List.mem_flatMap.mp hx
      have b := bound i (by simp [h,hi])
      have lo := upper _ f _ hm
      exact earlier i hi (by grind)
    · exact hu x hx eq

-- Visit states in label order and descend only into the first branch
-- attaining the positive root maximum. Earlier zero branches cannot tie.
theorem traceback (d : Domains) (axes : List Nat) (f : Field)
    (hf : ∀ x, 0 ≤ f x) (x : Env) (z : Rat) (hz : 0 < z)
    (score : aggregate .best d axes f x = z) :
    ∃ a, First (fun y => f y = z) (worlds d axes x) a := by
  induction axes generalizing x with
  | nil => exact ⟨x,[],[],rfl,score,by simp⟩
  | cons i axes ih =>
    let rows := fun v => worlds d axes (put x i v)
    let values := fun v => collect .best (rows v) f
    have total : collect .best (List.range (d i)) values = z := by
      simpa only [aggregate,enumerate .best d axes f hf] using score
    obtain ⟨v,pick⟩ := earliest (fun v => values v = z) (List.range (d i))
      (by rw [← total]; exact attained _ _ (by rw [total]; exact hz))
    have win : values v = z := by
      obtain ⟨_,_,_,h,_⟩ := pick
      exact h
    obtain ⟨a,step⟩ := ih (put x i v) ((enumerate _ _ _ _ hf _).trans win)
    exact ⟨a, first_block rows _ f z
      (fun j hj => total ▸ upper _ values j hj) v pick a step⟩

theorem zero_best (xs : List Env) (f : Field) (hf : ∀ x, 0 ≤ f x)
    (h : collect .best xs f = 0) (x : Env) (hx : x ∈ xs) : f x = 0 := by
  have := upper xs f x hx
  have := hf x
  grind

end Inference
