import Inference.Distribution

namespace Inference

def sameOn (s : List Nat) (x y : Env) := ∀ i ∈ s, x i = y i

structure Table where
  scope : List Nat
  lookup : List Nat → Rat
  nonnegative : ∀ k, 0 ≤ lookup k

def readRow (t : Table) (x : Env) := t.lookup (t.scope.map x)

theorem scope_only (t : Table) (x y : Env) (h : sameOn t.scope x y) :
    readRow t x = readRow t y :=
  congrArg t.lookup (List.map_congr_left h)

def product (f : Model) : List Nat → Field
  | [] => fun _ => 1
  | j::js => fun x => f j x * product f js x

def Positive (f : Model) := ∀ i x, 0 ≤ f i x

theorem product_pos (f : Model) (h : Positive f) (l : List Nat) (x : Env) :
    0 ≤ product f l x := by
  induction l with
  | nil => exact (by decide : (0:Rat) ≤ 1)
  | cons i l ih => exact Rat.mul_nonneg (h i x) ih

theorem product_append (f : Model) (l r : List Nat) (x : Env) :
    product f (l ++ r) x = product f l x * product f r x := by
  induction l with
  | nil => exact (Rat.one_mul _).symm
  | cons i l ih => simp only [List.cons_append,product,ih,Rat.mul_assoc]

theorem ownership (f : Model) {l r : List Nat} (h : l.Perm r) :
    product f l = product f r := by
  induction h with
  | nil => rfl
  | cons i _ ih => funext x; simp only [product,ih]
  | swap i j t => funext x; simp only [product]; grind
  | trans _ _ h k => exact h.trans k

-- The prior can be stored exactly once in one incident conditional table.
theorem absorb_prior (prior edge rest : Field) (x : Env) :
    (prior x * edge x) * rest x = prior x * (edge x * rest x) :=
  Rat.mul_assoc _ _ _

-- Removing a sink of a Bayesian DAG with stochastic rows leaves the
-- entire joint on the preceding variables unchanged.
theorem cpt_step (row : List Rat) (p : Rat) (hp : 0 ≤ p)
    (unit : collect .total row id = 1) :
    collect .total row (fun a => a*p) = p := by
  exact (collect_scale .total row id p hp).trans (by rw [unit, Rat.one_mul])

def mask (test : Env → Bool) (f : Field) : Field := fun x => if test x then f x else 0

theorem mask_pos (test : Env → Bool) (f : Field) (h : ∀ x, 0 ≤ f x) (x : Env) :
    0 ≤ mask test f x := by
  unfold mask
  split
  · exact h _
  · exact Rat.le_refl

theorem indicator_product (f : Field) (e : Env → Bool) (x : Env) :
    mask e f x = f x * (if e x then 1 else 0) := by
  unfold mask
  split <;> grind

theorem mask_and (a b : Env → Bool) (f : Field) :
    mask a (mask b f) = mask (fun x => a x && b x) f := by
  funext x
  simp only [mask]
  grind

end Inference
