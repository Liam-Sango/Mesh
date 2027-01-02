import Std

namespace Structures

-- Finite coordinate maps. The index type can include translations,
-- rotations, constrained DOFs or the reduced correction coordinates.
abbrev V (ι : Type) := ι → Rat
abbrev Op (ι κ : Type) := V ι → V κ
variable {ι κ μ : Type}

def total (l : List ι) (f : V ι) := (l.map f).sum
def ax (u : V ι) (a : Rat) (v : V ι) : V ι := fun i => u i + a*v i
def dot (s : List ι) (u v : V ι) := total s (fun i => u i*v i)
def mat (s : List ι) (a : κ → V ι) : Op ι κ := fun u j => dot s (a j) u
def Lin (A : Op ι κ) := ∀ x a y, A (ax x a y) = ax (A x) a (A y)

theorem total_ax (s : List ι) (u v : V ι) (a : Rat) :
    total s (ax u a v) = total s u + a*total s v := by
  induction s with
  | nil => simp [total,Rat.add_zero]
  | cons i s ih =>
    simp only [total,List.map_cons,List.sum_cons] at *
    rw [ih]
    unfold ax
    grind

theorem total_ext {s : List ι} {u v : V ι} (h : ∀ i ∈ s, u i = v i) :
    total s u = total s v := by rw [total,total,List.map_congr_left h]

theorem scaled (s : List ι) (u : V ι) (a : Rat) :
    total s (fun i => a*u i) = a*total s u := by
  induction s with
  | nil => simp [total]
  | cons i s ih =>
    simp only [total,List.map_cons,List.sum_cons] at *
    rw [ih, Rat.mul_add]

theorem dot_ax (s : List ι) (b u v : V ι) (a : Rat) :
    dot s b (ax u a v) = dot s b u + a*dot s b v := by
  have eq : (fun i => b i * ax u a v i) =
      ax (fun i => b i*u i) a (fun i => b i*v i) := by funext i; unfold ax; grind
  unfold dot
  rw [eq,total_ax]

theorem dot_sym (s : List ι) (u v : V ι) : dot s u v = dot s v u := by
  apply total_ext
  intro i _
  exact Rat.mul_comm ..

theorem matrix_lin (s : List ι) (a : κ → V ι) : Lin (mat s a) := by
  intro u t v
  funext j
  exact dot_ax s (a j) u v t

theorem chain {A : Op ι κ} {B : Op κ μ} (ha : Lin A) (hb : Lin B) :
    Lin (fun x => B (A x)) := by
  intro x t y
  dsimp only
  rw [ha,hb]

theorem zero_image {A : Op ι κ} (h : Lin A) : A (fun _ => 0) = fun _ => 0 := by
  let z : V ι := fun _ => 0
  have zz : ax z 1 z = z := by funext i; simp [ax,z,Rat.add_zero]
  funext j
  have eq := congrFun (h z 1 z) j
  rw [zz] at eq
  simp [ax] at eq
  change A z j = 0
  grind

-- The input list covers the whole finite axis type for structural use.
def PD (s : List ι) (A : Op ι ι) :=
  ∀ x, x ≠ (fun _ => 0) → 0 < dot s x (A x)

theorem unique {A : Op ι ι} {s : List ι} (lin : Lin A) (pos : PD s A)
    {u v : V ι} (same : A u = A v) : u = v := by
  have eq : ax u (-1) v = (fun _ => 0) := by
    apply Classical.byContradiction
    intro bad
    have h := pos _ bad
    rw [lin, same] at h
    have z : ax (A v) (-1) (A v) = (fun _ => 0) := by funext i; unfold ax; grind
    rw [z] at h
    have zs : ∀ l : List ι, dot l (ax u (-1) v) (fun _ => 0) = 0 := by
      intro l
      induction l with
      | nil => rfl
      | cons i t ih => simp only [dot,total,List.map_cons,List.sum_cons] at *; rw [ih]; grind
    rw [zs] at h
    exact absurd h (by decide)
  funext i
  have h := congrFun eq i
  unfold ax at h
  grind

theorem compose_factor {A : Op ι ι} {P : Op ι κ} {L D U : Op κ κ}
    (factor : ∀ x, P (A x) = L (D (U (P x)))) (back : ∀ x y, P x = P y → x = y)
    (x f : V ι) (v w : V κ) (forward : L v = P f) (diag : D w = v)
    (reverse : U (P x) = w) : A x = f := by
  apply back
  rw [factor,reverse,diag,forward]

end Structures
