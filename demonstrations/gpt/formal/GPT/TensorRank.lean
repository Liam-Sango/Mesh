import GPT.TensorReverse

/-! Exact changes of representation, with all terms retained. The indices of a
    sum label allocated terms, independent of whether cancellation or dependence
    might lower the minimal rank. -/
namespace GPT.Tensor
variable {r s p a b c e d n : Nat}

theorem sum_pick (i : Fin n) (x : Vec n) :
    sum (fun j => if i = j then x j else 0) = x i := by
  induction n with
  | zero => exact Fin.elim0 i
  | succ n ih =>
    cases i using Fin.cases with
    | zero =>
      rw [sum]
      have h : (tl fun j => if (0 : Fin (n+1)) = j then x j else 0) = (fun _ => 0) := by
        funext j
        simp [tl,Ne.symm (Fin.succ_ne_zero j)]
      rw [h,sum_zero,Rat.add_zero,ite_eq_left rfl]
    | succ i =>
      rw [sum,ite_eq_right (Fin.succ_ne_zero i),Rat.zero_add]
      have h : (tl fun j => if i.succ = j then x j else 0) =
          (fun j => if i = j then tl x j else 0) := by
        funext j
        simp [tl]
      rw [h]
      exact ih i (tl x)

def basis (i : Fin n) : Vec n := fun j => if i = j then 1 else 0

theorem basis_read (v : Vec n) (i : Fin n) : dot v (basis i) = v i := by
  rw [← sum_pick i v]
  apply sum_congr
  intro j
  unfold basis
  split <;> simp

theorem cp_rows (X : Mat a b) :
    matSum (fun k => outer (basis k) (X k)) = X := by
  funext i j
  rw [← sum_pick i (fun k => X k j)]
  apply sum_congr
  intro k
  simp only [outer,basis]
  split <;> grind

/-- The actual row-wise CP input to a two-axis apply, then evaluation at every
    output coordinate. This schedule has r*a output terms, including zeros. -/
def rowApply (A : Fin r → Mat c a) (B : Fin r → Mat e b) (X : Mat a b) :=
  matSum fun t => matSum fun k => outer (mv (A t) (basis k)) (mv (B t) (X k))

theorem rows_eq (A : Fin r → Mat c a) (B : Fin r → Mat e b) (X : Mat a b) :
    rowApply A B X = denseFFN A B X := by
  rw [← ffn_eq]
  funext i j
  simp only [rowApply,ffn,matSum,outer,mv,basis_read,term_eq]
  simp only [dot,← sum_scale,Rat.mul_assoc]

/-- A TT or MPO with diagonal interior cores. The initial and final bond vectors
    are all ones. Multiplication by these vectors can be absorbed into the
    boundary cores. The transition sum still ranges over every outgoing bond. -/
def diagonalTail {d r : Nat} (x : Bundle d r) (i : Fin r) : Rat :=
  match d with
  | 0 => 1
  | _+1 => sum fun j => (if i = j then x 0 j else 0) * diagonalTail (tl x) j

theorem diagonal_path (x : Bundle d r) (i : Fin r) :
    diagonalTail x i = prod (fun h => x h i) := by
  induction d with
  | zero => rfl
  | succ d ih =>
    rw [diagonalTail,prod]
    change _ = x 0 i * prod (fun h => tl x h i)
    rw [← ih,← sum_pick i (fun j => x 0 j * diagonalTail (tl x) j)]
    apply sum_congr
    intro j
    split <;> simp

def axis {d n : Nat} (u : Ix d n) : Fin d → Fin n :=
  match d with
  | 0 => Fin.elim0
  | _+1 => Fin.cases u.1 (axis u.2)

theorem cp_prod (k : Bundle d n) (u : Ix d n) :
    cp k u = prod (fun i => k i (axis u i)) := by
  induction d with
  | zero => rfl
  | succ d ih =>
    rw [cp,prod,ih]
    rfl

