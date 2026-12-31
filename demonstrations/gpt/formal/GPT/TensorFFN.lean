import GPT.Tensor

/-! A sum of rectangular two-mode maps. Rows and columns remain distinct
    coordinates in both schedules. This includes the reversed shapes. -/
namespace GPT.Tensor
variable {r a b c e : Nat}

def mm (A : Mat c a) (X : Mat a b) : Mat c b :=
  fun i j => sum fun k => A i k * X k j

def term (A : Mat c a) (B : Mat e b) (X : Mat a b) : Mat c e :=
  mm (mm A X) (tr B)

def matSum (Y : Fin r → Mat c e) : Mat c e :=
  fun i j => sum fun t => Y t i j

def ffn (A : Fin r → Mat c a) (B : Fin r → Mat e b) (X : Mat a b) : Mat c e :=
  matSum fun t => term (A t) (B t) X

def entry (A : Fin r → Mat c a) (B : Fin r → Mat e b)
    (i : Fin c) (j : Fin e) (k : Fin a) (l : Fin b) :=
  sum fun t => A t i k * B t j l

def denseFFN (A : Fin r → Mat c a) (B : Fin r → Mat e b) (X : Mat a b) : Mat c e :=
  fun i j => sum fun k => sum fun l => entry A B i j k l * X k l

theorem term_eq (A : Mat c a) (B : Mat e b) (X : Mat a b) (i : Fin c) (j : Fin e) :
    term A B X i j = sum fun k => sum fun l => (A i k * B j l) * X k l := by
  simp only [term,mm,tr,← sum_right]
  rw [sum_swap]
  apply sum_congr
  intro k
  apply sum_congr
  intro l
  grind

theorem ffn_eq (A : Fin r → Mat c a) (B : Fin r → Mat e b) (X : Mat a b) :
    ffn A B X = denseFFN A B X := by
  funext i j
  simp only [ffn,matSum,term_eq,denseFFN,entry,← sum_right]
  rw [sum_swap]
  exact sum_congr (fun _ => sum_swap _)

/-- The pointwise activation is applied once after the complete sum.
    Down factors have independent entries and may have a different rank. -/
theorem up_down {s : Nat} (A : Fin r → Mat c a) (B : Fin r → Mat e b)
    (C : Fin s → Mat a c) (D : Fin s → Mat b e) (σ : Rat → Rat) (X : Mat a b) :
    ffn C D (fun i j => σ (ffn A B X i j)) =
    denseFFN C D (fun i j => σ (denseFFN A B X i j)) := by
  rw [ffn_eq, ffn_eq A]

theorem ffn_layout {s : Nat} (A : Fin r → Mat 16 8) (B : Fin r → Mat 24 12)
    (C : Fin s → Mat 8 16) (D : Fin s → Mat 12 24) (σ : Rat → Rat) (X : Mat 8 12) :
    ffn C D (fun i j => σ (ffn A B X i j)) =
    denseFFN C D (fun i j => σ (denseFFN A B X i j)) := up_down A B C D σ X

theorem tr_mm (A : Mat c a) (X : Mat a b) : tr (mm A X) = mm (tr X) (tr A) := by
  funext i j
  exact sum_congr (fun _ => Rat.mul_comm ..)

theorem mm_assoc (A : Mat c a) (X : Mat a b) (B : Mat b e) :
    mm (mm A X) B = mm A (mm X B) := by
  funext i j
  simp only [mm,← sum_right,← sum_scale]
  rw [sum_swap]
  exact sum_congr (fun k => sum_congr (fun l => Rat.mul_assoc ..))

theorem inner_tr (G Y : Mat c e) : inner (tr G) (tr Y) = inner G Y :=
  sum_swap (fun j i => G i j * Y i j)

theorem mm_pullX (A : Mat c a) (X : Mat a b) (G : Mat c b) :
    inner G (mm A X) = inner (mm (tr A) G) X := by
  simp only [inner,dot,mm,tr,← sum_scale,← sum_right]
  conv => lhs; arg 1; ext; rw [sum_swap]
  rw [sum_swap]
  apply sum_congr
  intro k
  rw [sum_swap]
  exact sum_congr (fun j => sum_congr (fun i => by grind))

theorem mm_pullA (A : Mat c a) (X : Mat a b) (G : Mat c b) :
    inner G (mm A X) = inner (mm G (tr X)) A := by
  simp only [inner,dot,mm,tr,← sum_scale,← sum_right]
  apply sum_congr
  intro i
  rw [sum_swap]
  exact sum_congr (fun k => sum_congr (fun j => by grind))

theorem inner_sum (G : Mat c e) (Y : Fin r → Mat c e) :
    inner G (matSum Y) = sum (fun t => inner G (Y t)) := by
  simp only [inner,dot,matSum,← sum_scale]
  rw [sum_swap (m := r)]
  exact sum_congr (fun _ => sum_swap _)

/-- An exact narrow factor can be applied as two consecutive maps. -/
theorem low_rank (U : Mat c r) (V : Mat a r) (x : Vec a) :
    mv (mm U (tr V)) x = mv U (mv (tr V) x) := by
  funext i
  simp only [mv,dot,mm,← sum_scale,← sum_right]
  rw [sum_swap]
  exact sum_congr (fun j => sum_congr (fun k => Rat.mul_assoc ..))

end GPT.Tensor
