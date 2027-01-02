import GPT.TensorHead
import GPT.Numerics

/- The tile returns both the answer and intermediate values. Derivatives
   consume the latter in exactly the orientation produced in the forward
   pass. All adjoints here are with respect to the supplied factors. -/
namespace GPT.Retained
open GPT.Tensor
variable {r a b c e d n : Nat}

def upTape (B : Fin r → Mat e b) (X : Mat a b) := fun i => mm X (tr (B i))
def downTape (A : Fin r → Mat c a) (X : Mat a b) := fun i => mm (A i) X

theorem up (A : Fin r → Mat c a) (B : Fin r → Mat e b) (X : Mat a b) :
    matSum (fun i => mm (A i) (upTape B X i)) = denseFFN A B X := by
  rw [← ffn_eq]
  simp only [ffn, expansion_order, upTape]

theorem down (A : Fin r → Mat c a) (B : Fin r → Mat e b) (X : Mat a b) :
    matSum (fun i => mm (downTape A X i) (tr (B i))) = denseFFN A B X :=
  ffn_eq A B X

theorem up_pull (A dA : Fin r → Mat c a) (B dB : Fin r → Mat e b)
    (X dX : Mat a b) (G : Mat c e) (z : Fin r → Mat a e) (saved : z = upTape B X) :
    HasD (fun t => inner G (denseFFN (moveTerms A dA t) (moveTerms B dB t) (lineM X dX t)))
      (inner G (denseFFN A B X))
      (sum (fun i => inner (mm G (tr (z i))) (dA i)) +
       inner (matSum (fun i => mm (mm (tr (A i)) G) (B i))) dX +
       sum (fun i => inner (mm (tr (mm (tr (A i)) G)) X) (dB i))) := by
  rw [saved]
  exact expansion_grad A dA B dB X dX G

theorem down_pull (A dA : Fin r → Mat c a) (B dB : Fin r → Mat e b)
    (X dX : Mat a b) (G : Mat c e) (z : Fin r → Mat c b) (saved : z = downTape A X) :
    HasD (fun t => inner G (denseFFN (moveTerms A dA t) (moveTerms B dB t) (lineM X dX t)))
      (inner G (denseFFN A B X))
      (sum (fun i => inner (mm (mm G (B i)) (tr X)) (dA i)) +
       inner (matSum (fun i => mm (tr (A i)) (mm G (B i)))) dX +
       sum (fun i => inner (mm (tr G) (z i)) (dB i))) := by
  rw [saved]
  exact ffn_grad A dA B dB X dX G

def dots (q z : Bundle d n) : Vec d := fun i => dot (q i) (z i)

def fromDots (x : Vec d) (q : Bundle d n) (g : Rat) : Bundle d n :=
  fun i j => (g * prefixes x 1 i * suffixes x i) * q i j

theorem cache_pull (q z : Bundle d n) (x : Vec d) (saved : x = dots q z) (g : Rat) :
    fromDots x q g = pull q z g ∧ fromDots x z g = pull z q g := by
  have flip : dots q z = dots z q := by
    funext i
    exact sum_congr (fun _ => Rat.mul_comm ..)
  have f (v : Bundle d n) :
      fromDots x v g = fun i j => g * omitOne x i * v i j := by
    funext i j
    simp only [fromDots, Rat.mul_assoc g (prefixes ..) (suffixes ..), two_scans, Rat.one_mul]
  rw [f q,f z,saved]
  exact ⟨rfl,by rw [flip]; rfl⟩