theorem kron_prod (A : Factors d n) (u v : Ix d n) :
    kron A u v = prod (fun i => A i (axis u i) (axis v i)) := by
  induction d with
  | zero => rfl
  | succ d ih =>
    rw [kron,prod,ih]
    rfl

def tt (K : Fin s → Bundle d n) (u : Ix d n) :=
  sum (diagonalTail fun i j => K j i (axis u i))

def mpo (A : Fin r → Factors d n) (u v : Ix d n) :=
  sum (diagonalTail fun i j => A j i (axis u i) (axis v i))

theorem tt_entry (K : Fin s → Bundle d n) (u : Ix d n) :
    tt K u = sum (fun j => cp (K j) u) := by
  apply sum_congr
  intro j
  rw [diagonal_path,cp_prod]

theorem mpo_entry (A : Fin r → Factors d n) (u v : Ix d n) :
    mpo A u v = sum (fun i => kron (A i) u v) := by
  apply sum_congr
  intro i
  rw [diagonal_path,kron_prod]

theorem mpo_transpose (A : Fin r → Factors d n) (u v : Ix d n) :
    mpo (fun i => tFactors (A i)) u v = mpo A v u := by
  simp only [mpo_entry,kron_transpose]

def compose (A B : Factors d n) : Factors d n := fun i => mm (A i) (B i)

theorem kron_compose (A B : Factors d n) (u v : Ix d n) :
    kron (compose A B) u v = cube (fun h => kron A u h * kron B h v) := by
  induction d with
  | zero => simp [kron,cube]
  | succ d ih =>
    simp only [kron,cube]
    change sum (fun j => A 0 u.1 j * B 0 j v.1) *
      kron (compose (tl A) (tl B)) u.2 v.2 = _
    rw [← sum_right,ih]
    apply sum_congr
    intro j
    rw [← cube_scale]
    exact cube_congr (fun _ => by grind)

theorem mpo_compose (A : Fin r → Factors d n) (B : Fin s → Factors d n) (u v : Ix d n) :
    cube (fun h => mpo A u h * mpo B h v) =
      sum (fun i => sum (fun j => kron (compose (A i) (B j)) u v)) := by
  simp only [mpo_entry,← sum_scale,← sum_right,cube_sum,kron_compose]
  rw [sum_swap]

theorem rank_apply (A : Fin r → Factors d n) (K : Fin s → Bundle d n) (u : Ix d n) :
    cube (fun v => mpo A u v * tt K v) =
      sum (fun i => sum (fun j => cp (transform (A i) (K j)) u)) := by
  simp only [mpo_entry,tt_entry,← sum_scale,← sum_right,cube_sum,← dense_cp,dense]
  rw [sum_swap]

theorem rank_contract (Q : Fin p → Bundle d n) (K : Fin s → Bundle d n) :
    pair (tt Q) (tt K) =
      sum (fun h => sum (fun j => prod (fun i => dot (Q h i) (K j i)))) := by
  simp only [pair,tt_entry,← sum_scale,← sum_right,cube_sum,← cp_dot]
  rw [sum_swap]

/-- Direct contraction of a composed map. Equivalently sum all output terms
    and take their dense dot. No intermediate-rank admissibility is assumed. -/
theorem composed_read (A : Fin r → Factors d n) (B : Fin s → Factors d n)
    (q : Bundle d n) (K : Fin p → Bundle d n) :
    pair (cp q) (fun u => cube (fun v =>
      cube (fun h => mpo A u h * mpo B h v) * tt K v)) =
    sum (fun i => sum (fun j => sum (fun k =>
      prod (fun l => dot (q l) (transform (compose (A i) (B j)) (K k) l))))) := by
  simp only [pair,mpo_compose,tt_entry,← sum_scale,← sum_right,cube_sum,← cp_dot,
    ← dense_cp,dense]
  rw [sum_swap]
  exact sum_congr (fun _ => sum_swap _)

end GPT.Tensor
