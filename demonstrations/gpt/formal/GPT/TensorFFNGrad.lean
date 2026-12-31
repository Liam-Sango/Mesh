import GPT.TensorGrad

/-! Rectangular reverse pass. The incoming G is arbitrary. All terms see the
    same G, while every contribution to the shared X is accumulated. -/
namespace GPT.Tensor
variable {r a b c e : Nat}

def plusM (X Y : Mat a b) : Mat a b := fun i j => X i j + Y i j

theorem inner_add (G X Y : Mat a b) :
    inner G (plusM X Y) = inner G X + inner G Y := by
  simp only [inner,dot,plusM,Rat.mul_add,sum_add]

theorem inner_symm (G X : Mat a b) : inner G X = inner X G :=
  sum_congr (fun _ => sum_congr (fun _ => Rat.mul_comm ..))

theorem HasD.mmD {U : Rat → Mat c a} {V : Rat → Mat a b}
    {A dA : Mat c a} {X dX : Mat a b}
    (h : ∀ i k, HasD (fun t => U t i k) (A i k) (dA i k))
    (p : ∀ k j, HasD (fun t => V t k j) (X k j) (dX k j)) (i : Fin c) (j : Fin b) :
    HasD (fun t => mm (U t) (V t) i j) (mm A X i j)
      (plusM (mm dA X) (mm A dX) i j) := by
  simp only [plusM,mm,← sum_add]
  exact HasD.total (fun k => (h i k).mul (p k j))

theorem HasD.innerD (G : Mat c e) {U : Rat → Mat c e} {X dX : Mat c e}
    (h : ∀ i j, HasD (fun t => U t i j) (X i j) (dX i j)) :
    HasD (fun t => inner G (U t)) (inner G X) (inner G dX) := by
  unfold inner dot
  exact HasD.total (fun i => HasD.total (fun j => HasD.scale (G i j) (h i j)))

def ffnA (B : Mat e b) (X : Mat a b) (G : Mat c e) := mm (mm G B) (tr X)
def ffnB (A : Mat c a) (X : Mat a b) (G : Mat c e) := mm (tr G) (mm A X)
def ffnX (A : Mat c a) (B : Mat e b) (G : Mat c e) := mm (tr A) (mm G B)

theorem term_grad (A dA : Mat c a) (B dB : Mat e b) (X dX : Mat a b) (G : Mat c e) :
    HasD (fun t => inner G (term (lineM A dA t) (lineM B dB t) (lineM X dX t)))
      (inner G (term A B X))
      (inner (ffnA B X G) dA + inner (ffnX A B G) dX + inner (ffnB A X G) dB) := by
  have h := HasD.mmD
    (U := lineM A dA) (V := lineM X dX) (A := A) (X := X) (dA := dA) (dX := dX)
    (fun i k => HasD.line ..) (fun k j => HasD.line ..)
  have p := HasD.innerD G (HasD.mmD
    (V := fun t => tr (lineM B dB t)) (X := tr B) (dX := tr dB)
    h (fun k j => HasD.line ..))
  conv at p => arg 3; rw [inner_add,mm_pullA,inner_add,mm_pullA,mm_pullX A,
    mm_pullX (mm A X),← inner_tr _ (tr dB),tr_mm]
  exact p

def moveTerms (A dA : Fin r → Mat c a) (t : Rat) : Fin r → Mat c a :=
  fun i => lineM (A i) (dA i) t

theorem ffn_grad (A dA : Fin r → Mat c a) (B dB : Fin r → Mat e b)
    (X dX : Mat a b) (G : Mat c e) :
    HasD (fun t => inner G (denseFFN (moveTerms A dA t) (moveTerms B dB t) (lineM X dX t)))
      (inner G (denseFFN A B X))
      (sum (fun i => inner (ffnA (B i) X G) (dA i)) +
       inner (matSum (fun i => ffnX (A i) (B i) G)) dX +
       sum (fun i => inner (ffnB (A i) X G) (dB i))) := by
  rw [inner_symm _ dX,inner_sum]
  simp only [← ffn_eq,ffn,inner_sum,← sum_add,inner_symm dX]
  apply HasD.total
  intro i
  exact term_grad (A i) (dA i) (B i) (dB i) X dX G

theorem uv_grad (U dU : Mat c r) (V dV : Mat a r) (G : Mat c a) :
    HasD (fun t => inner G (mm (lineM U dU t) (tr (lineM V dV t))))
      (inner G (mm U (tr V))) (inner (mm G V) dU + inner (mm (tr G) U) dV) := by
  have h := HasD.innerD G (HasD.mmD (U := lineM U dU) (V := fun t => tr (lineM V dV t))
    (A := U) (dA := dU) (X := tr V) (dX := tr dV)
    (fun i j => HasD.line ..) (fun j k => HasD.line ..))
  conv at h => arg 3; rw [inner_add,mm_pullA,mm_pullX U,← inner_tr _ (tr dV),tr_mm]
  exact h

end GPT.Tensor
