import GPT.Decoding
namespace GPT.Numerics

structure Box where
  lo : Rat
  hi : Rat

def Inside (a : Box) (x : Rat) := a.lo ≤ x ∧ x ≤ a.hi

theorem add {a b : Box} {x y : Rat} (ha : Inside a x) (hb : Inside b y)
    (c : Box) (down : c.lo ≤ a.lo + b.lo) (up : a.hi + b.hi ≤ c.hi) :
    Inside c (x+y) := by
  unfold Inside at *
  grind

theorem between (x y lo hi : Rat) (hx : lo ≤ x ∧ x ≤ hi) (c : Box)
    (hl : Inside c (lo*y)) (hu : Inside c (hi*y)) : Inside c (x*y) := by
  unfold Inside at *
  by_cases h : 0 ≤ y
  · have := Rat.mul_le_mul_of_nonneg_right hx.1 h
    have := Rat.mul_le_mul_of_nonneg_right hx.2 h
    grind
  · have hn : 0 ≤ -y := by grind
    have := Rat.mul_le_mul_of_nonneg_right hx.1 hn
    have := Rat.mul_le_mul_of_nonneg_right hx.2 hn
    grind

theorem corners {a b : Box} {x y : Rat} (ha : Inside a x) (hb : Inside b y) (c : Box)
    (ll : Inside c (a.lo*b.lo)) (lh : Inside c (a.lo*b.hi))
    (hl : Inside c (a.hi*b.lo)) (hh : Inside c (a.hi*b.hi)) :
    Inside c (x*y) := by
  apply between x y _ _ ha
  · rw [Rat.mul_comm]
    apply between y a.lo _ _ hb <;> rw [Rat.mul_comm] <;> assumption
  · rw [Rat.mul_comm]
    apply between y a.hi _ _ hb <;> rw [Rat.mul_comm] <;> assumption

/-- Certificates allow outward rounding at every primitive. The four
corner obligations do not assume monotonicity at a sign change. -/
inductive Enclosed : Rat → Box → Prop where
  | point (x : Rat) : Enclosed x ⟨x,x⟩
  | plus {x y a b} (c : Box) : Enclosed x a → Enclosed y b →
      c.lo ≤ a.lo + b.lo → a.hi + b.hi ≤ c.hi → Enclosed (x+y) c
  | times {x y a b} (c : Box) : Enclosed x a → Enclosed y b →
      Inside c (a.lo*b.lo) → Inside c (a.lo*b.hi) →
      Inside c (a.hi*b.lo) → Inside c (a.hi*b.hi) → Enclosed (x*y) c

theorem sound {x : Rat} {b : Box} (p : Enclosed x b) : Inside b x := by
  induction p with
  | point => exact ⟨Rat.le_refl,Rat.le_refl⟩
  | plus c _ _ l u i j => exact add i j c l u
  | times c _ _ ll lh hl hh i j => exact corners i j c ll lh hl hh

def Monotone (f : Rat → Rat) := ∀ x y, x ≤ y → f x ≤ f y

theorem certify {x : Rat} {b : Box} (inside : Inside b x) (rnd : Rat → Rat)
    (mono : Monotone rnd) (same : rnd b.lo = rnd b.hi) : rnd x = rnd b.lo := by
  have l := mono _ _ inside.1
  have u := mono _ _ inside.2
  grind

theorem cell {x : Rat} {b : Box} (p : Enclosed x b) (rnd : Rat → Rat)
    (mono : Monotone rnd) (same : rnd b.lo = rnd b.hi) :
    rnd x = rnd b.lo ∧ b.lo - rnd b.lo ≤ x - rnd x ∧ x - rnd x ≤ b.hi - rnd b.lo := by
  have h := sound p
  have e := certify h rnd mono same
  unfold Inside at *
  grind

theorem scale {x : Rat} {b : Box} (p : Enclosed x b) (s : Rat) (h : 0 ≤ s) :
    Inside ⟨s*b.lo,s*b.hi⟩ (s*x) :=
  ⟨Rat.mul_le_mul_of_nonneg_left (sound p).1 h, Rat.mul_le_mul_of_nonneg_left (sound p).2 h⟩

theorem refine (a b x : Rat) :
    a*b*x = ((8*a)*(8*b)*(8*x)) / 512 := by
  have h := Rat.div_mul_cancel (a:=(8*a)*(8*b)*(8*x)) (by decide : (512 : Rat) ≠ 0)
  grind

theorem bounded_integer : 8*16*24*32^3 < 2^53 ∧ 5*16*16 < 2^31 ∧
    65536*(2*32^4)*2 < 2^53 ∧ (16*3*32)^5 < 2^53 := by decide

theorem smooth_limit (x r eps : Rat) (l : x-eps ≤ r) (u : r ≤ x+eps) :
    -eps ≤ r-x ∧ r-x ≤ eps := by grind

theorem decision (a b x y : Rat) (e : Rat) (left : a-e ≤ x)
    (right : y ≤ b+e) (gap : 2*e < a-b) : y < x := by grind

theorem seam (t low hi e z l h : Rat)
    (a : low+e ≤ l) (b : h ≤ hi-e) (c : t-e ≤ z ∧ z ≤ t+e)
    (d : l ≤ t ∧ t < h) : low ≤ z ∧ z < hi := by grind

/-- The host schedule is identical, including its rounding and libm
calls. No Lipschitz assumption about an optimizer or a near tie. -/
inductive Replay (S : Type) : S → S → Prop where
  | start (s : S) : Replay S s s
  | shared {a b : S} (f : S → S) : Replay S a b → Replay S (f a) (f b)
  | boundary {a b : S} (f : S → Rat → S) (rnd : Rat → Rat)
      (x : Rat) (i : Box) : Replay S a b → Inside i x → Monotone rnd →
      rnd i.lo = rnd i.hi → Replay S (f a (rnd i.lo)) (f b (rnd x))

theorem zero_drift {S : Type} {a b : S} (trace : Replay S a b) : a = b := by
  induction trace with
  | start => rfl
  | shared _ _ h => rw [h]
  | boundary _ _ _ _ _ inside mono eq ih => rw [ih,certify inside _ mono eq]

theorem observed {S : Type} {a b : S} (trace : Replay S a b) (x : S → Rat) :
    x a - x b = 0 := by rw [zero_drift trace,Rat.sub_self]

end GPT.Numerics
