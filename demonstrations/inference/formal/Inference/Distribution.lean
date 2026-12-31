import Std

namespace Inference

abbrev Env := Nat → Nat
abbrev Field := Env → Rat
abbrev Model := Nat → Field
abbrev Domains := Nat → Nat

def put (x : Env) (i v : Nat) : Env := fun j => if i = j then v else x j

theorem put_swap (x : Env) {i j : Nat} (ne : i ≠ j) (a b : Nat) :
    put (put x i a) j b = put (put x j b) i a := by
  funext l
  unfold put
  grind

inductive Mode where
  | total | best

def mix : Mode → Rat → Rat → Rat
  | .total, a, b => a + b
  | .best, a, b => if a < b then b else a

def collect {α : Type} (m : Mode) (l : List α) (f : α → Rat) :=
  l.foldr (fun x v => mix m (f x) v) 0

variable {α β : Type}

theorem mix_swap (m : Mode) (a b c d : Rat) :
    mix m (mix m a b) (mix m c d) = mix m (mix m a c) (mix m b d) := by
  cases m <;> simp only [mix] <;> grind

theorem mix_scale (m : Mode) (a b c : Rat) (hc : 0 ≤ c) :
    mix m (a*c) (b*c) = mix m a b * c := by
  cases m with
  | total => exact (Rat.add_mul _ _ _).symm
  | best =>
    simp only [mix]
    by_cases h : a ≤ b
    · have := Rat.mul_le_mul_of_nonneg_right h hc
      grind
    · have := Rat.mul_le_mul_of_nonneg_right (show b ≤ a by grind) hc
      grind

theorem collect_positive (m : Mode) (xs : List α) (f : α → Rat)
    (h : ∀ x, 0 ≤ f x) : 0 ≤ collect m xs f := by
  induction xs with
  | nil => exact Rat.le_refl
  | cons x xs ih =>
    change 0 ≤ mix m (f x) (collect m xs f)
    specialize h x
    cases m <;> simp only [mix] at * <;> grind

theorem collect_zero (m : Mode) (xs : List α) : collect m xs (fun _ => 0) = 0 := by
  induction xs with
  | nil => rfl
  | cons x xs ih =>
    change mix m 0 (collect m xs (fun _ => 0)) = 0
    rw [ih]
    cases m <;> decide +kernel

theorem collect_scale (m : Mode) (xs : List α) (f : α → Rat) (c : Rat) (h : 0 ≤ c) :
    collect m xs (fun x => f x * c) = collect m xs f * c := by
  induction xs with
  | nil => exact (Rat.zero_mul _).symm
  | cons x xs ih =>
    change mix m _ (collect m xs _) = mix m _ (collect m xs _) * c
    rw [ih, mix_scale _ _ _ _ h]

theorem collect_mix (m : Mode) (xs : List α) (f g : α → Rat) :
    collect m xs (fun x => mix m (f x) (g x)) =
    mix m (collect m xs f) (collect m xs g) := by
  induction xs with
  | nil => change 0 = mix m 0 0; cases m <;> decide +kernel
  | cons x xs ih =>
    change mix m _ (collect m xs _) = mix m (mix m _ (collect m xs _)) (mix m _ (collect m xs _))
    rw [ih, mix_swap]

theorem transpose (m : Mode) (xs : List α) (ys : List β) (f : α → β → Rat) :
    collect m xs (fun i => collect m ys (f i)) =
    collect m ys (fun j => collect m xs (fun i => f i j)) := by
  induction xs with
  | nil => exact (collect_zero m ys).symm
  | cons x xs ih =>
    change mix m _ (collect m xs _) =
      collect m ys (fun j => mix m (f x j) (collect m xs (fun i => f i j)))
    rw [ih]
    exact (collect_mix _ _ _ _).symm

-- Enumerate only in the specification. A fixed outside environment
-- supplies the retained coordinates of a marginal.
def worlds (d : Domains) : List Nat → Env → List Env
  | [], x => [x]
  | i::is, x => (List.range (d i)).flatMap fun v => worlds d is (put x i v)

def aggregate (m : Mode) (d : Domains) : List Nat → Field → Field
  | [], f => f
  | i::is, f => fun x => collect m (List.range (d i))
      (fun v => aggregate m d is f (put x i v))

theorem aggregate_pos (m : Mode) (d : Domains) (is : List Nat) (f : Field)
    (h : ∀ x, 0 ≤ f x) (x : Env) : 0 ≤ aggregate m d is f x := by
  induction is generalizing x with
  | nil => exact h x
  | cons i is ih => exact collect_positive _ _ _ (fun v => ih _)

theorem concatenate (m : Mode) (xs ys : List α) (f : α → Rat) :
    collect m (xs ++ ys) f = mix m (collect m xs f) (collect m ys f) := by
  induction xs with
  | nil =>
    change collect m ys f = mix m 0 (collect m ys f)
    have pos : 0 ≤ collect .best ys f := by
      induction ys with
      | nil => exact Rat.le_refl
      | cons y ys ih =>
        change 0 ≤ mix .best (f y) (collect .best ys f)
        simp only [mix]
        grind
    cases m <;> simp only [mix] <;> grind
  | cons x xs ih =>
    change mix m _ (collect m (xs ++ ys) f) = mix m (mix m _ (collect m xs f)) _
    rw [ih]
    cases m <;> simp only [mix] <;> grind

theorem flatten (m : Mode) (l : List α) (g : α → List β) (f : β → Rat) :
    collect m (l.flatMap g) f = collect m l (fun a => collect m (g a) f) := by
  induction l with
  | nil => rfl
  | cons x xs ih => rw [List.flatMap_cons, concatenate, ih]; rfl

theorem enumerate (m : Mode) (d : Domains) (is : List Nat) (f : Field)
    (h : ∀ x, 0 ≤ f x) (x : Env) :
    aggregate m d is f x = collect m (worlds d is x) f := by
  induction is generalizing x with
  | nil =>
    change f x = mix m (f x) 0
    have := h x
    cases m <;> simp only [mix] <;> grind
  | cons i is ih => simp only [aggregate, worlds, flatten, ih]

def normal (z a : Rat) : Option Rat := if z = 0 then none else some (a / z)

theorem impossible (a : Rat) : normal 0 a = none := by simp [normal]

theorem normalized (z a : Rat) (h : z ≠ 0) :
    normal z a = some (a/z) ∧ a/z*z = a := by
  exact ⟨by simp [normal,h], Rat.div_mul_cancel h⟩

end Inference
