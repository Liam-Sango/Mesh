import Structures.Flagship

namespace Structures

-- Count rational primitive operations. Each triangular visit multiplies
-- then subtracts. The diagonal uses one division per coordinate.
def pass : List Nat → Nat
  | [] => 0
  | n::ns => 2*n + pass ns

def solveCost (cols : List Nat) := pass cols + cols.length + pass cols

theorem visit_count (cols : List Nat) : pass cols = 2*cols.sum := by
  induction cols with
  | nil => rfl
  | cons i t h => simp only [pass,h,List.sum_cons]; omega

theorem solve_count (cols : List Nat) : solveCost cols = cols.length + 4*cols.sum := by
  unfold solveCost
  rw [visit_count]
  omega

def charged (d p q : Rat) : List Rat → Rat × Nat
  | [] => (p+q/d,2)
  | a::xs => let v := charged (d+a) p q xs
             (v.1, v.2+1)

theorem probe_count (xs : List Rat) (d p q : Rat) :
    charged d p q xs = (linearRead p q (accumulate d xs),xs.length+2) := by
  induction xs generalizing d with
  | nil => rfl
  | cons a l h => simp only [charged,h,accumulate,List.length_cons]

theorem reduction (cols : List Nat) (n : cols.length = 1986) (s : 3072 ≤ cols.sum)
    (xs : List Rat) (width : xs.length = 12) (d p q : Rat) :
    601 * (charged d p q xs).2 < solveCost cols := by
  rw [probe_count,solve_count]
  dsimp only
  omega

theorem sweep (lower : Nat) (s : 3072 ≤ lower) :
    601 * (4096 * (12+2)) < 4096 * (1986 + 4*lower) := by omega

theorem retained :
    4096*(1986+4*5311) = 95150080 ∧ 4096*(12+2) = 57344 ∧
    1659*57344 < 95150080 ∧ 95150080 < 1660*57344 := by decide

theorem amortize (init edit count : Nat) :
    (count+1)*(init+edit) = init + (count+1)*edit + count*init := by grind

theorem storage (n b k r : Nat) :
    b*b + n*(k*k + k*b + b*k) + n*k*(n*k-k) = (b+n*k)^2 ∧
    (r*r + r*n + n*r) = r*(r+2*n) := by
  have h : n*k*k ≤ n*k*(n*k) := by
    cases n with
    | zero => simp
    | succ n =>
      apply Nat.mul_le_mul_left
      rw [Nat.succ_mul]
      omega
  rw [Nat.mul_sub]
  constructor
  · apply (Nat.add_right_cancel (m := n*k*k))
    rw [Nat.add_assoc,Nat.sub_add_cancel h]
    grind
  · grind

theorem live (phases : List (List Nat)) (budget peak : Nat)
    (hi : (phases.map List.sum).max? = some peak)
    (bounded : ∀ p ∈ phases, p.sum ≤ budget) : peak ≤ budget := by
  obtain ⟨p,h,rfl⟩ := List.mem_map.mp (List.max?_eq_some_iff.mp hi).1
  exact bounded p h

theorem pick_width (bs : List Bool) (a : Rat) : (picks a bs).length = bs.length := by
  induction bs generalizing a with
  | nil => rfl
  | cons b bs ih => simp only [picks,List.length_cons,ih]

theorem certified_read {ι : Type} (s : List ι) (A : Op ι ι) (w b x : V ι)
    (lin : Lin A) (solved : A w = b) (a : Rat) (ha : 9 < a)
    (base : a*dot s b w = 1) (bs : List Bool) (len : bs.length = 12)
    (pos : PD s (edited s A b (delta (unsigned bs))))
    (direct : edited s A b (delta (unsigned bs)) x = b)
    (cols : List Nat) (n : cols.length = 1986) (nz : 3072 ≤ cols.sum) :
    let r := charged 1 0 (dot s b w) ((picks (1/512) bs).map fun t => dot s b w*t)
    r.1 = dot s b x ∧ 601*r.2 < solveCost cols := by
  constructor
  · rw [probe_count]
    exact (read_bridge s A w b x lin solved a ha base bs len pos direct).symm
  · apply reduction cols n nz
    rw [List.length_map,pick_width,len]

end Structures
