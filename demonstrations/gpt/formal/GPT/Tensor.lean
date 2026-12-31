import Std

/-!
Finite Cartesian tensor semantics. All coefficients are rationals. A checkpoint
supplies the factors. Neither an arbitrary dense fitting problem nor a choice of
floating-point contraction order enters these identities.
-/
namespace GPT.Tensor

abbrev Vec (n : Nat) := Fin n → Rat
abbrev Mat (m n : Nat) := Fin m → Vec n
abbrev Factors (d n : Nat) := Fin d → Mat n n
abbrev Bundle (d n : Nat) := Fin d → Vec n

variable {m n d r : Nat}

abbrev tl {α : Type} (v : Fin (d+1) → α) (i : Fin d) := v i.succ

def sum {n : Nat} (f : Vec n) : Rat :=
  match n with
  | 0 => 0
  | _+1 => f 0 + sum (tl f)

def prod {d : Nat} (f : Vec d) : Rat :=
  match d with
  | 0 => 1
  | _+1 => f 0 * prod (tl f)

theorem sum_congr {x y : Vec n} (h : ∀ i, x i = y i) : sum x = sum y :=
  congrArg sum (funext h)

theorem sum_add (x y : Vec n) : sum (fun i => x i + y i) = sum x + sum y := by
  induction n with
  | zero => simp [sum,Rat.add_zero]
  | succ n ih =>
    simp only [sum]
    rw [ih (tl x) (tl y)]
    grind

theorem sum_zero (n : Nat) : sum (fun _ : Fin n => 0) = 0 := by
  induction n with
  | zero => rfl
  | succ n ih => rw [sum, Rat.zero_add]; exact ih

theorem sum_scale (c : Rat) (x : Vec n) : sum (fun i => c * x i) = c * sum x := by
  induction n with
  | zero => simp [sum]
  | succ n ih => simp only [sum, Rat.mul_add]; exact congrArg (_ + ·) (ih (tl x))

theorem sum_right (x : Vec n) (c : Rat) : sum (fun i => x i * c) = sum x * c := by
  rw [Rat.mul_comm (sum x), ← sum_scale]
  exact sum_congr (fun _ => Rat.mul_comm ..)

theorem sum_swap (x : Fin m → Vec n) :
    sum (fun i => sum (x i)) = sum (fun j => sum (fun i => x i j)) := by
  induction m with
  | zero => simp [sum, sum_zero]
  | succ m ih =>
    have e := ih (tl x)
    simp only [sum,tl] at e ⊢
    rw [e, ← sum_add]

def dot (q k : Vec n) := sum fun i => q i * k i
def mv (A : Mat m n) (k : Vec n) : Vec m := fun i => dot (A i) k
def tr (A : Mat m n) : Mat n m := fun j i => A i j
def inner (X Y : Mat m n) := sum fun i => dot (X i) (Y i)

theorem transpose (A : Mat m n) (q : Vec m) (k : Vec n) :
    dot q (mv A k) = dot (mv (tr A) q) k := by
  simp only [dot, mv, tr, ← sum_scale, ← sum_right]
  rw [sum_swap]
  apply sum_congr
  intro j
  apply sum_congr
  intro i
  grind

/-- Lexicographic tuples. The leftmost axis is the slowest index. -/
abbrev Ix (d n : Nat) : Type :=
  match d with
  | 0 => Unit
  | h+1 => Fin n × Ix h n

abbrev Grid (d n : Nat) := Ix d n → Rat

def cube {d n : Nat} (f : Grid d n) : Rat :=
  match d with
  | 0 => f ()
  | h+1 => sum fun i => cube (d := h) (n := n) fun u => f (i, u)

theorem cube_congr {x y : Grid d n} (h : ∀ u, x u = y u) : cube x = cube y :=
  congrArg cube (funext h)

theorem cube_scale (c : Rat) (x : Grid d n) :
    cube (fun u => c * x u) = c * cube x := by
  induction d with
  | zero => rfl
  | succ d ih =>
    simp only [cube, ← sum_scale]
    exact sum_congr (fun i => ih (fun u => x (i,u)))

theorem cube_sum (f : Fin m → Grid d n) :
    cube (fun u => sum (fun i => f i u)) = sum (fun i => cube (f i)) := by
  induction d with
  | zero => rfl
  | succ d ih =>
    rw [cube]
    conv => rhs; arg 1; ext; rw [cube]
    rw [sum_swap (m := m)]
    exact sum_congr (fun j => ih (fun i u => f i (j,u)))

