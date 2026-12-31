import Inference.Factorization

namespace Inference

def independent (is : List Nat) (g : Field) :=
  ∀ i ∈ is, ∀ x v, g (put x i v) = g x

theorem collect_congr {α : Type} (m : Mode) (xs : List α) (f g : α → Rat)
    (h : ∀ x, f x = g x) : collect m xs f = collect m xs g := by rw [funext h]

theorem outside (m : Mode) (d : Domains) (is : List Nat) (g f : Field)
    (h : independent is g) (hg : ∀ x, 0 ≤ g x) (x : Env) :
    aggregate m d is (fun z => f z * g z) x = aggregate m d is f x * g x := by
  induction is generalizing x with
  | nil => rfl
  | cons i is ih =>
    have hi := h i (by simp)
    have ht : independent is g := fun j hj => h j (by simp [hj])
    simp only [aggregate, ih ht, hi, collect_scale _ _ _ _ (hg x)]

theorem series (m : Mode) (d : Domains) (is js : List Nat) (f : Field) :
    aggregate m d (is ++ js) f = aggregate m d is (aggregate m d js f) := by
  induction is with
  | nil => rfl
  | cons i is ih => simp only [List.cons_append, aggregate, ih]

theorem commute_variables (m : Mode) (d : Domains) (i j : Nat) (f : Field) :
    aggregate m d [i,j] f = aggregate m d [j,i] f := by
  by_cases eq : i = j
  · rw [eq]
  funext x
  simp only [aggregate]
  rw [transpose]
  simp only [put_swap x eq]

theorem any_order (m : Mode) (d : Domains) {l r : List Nat} (h : l.Perm r) (f : Field) :
    aggregate m d l f = aggregate m d r f := by
  induction h with
  | nil => rfl
  | cons i _ ih => simp only [aggregate,ih]
  | swap i j l =>
    rw [show j::i::l = [j,i] ++ l from rfl, show i::j::l = [i,j] ++ l from rfl,
        series, series, commute_variables]
  | trans _ _ h k => exact h.trans k

theorem independent_after (m : Mode) (d : Domains) (l r : List Nat) (f : Field)
    (h : independent l f) : independent l (aggregate m d r f) := by
  intro i hi x v
  induction r generalizing x with
  | nil => exact h i hi x v
  | cons j r ih =>
    simp only [aggregate]
    apply collect_congr
    intro w
    by_cases e : i = j
    · subst j
      have update : put (put x i v) i w = put x i w := by funext k; unfold put; grind
      rw [update]
    · rw [put_swap _ e, ih]

theorem split_regions (m : Mode) (d : Domains) (l r : List Nat) (f g : Field)
    (hf : ∀ x, 0 ≤ f x) (hg : ∀ x, 0 ≤ g x)
    (sepL : independent l g) (sepR : independent r f) (x : Env) :
    aggregate m d (l ++ r) (fun z => f z * g z) x =
      aggregate m d l f x * aggregate m d r g x := by
  have cut : aggregate m d r (fun z => f z * g z) =
      fun z => f z * aggregate m d r g z := by
    funext z
    rw [show (fun z => f z * g z) = (fun z => g z * f z) by funext w; exact Rat.mul_comm _ _,
        outside m d r f g sepR hf, Rat.mul_comm]
  rw [series,cut]
  exact outside _ _ _ _ _ (independent_after m d l r _ sepL) (aggregate_pos _ _ _ _ hg) _

end Inference
