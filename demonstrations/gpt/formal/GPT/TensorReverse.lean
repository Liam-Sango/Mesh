import GPT.TensorFFNGrad

/-! Reverse mode for a completely general input tensor.
    A retained stage stores the transformed slices just before an axis sweep.
    In reverse order, contract each cotangent with these saved slices to get
    the factor gradient, then sweep with the transposed factor. -/
namespace GPT.Tensor
variable {d n : Nat}

abbrev slice (X : Grid (d+1) n) (i : Fin n) : Grid d n := fun u => X (i,u)
abbrev pack (X : Fin n → Grid d n) : Grid (d+1) n := fun u => X u.1 u.2

def sweep (A : Mat n n) (X : Grid (d+1) n) : Grid (d+1) n :=
  fun u => sum fun j => A u.1 j * X (j,u.2)

def saved (A : Factors (d+1) n) (X : Grid (d+1) n) :=
  pack fun j => modes (tl A) (slice X j)

theorem mode_step (A : Factors (d+1) n) (X : Grid (d+1) n) :
    modes A X = sweep (A 0) (saved A X) := rfl

def factorPull (G T : Grid (d+1) n) : Mat n n :=
  fun i j => pair (slice G i) (slice T j)

theorem sweep_dual (G T : Grid (d+1) n) (A : Mat n n) :
    pair G (sweep A T) = inner (factorPull G T) A := by
  simp only [pair,sweep,cube,inner,dot,factorPull,slice,← sum_scale]
  apply sum_congr
  intro i
  rw [cube_sum]
  apply sum_congr
  intro j
  rw [Rat.mul_comm (cube _),← cube_scale]
  exact cube_congr (fun _ => by grind)

theorem sweep_transpose (G T : Grid (d+1) n) (A : Mat n n) :
    pair G (sweep A T) = pair (sweep (tr A) G) T := by
  have symm : ∀ X Y : Grid (d+1) n, pair X Y = pair Y X :=
    fun _ _ => cube_congr (fun _ => Rat.mul_comm ..)
  rw [sweep_dual, symm _ T,sweep_dual,← inner_tr _ A]
  have flip : tr (factorPull G T) = factorPull T G := by
    funext i j
    exact cube_congr (fun _ => Rat.mul_comm ..)
  rw [flip]

theorem cube_add (U V : Grid d n) :
    cube (fun u => U u + V u) = cube U + cube V := by
  induction d with
  | zero => rfl
  | succ d ih =>
    simp only [cube,← sum_add]
    exact sum_congr (fun i => ih (slice U i) (slice V i))

theorem pair_step (U V : Grid (d+1) n) :
    pair U V = sum (fun i => pair (slice U i) (slice V i)) := rfl

theorem pair_add (G U V : Grid d n) :
    pair G (fun u => U u + V u) = pair G U + pair G V := by
  simp only [pair,Rat.mul_add,cube_add]

def backX {d n : Nat} (A : Factors d n) (G : Grid d n) : Grid d n :=
  match d with
  | 0 => G
  | _+1 =>
    let H := sweep (tr (A 0)) G
    pack fun j => backX (tl A) (slice H j)

def backA {d n : Nat} (A : Factors d n) (X G : Grid d n) : Factors d n :=
  match d with
  | 0 => Fin.elim0
  | _+1 =>
    let H := sweep (tr (A 0)) G
    Fin.cases (factorPull G (saved A X))
      (fun i => matSum fun j => backA (tl A) (slice X j) (slice H j) i)

theorem reverse_input (A : Factors d n) (X G : Grid d n) :
    pair G (dense A X) = pair (backX A G) X := by
  rw [← modes_eq]
  induction d with
  | zero => rfl
  | succ d ih =>
    rw [mode_step,sweep_transpose,pair_step,pair_step (backX A G)]
    exact sum_congr (fun j => ih (tl A) (slice X j) (slice (sweep (tr (A 0)) G) j))

def direction {d n : Nat} (A dA : Factors d n) (X dX : Grid d n) : Grid d n :=
  match d with
  | 0 => dX
  | _+1 =>
    let D := pack fun j => direction (tl A) (tl dA) (slice X j) (slice dX j)
    fun u => sweep (dA 0) (saved A X) u + sweep (A 0) D u

theorem direction_eq (A dA : Factors d n) (X dX : Grid d n) (u : Ix d n) :
    HasD (fun t => modes (moveA A dA t) (lineV X dX t) u)
      (modes A X u) (direction A dA X dX u) := by
  induction d with
  | zero => exact HasD.line ..
  | succ d ih =>
    simp only [mode_step,direction,sweep,← sum_add]
    apply HasD.total
    intro j
    exact (HasD.line (A 0 u.1 j) (dA 0 u.1 j)).mul
      (ih (tl A) (tl dA) (slice X j) (slice dX j) u.2)

def factorPair (A dA : Factors d n) := sum fun i => inner (A i) (dA i)

theorem pull_split (A dA : Factors (d+1) n) (X G : Grid (d+1) n) :
    factorPair (backA A X G) dA = inner (factorPull G (saved A X)) (dA 0) +
    sum (fun j => factorPair
      (backA (tl A) (slice X j) (slice (sweep (tr (A 0)) G) j)) (tl dA)) := by
  rw [factorPair,sum]
  apply congrArg (_ + ·)
  unfold factorPair
  rw [sum_swap (m := n)]
  apply sum_congr
  intro i
  change inner (matSum (fun j =>
    backA (tl A) (slice X j) (slice (sweep (tr (A 0)) G) j) i)) (tl dA i) = _
  rw [inner_symm,inner_sum]
  exact sum_congr (fun _ => inner_symm ..)

theorem direction_dual (A dA : Factors d n) (X dX G : Grid d n) :
    pair G (direction A dA X dX) =
      factorPair (backA A X G) dA + pair (backX A G) dX := by
  induction d with
  | zero => rw [factorPair,sum,Rat.zero_add]; rfl
  | succ d ih =>
    rw [direction]
    rw [pair_add,sweep_dual,sweep_transpose,pull_split,Rat.add_assoc,
      pair_step,pair_step (backX A G),← sum_add]
    exact congrArg (_ + ·) (sum_congr fun j =>
      ih (tl A) (tl dA) (slice X j) (slice dX j) (slice (sweep (tr (A 0)) G) j))

theorem dense_grad (A dA : Factors d n) (X dX G : Grid d n) :
    HasD (fun t => pair G (dense (moveA A dA t) (lineV X dX t)))
      (pair G (dense A X)) (factorPair (backA A X G) dA + pair (backX A G) dX) := by
  rw [← direction_dual]
  simp only [← modes_eq,pair]
  exact HasD.cartesian (fun u => HasD.scale (G u) (direction_eq A dA X dX u))

end GPT.Tensor
