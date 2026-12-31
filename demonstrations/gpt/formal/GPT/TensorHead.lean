import GPT.TensorRank

/-! Implemented schedules for the shared transformed key and rectangular maps.
    Scales are external, including 1/n² on reduced four-axis fixtures. -/
namespace GPT.Tensor
variable {r d n a b c e : Nat}

theorem scaled_score (A : Factors d n) (q k : Bundle d n) (scale : Rat) :
    scale * prod (fun i => dot (q i) (transform A k i)) =
    scale * pair (cp q) (dense A (cp k)) := by
  rw [dense_cp,cp_dot]

def prefixes {d : Nat} (x : Vec d) (c : Rat) : Vec d :=
  match d with
  | 0 => Fin.elim0
  | _+1 => Fin.cases c (prefixes (tl x) (c*x 0))

def suffixes {d : Nat} (x : Vec d) : Vec d :=
  match d with
  | 0 => Fin.elim0
  | _+1 => Fin.cases (prod (tl x)) (suffixes (tl x))

theorem two_scans (x : Vec d) (c : Rat) (i : Fin d) :
    prefixes x c i * suffixes x i = c * omitOne x i := by
  induction d generalizing c with
  | zero => exact Fin.elim0 i
  | succ d ih =>
    cases i using Fin.cases with
    | zero => rfl
    | succ i =>
      change prefixes (tl x) (c*x 0) i * suffixes (tl x) i = c * (x 0 * omitOne (tl x) i)
      rw [ih,Rat.mul_assoc]

def weight (q z : Bundle d n) (g : Rat) : Vec d :=
  fun i => g * omitOne (fun j => dot (q j) (z j)) i

def pull (q z : Bundle d n) (g : Rat) : Bundle d n := fun i j => weight q z g i * q i j

def dZ (A dA : Factors d n) (k dk : Bundle d n) : Bundle d n :=
  fun i j => mv (dA i) (k i) j + mv (A i) (dk i) j

def bundlePair (x y : Bundle d n) := sum fun i => dot (x i) (y i)

theorem score_pull (A dA : Factors d n) (q dq k dk : Bundle d n) (g : Rat) :
    HasD (fun t => g * pair (cp (moveB q dq t))
      (dense (moveA A dA t) (cp (moveB k dk t))))
      (g * pair (cp q) (dense A (cp k)))
      (bundlePair (pull (transform A k) q g) dq +
       bundlePair (pull q (transform A k) g) (dZ A dA k dk)) := by
  let z := transform A k
  let dz := dZ A dA k dk
  let f := fun t => transform (moveA A dA t) (moveB k dk t)
  have h : ∀ i j, HasD (fun t => f t i j) (z i j) (dz i j) := by
    intro i j
    exact HasD.dotD (u := fun t => moveA A dA t i j) (v := fun t => moveB k dk t i)
      (x := A i j) (y := k i) (dx := dA i j) (dy := dk i)
      (fun _ => HasD.line ..) (fun _ => HasD.line ..)
  have p := HasD.product
    (f := fun t i => dot (moveB q dq t i) (f t i))
    (x := fun i => dot (q i) (z i)) (dx := fun i => dot (dq i) (z i) + dot (q i) (dz i))
    (fun i => HasD.dotD (u := fun t => moveB q dq t i) (v := fun t => f t i)
      (x := q i) (dx := dq i) (fun _ => HasD.line ..) (h i))
  have sym : ∀ x y : Vec n, dot x y = dot y x := fun _ _ => sum_congr (fun _ => Rat.mul_comm ..)
  have flip : weight z q g = weight q z g := by
    unfold weight
    simp only [sym (z _)]
  have e : bundlePair (pull z q g) dq + bundlePair (pull q z g) dz =
      g * dot (omitOne (fun i => dot (q i) (z i)))
        (fun i => dot (dq i) (z i) + dot (q i) (dz i)) := by
    unfold bundlePair pull
    rw [← sum_add,flip]
    conv => rhs; rw [dot,← sum_scale]
    apply sum_congr
    intro i
    rw [dot_scale,dot_scale,sym (z i) (dq i)]
    unfold weight
    grind
  simp only [dense_cp,cp_dot]
  rw [e]
  exact p.scale g

