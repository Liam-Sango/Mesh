import Std

/-! Finite rational rows. An out-of-bounds zero tap contributes no entry.
Repeated indices are intentional, in particular on short periodic axes. -/
namespace Volume

abbrev Row (I : Type) := List (I × Rat)

def dot {I : Type} (v : I → Rat) : Row I → Rat
  | [] => 0
  | (i, w) :: rest => w * v i + dot v rest

variable {I : Type}

theorem dot_zero (r : Row I) : dot (fun _ => 0) r = 0 := by
  induction r with
  | nil => rfl
  | cons p _ ih => cases p; simp [dot, ih, Rat.add_zero]

theorem dot_add (r : Row I) (u v : I → Rat) :
    dot (fun i => u i + v i) r = dot u r + dot v r := by
  induction r with
  | nil => simp [dot, Rat.add_zero]
  | cons p _ ih =>
    cases p
    simp only [dot, ih, Rat.mul_add, Rat.add_assoc]
    rw [Rat.add_left_comm (b := dot u _)]

theorem dot_scale (r : Row I) (u : I → Rat) (a : Rat) :
    dot (fun i => a * u i) r = a * dot u r := by
  induction r with
  | nil => simp [dot]
  | cons p _ ih =>
    cases p
    simp only [dot, ih, Rat.mul_add, ← Rat.mul_assoc]
    rw [Rat.mul_comm _ a]

theorem dot_right (r : Row I) (u : I → Rat) (a : Rat) :
    dot (fun i => u i * a) r = dot u r * a := by
  induction r with
  | nil => simp [dot]
  | cons p _ ih =>
    cases p
    simp only [dot, ih, Rat.add_mul, Rat.mul_assoc]

def pick (i : I) : Row I := [(i, 1)]

theorem dot_pick (v : I → Rat) (i : I) : dot v (pick i) = v i := by
  simp [dot, pick, Rat.add_zero]

def unitWeights (is : List I) : Row I := is.map (fun i => (i, 1))

theorem dot_sum (v : I → Rat) (is : List I) :
    dot v (unitWeights is) = (is.map v).sum := by
  induction is with
  | nil => rfl
  | cons i is ih => unfold unitWeights at *; simp [dot, ih]

inductive Boundary where
  | zero
  | periodic

/-- Mesh convolution uses output index minus signed offset. -/
def locate {n : Nat} (b : Boundary) (j : Fin n) (s : Int) : Option (Fin n) :=
  let k := (j.val : Int) - s
  match b with
  | .zero =>
    if h : 0 ≤ k ∧ k < (n : Int) then some ⟨k.toNat, by omega⟩ else none
  | .periodic =>
    have hn : 0 < (n : Int) := by have := j.isLt; omega
    have lo := Int.emod_nonneg k (by omega : (n : Int) ≠ 0)
    have hi := Int.emod_lt_of_pos k hn
    some ⟨(k % (n : Int)).toNat, by omega⟩

abbrev Taps := List (Int × Rat)

def stencil {n : Nat} (b : Boundary) (t : Taps) (j : Fin n) : Row (Fin n) :=
  t.filterMap fun sw => (locate b j sw.1).map fun i => (i, sw.2)

theorem stencil_value {n : Nat} (b : Boundary) (t : Taps) (j : Fin n) (v : Fin n → Rat) :
    dot v (stencil b t j) =
      (t.map fun sw => sw.2 * ((locate b j sw.1).map v).getD 0).sum := by
  induction t with
  | nil => rfl
  | cons p t ih =>
    unfold stencil at *
    cases h : locate b j p.1 <;> simp [h, dot, ih, Rat.zero_add]

end Volume