theorem cube_swap {h k : Nat} (f : Ix d n → Grid h k) :
    cube (fun u => cube (f u)) = cube (fun v => cube (fun u => f u v)) := by
  induction d with
  | zero => rfl
  | succ d ih =>
    rw [cube]
    conv => rhs; arg 1; ext; rw [cube]
    rw [cube_sum]
    exact sum_congr (fun j => ih (fun u => f (j,u)))

/-- The coefficients in the independent dense matrix and in a product vector. -/
def kron {d n : Nat} (A : Factors d n) (u v : Ix d n) : Rat :=
  match d with
  | 0 => 1
  | _+1 => A 0 u.1 v.1 * kron (tl A) u.2 v.2

def cp {d n : Nat} (k : Bundle d n) (v : Ix d n) : Rat :=
  match d with
  | 0 => 1
  | _+1 => k 0 v.1 * cp (tl k) v.2

def dense (A : Factors d n) (X : Grid d n) : Grid d n :=
  fun u => cube (fun v => kron A u v * X v)

def pair (X Y : Grid d n) := cube fun u => X u * Y u

/-- Apply the tail modes to all slices, then contract the leading mode.
    The stage buffer T is shared across all leading outputs. -/
def modes {d n : Nat} (A : Factors d n) (X : Grid d n) : Grid d n :=
  match d with
  | 0 => X
  | h+1 =>
    let T : Fin n → Grid h n := fun j => modes (tl A) (fun v => X (j,v))
    fun u => sum fun j => A 0 u.1 j * T j u.2

theorem modes_eq (A : Factors d n) (X : Grid d n) : modes A X = dense A X := by
  induction d with
  | zero =>
    funext u
    cases u
    simp [modes,dense,cube,kron]
  | succ d ih =>
    funext u
    simp only [modes, dense, cube]
    apply sum_congr
    intro j
    rw [ih, dense, ← cube_scale]
    apply cube_congr
    intro v
    rw [kron, Rat.mul_assoc]

def tFactors (A : Factors d n) : Factors d n := fun i => tr (A i)

theorem kron_transpose (A : Factors d n) (u v : Ix d n) :
    kron (tFactors A) u v = kron A v u := by
  induction d with
  | zero => rfl
  | succ d ih => simp only [kron]; exact congrArg (_ * ·) (ih (tl A) u.2 v.2)

theorem modes_transpose (A : Factors d n) (Q X : Grid d n) :
    pair Q (modes A X) = pair (modes (tFactors A) Q) X := by
  rw [modes_eq, modes_eq]
  unfold pair dense
  conv => lhs; arg 1; ext; rw [← cube_scale]
  rw [cube_swap]
  apply cube_congr
  intro v
  rw [Rat.mul_comm (cube _), ← cube_scale]
  apply cube_congr
  intro u
  rw [kron_transpose]
  grind

def transform (A : Factors d n) (k : Bundle d n) : Bundle d n :=
  fun i => mv (A i) (k i)

theorem dense_cp (A : Factors d n) (k : Bundle d n) :
    dense A (cp k) = cp (transform A k) := by
  induction d with
  | zero => funext u; simp [dense,cube,cp,kron]
  | succ d ih =>
    funext u
    simp only [dense, cube, cp]
    change _ = sum (fun j => A 0 u.1 j * k 0 j) * cp (transform (tl A) (tl k)) u.2
    rw [← ih, ← sum_right]
    apply sum_congr
    intro j
    rw [dense, ← cube_scale]
    apply cube_congr
    intro v
    simp only [kron]
    grind

theorem cp_dot (q z : Bundle d n) :
    pair (cp q) (cp z) = prod (fun i => dot (q i) (z i)) := by
  induction d with
  | zero => simp [pair,cube,cp,prod]
  | succ d ih =>
    rw [pair, cube, prod]
    change _ = sum (fun j => q 0 j * z 0 j) * prod (fun i => dot (tl q i) (tl z i))
    rw [← ih, ← sum_right]
    apply sum_congr
    intro j
    rw [pair, ← cube_scale]
    apply cube_congr
    intro v
    simp only [cp]
    grind

def denseScore (A : Factors d n) (q k : Bundle d n) :=
  (1/256 : Rat) * pair (cp q) (dense A (cp k))

def score (A : Factors d n) (q k : Bundle d n) :=
  (1/256 : Rat) * prod (fun i => dot (q i) (transform A k i))

theorem score_eq (A : Factors d n) (q k : Bundle d n) :
    score A q k = denseScore A q k := by
  rw [denseScore, dense_cp, cp_dot]
  rfl

end GPT.Tensor