theorem cached_gradient (A dA : Factors d n) (q dq k dk : Bundle d n)
    (g : Rat) (z : Bundle d n) (x : Vec d) (key : z = transform A k) (saved : x = dots q z) :
    HasD (fun t => g * pair (cp (moveB q dq t))
      (dense (moveA A dA t) (cp (moveB k dk t))))
      (g * pair (cp q) (dense A (cp k)))
      (bundlePair (fromDots x z g) dq +
       bundlePair (fromDots x q g) (dZ A dA k dk)) := by
  obtain ⟨h,k'⟩ := cache_pull q z x saved g
  rw [h,k',key]
  exact score_pull A dA q dq k dk g

/-- Position t imports only the preceding transformed keys. Its own
    key occupies the final slot of the new causal row. -/
def appendKey {α : Type} (prior : Nat → α) (t : Nat) (current : α) (s : Nat) :=
  if s=t then current else prior s

theorem extend {α : Type} (prior full : Nat → α) (t : Nat)
    (valid : ∀ s, s < t → prior s = full s) :
    ∀ s, s < t+1 → appendKey prior t (full t) s = full s := by
  intro s hs
  unfold appendKey
  split
  · congr 1; omega
  · exact valid s (by omega)

theorem causal (A : Factors d n) (q : Bundle d n) (k z : Nat → Bundle d n)
    (t : Nat) (valid : ∀ s, s < t → z s = transform A (k s)) (scale : Rat) :
    ∀ s, s ≤ t →
    scale * prod (dots q (appendKey z t (transform A (k t)) s)) =
    scale * pair (cp q) (dense A (cp (k s))) := by
  intro s hs
  rw [extend z (fun u => transform A (k u)) t valid s (by omega)]
  exact scaled_score A q (k s) scale

open GPT.Numerics

/-- Two interval implementations can differ at every endpoint and
    still return identical observations. Both must enclose the same
    scalar and individually resolve their precision cell. -/
theorem join {x y : Rat} {a b : Box} (ia : Inside a x) (ib : Inside b y)
    (eq : x = y) (ρ : Rat → Rat) (mono : Monotone ρ)
    (ha : ρ a.lo = ρ a.hi) (hb : ρ b.lo = ρ b.hi) :
    ρ a.lo = ρ b.lo ∧ a.lo - ρ a.lo ≤ x - ρ b.lo ∧ x - ρ b.lo ≤ a.hi - ρ a.lo := by
  have ea := certify ia ρ mono ha
  have eb := certify ib ρ mono hb
  unfold Inside at *
  grind

theorem straddle (a : Box) (h : a.lo ≤ a.hi) (ρ : Rat → Rat) (lo : ρ a.lo ≠ ρ a.hi) :
    ¬ ∃ v, ∀ x, Inside a x → ρ x = v := by
  rintro ⟨_,all⟩
  exact lo ((all _ ⟨Rat.le_refl,h⟩).trans (all _ ⟨h,Rat.le_refl⟩).symm)

/-- The tile centre may be computed with a non-associative scalar
    schedule. Storing then loading it is equivalent to *replaying that
    very schedule*, without a hypothesis of floating-point associativity. -/
def staged {X Z Y G : Type} (prepare : X → Z) (forward : X → Z → Y)
    (back : X → Z → G) (x : X) :=
  let z := prepare x
  (forward x z, back x z)

theorem reuse {X Z Y G : Type} (prepare : X → Z) (forward : X → Z → Y)
    (back : X → Z → G) (x : X) :
    staged prepare forward back x = (forward x (prepare x), back x (prepare x)) := rfl

def readAt {α : Type} (revision current : Nat) (saved : α) :=
  if revision = current then some saved else none

theorem invalidate {α : Type} (v : α) (j : Nat) :
    readAt j j v = some v ∧ readAt j (j+1) v = none := by simp [readAt]

/-- For the observed pair of adjacent binary32 values (binade −27),
    the lower significand is even. Strict bounds avoid the tie itself. -/
theorem edge_gap :
    (14039315 : Rat) / 1125899906842624 - 14039314 / 1125899906842624 = 1 / 1125899906842624 ∧
    2^23 ≤ (14039314 : Nat) ∧ (14039315 : Nat) < 2^24 ∧
    (14039314 : Nat) % 2 = 0 := by decide +kernel

theorem edge_midpoints :
    let v := (14039315 : Rat) / 1125899906842624
    let u := (14039314 : Rat) / 1125899906842624
    let w := (14039316 : Rat) / 1125899906842624
    (u+v)/2 = 28078629 / 2251799813685248 ∧
    (v+w)/2 = 28078631 / 2251799813685248 ∧
    (14039315 : Nat) % 2 = 1 := by decide +kernel

theorem reject_neighbour {x : Rat} {b : Box} (h : Inside b x)
    (ρ : Rat → Rat) (mono : Monotone ρ) (lo : ρ b.lo = 14039315 / 1125899906842624)
    (hi : ρ b.hi = 14039315 / 1125899906842624) :
    ρ x ≠ 14039314 / 1125899906842624 := by
  rw [certify h ρ mono (lo.trans hi.symm), lo]
  decide +kernel

/-- Replay a scalar in r,i,j order. The input is the reversed list of
    visited terms, so the tail is the accumulated partial sum. -/
inductive ReplayCell : List Rat → Box → Prop where
  | start : ReplayCell [] ⟨0,0⟩
  | step {xs : List Rat} {acc prod out : Box} {a b x : Rat} :
      ReplayCell xs acc → Inside prod (a*b*x) →
      out.lo ≤ acc.lo + prod.lo → acc.hi + prod.hi ≤ out.hi →
      ReplayCell (a*b*x :: xs) out

theorem replay_sound {xs : List Rat} {acc : Box} (p : ReplayCell xs acc) :
    Inside acc xs.sum := by
  induction p with
  | start => exact ⟨Rat.le_refl,Rat.le_refl⟩
  | step prev term l h ih =>
    rw [List.sum_cons, Rat.add_comm]
    exact add ih term _ l h

theorem replay_store {xs : List Rat} {a b : Box} (p : ReplayCell xs b)
    (coarse : Inside a xs.sum) (ρ : Rat → Rat) (mono : Monotone ρ)
    (ok : ρ (if a.lo ≤ b.lo then b.lo else a.lo) = ρ (if a.hi ≤ b.hi then a.hi else b.hi)) :
    ρ xs.sum = ρ (if a.lo ≤ b.lo then b.lo else a.lo) := by
  have fine := replay_sound p
  have joint : Inside ⟨(if a.lo ≤ b.lo then b.lo else a.lo),(if a.hi ≤ b.hi then a.hi else b.hi)⟩ xs.sum := by
    unfold Inside at *
    split <;> split <;> grind
  exact certify joint ρ mono ok

end GPT.Retained
