import Inference.Factorization

namespace Inference

def cells (d : Domains) : List Nat → Nat
  | [] => 1
  | i::is => d i * cells d is

theorem uniform_cells (k : Nat) (is : List Nat) :
    cells (fun _ => k) is = k ^ is.length := by
  induction is with
  | nil => simp [cells]
  | cons i is ih => simp [cells,ih,Nat.pow_succ,Nat.mul_comm]

theorem constant_blocks {α β : Type} (l : List α) (f : α → List β)
    (k : Nat) (h : ∀ a, (f a).length = k) :
    (l.flatMap f).length = l.length * k := by
  induction l with
  | nil => simp
  | cons a l ih => simp only [List.flatMap_cons,List.length_append,h,ih,List.length_cons]; grind

theorem logical_count (d : Domains) (is : List Nat) (x : Env) :
    (worlds d is x).length = cells d is := by
  induction is generalizing x with
  | nil => rfl
  | cons i is ih =>
    simp only [worlds,cells]
    rw [constant_blocks _ _ (cells d is) (fun _ => ih _),List.length_range]

-- Last coordinate varies fastest. Each prefix selects a disjoint block.
def offset (d : Domains) (x : Env) : List Nat → Nat
  | [] => 0
  | i::is => x i * cells d is + offset d x is

def inRange (d : Domains) (x : Env) (is : List Nat) := ∀ i ∈ is, x i < d i

theorem index_bound (d : Domains) (x : Env) (is : List Nat) (h : inRange d x is) :
    offset d x is < cells d is := by
  induction is with
  | nil => simp [offset,cells]
  | cons i is ih =>
    have hi := h i (by simp)
    have tail := ih (fun j hj => h j (by simp [hj]))
    have le := Nat.mul_le_mul_right (cells d is) hi
    simp only [cells,offset]
    rw [Nat.succ_mul] at le
    omega

theorem index_unique (d : Domains) (x y : Env) (is : List Nat)
    (hx : inRange d x is) (hy : inRange d y is)
    (eq : offset d x is = offset d y is) : sameOn is x y := by
  induction is with
  | nil => simp [sameOn]
  | cons i is ih =>
    have tx : inRange d x is := fun j hj => hx j (by simp [hj])
    have ty : inRange d y is := fun j hj => hy j (by simp [hj])
    have sx := index_bound d x is tx
    have sy := index_bound d y is ty
    simp only [offset] at eq
    have hi : x i = y i := by
      by_cases lt : x i < y i
      · have le := Nat.mul_le_mul_right (cells d is) lt
        rw [Nat.succ_mul] at le
        omega
      by_cases gt : y i < x i
      · have le := Nat.mul_le_mul_right (cells d is) gt
        rw [Nat.succ_mul] at le
        omega
      omega
    rw [hi] at eq
    have ht := ih tx ty (by omega)
    intro j hj
    simp at hj
    rcases hj with rfl|hj
    · exact hi
    · exact ht j hj

def cacheCells (bags separators : List Nat) (stats : Nat) :=
  (bags.sum + 2*separators.sum)*(stats+1)

theorem copies (n k : Nat) : (List.replicate n k).sum = n*k := by
  induction n with
  | zero => simp
  | succ n ih => rw [List.replicate_succ,List.sum_cons,ih]; grind

theorem tree_cost (edges stats : Nat) :
    cacheCells (List.replicate (edges+1) 4) (List.replicate edges 2) stats =
      (8*edges+4)*(stats+1) := by
  rw [cacheCells,copies,copies]
  grind

theorem pairwise (n : Nat) :
    (List.replicate (n-1) 4).sum = 4*(n-1) := by rw [copies,Nat.mul_comm]

theorem repeated_cost (build solve k : Nat) :
    (k+1)*(build+solve) = build + (k+1)*solve + k*build := by grind

theorem cut_cost (d : Domains) (cut : List Nat) (base : Env) (pass : Nat) :
    (worlds d cut base).length * pass = cells d cut * pass := by rw [logical_count]

end Inference