def users (q : Fin r → Bundle d n) (z : Bundle d n) (g : Vec r) : Bundle d n :=
  fun i j => sum (fun h => pull (q h) z (g h) i j)

def keyPull (A : Factors d n) (G : Bundle d n) : Bundle d n :=
  fun i => mv (tr (A i)) (G i)

def matrixPull (k G : Bundle d n) : Factors d n := fun i => outer (G i) (k i)

theorem transform_pull (A dA : Factors d n) (k dk G : Bundle d n) :
    bundlePair G (dZ A dA k dk) =
      factorPair (matrixPull k G) dA + bundlePair (keyPull A G) dk := by
  unfold bundlePair factorPair matrixPull keyPull
  rw [← sum_add]
  apply sum_congr
  intro i
  rw [outer_dual,← transpose]
  simp only [dot,dZ,Rat.mul_add,sum_add]

/-- Each h is one query using the same key. The scalar g includes the incoming
    derivative and the scale. Accumulate z-bar before pulling through A. -/
theorem users_grad (A dA : Factors d n) (q dq : Fin r → Bundle d n)
    (k dk : Bundle d n) (g : Vec r) :
    let G := users q (transform A k) g
    HasD (fun t => sum fun h => g h * pair (cp (moveB (q h) (dq h) t))
      (dense (moveA A dA t) (cp (moveB k dk t))))
      (sum fun h => g h * pair (cp (q h)) (dense A (cp k)))
      (sum (fun h => bundlePair (pull (transform A k) (q h) (g h)) (dq h)) +
        (factorPair (matrixPull k G) dA + bundlePair (keyPull A G) dk)) := by
  dsimp only
  rw [← transform_pull]
  have e : bundlePair (users q (transform A k) g) (dZ A dA k dk) =
      sum (fun h => bundlePair (pull (q h) (transform A k) (g h)) (dZ A dA k dk)) :=
    (accumulate (fun h => pull (q h) (transform A k) (g h)) _).symm
  rw [e,← sum_add]
  exact HasD.total (fun h => score_pull A dA (q h) (dq h) k dk (g h))

theorem shared_factors (W : Fin r → Factors d n) (dA : Factors d n) :
    sum (fun h => factorPair (W h) dA) =
      factorPair (fun i => matSum fun h => W h i) dA := by
  unfold factorPair
  rw [sum_swap]
  apply sum_congr
  intro i
  rw [inner_symm (matSum _),inner_sum]
  exact sum_congr (fun _ => inner_symm ..)

/-- Reassociate the expansion pass, matching X Bᵀ followed by A. -/
theorem expansion_order (A : Mat c a) (B : Mat e b) (X : Mat a b) :
    term A B X = mm A (mm X (tr B)) := mm_assoc ..

theorem expansion_grad (A dA : Fin r → Mat c a) (B dB : Fin r → Mat e b)
    (X dX : Mat a b) (G : Mat c e) :
    HasD (fun t => inner G (denseFFN (moveTerms A dA t) (moveTerms B dB t) (lineM X dX t)))
      (inner G (denseFFN A B X))
      (sum (fun i => inner (mm G (tr (mm X (tr (B i))))) (dA i)) +
       inner (matSum (fun i => mm (mm (tr (A i)) G) (B i))) dX +
       sum (fun i => inner (mm (tr (mm (tr (A i)) G)) X) (dB i))) := by
  have h := ffn_grad A dA B dB X dX G
  simp only [tr_mm,mm_assoc]
  unfold ffnA ffnB ffnX at h
  simp only [mm_assoc] at h
  exact h

end GPT.Tensor
