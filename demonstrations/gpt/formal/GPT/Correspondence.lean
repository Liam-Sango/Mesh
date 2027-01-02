import GPT.Inspection
import GPT.TensorFFN
import GPT.Session

/-! The executable order for loss, batch admission and inspection. -/
namespace GPT.NN

variable {ι : Type}

def centeredLoss (m : MathOps) (s : List ι) (a : Rat) (x : V ι) (t : ι) :=
  (a - x t) + m.log (partition m s a x)

theorem centered_loss (m : MathOps) (s : List ι) (a : Rat) (x : V ι) (t : ι) :
    centeredLoss m s a x t = loss m s a x t := by
  unfold centeredLoss loss
  grind

/-- Translating the shift together with all logits leaves every input
    to the exponential and the target gap unchanged. -/
theorem offset_loss (m : MathOps) (s : List ι) (a b : Rat) (x : V ι) (t : ι) :
    centeredLoss m s (a+b) (fun i => x i + b) t = centeredLoss m s a x t := by
  have shift : ∀ z : Rat, z+b-(a+b) = z-a := by intro z; grind
  have gap : a+b-(x t+b) = a-x t := by grind
  unfold centeredLoss partition numer
  simp only [shift,gap]

theorem uniform_loss (m : MathOps) (s : List ι) (a : Rat) (t : ι)
    (h : m.exp 0 = 1) :
    centeredLoss m s a (fun _ => a) t = m.log (s.length : Rat) := by
  unfold centeredLoss partition numer
  simp only [Rat.sub_self,h,total_const,Rat.mul_one,Rat.zero_add]

end GPT.NN

namespace GPT.Session
open GPT.NN GPT.Decoding

/-- The division guard is valid before computing the machine-size product. -/
theorem batch_room (limit pos len count : Nat) (hp : pos < limit) (hl : 0 < len) :
    count ≤ (limit - 1 - pos) / len ↔ pos + count * len < limit := by
  rw [Nat.le_div_iff_mul_le hl]
  omega

variable {ρ : Type} (p : Axis ρ) (m : MathOps) (shape : Rewrite.Spec) (rnd : Rat → Rat)
variable (node : State ρ → List Byte → Nat → Nat → Node p.rows)
variable (readout : State ρ → List Byte → V Rewrite.C) (data : List Byte) (s : State ρ)

theorem short_batch (len count : Nat) (h : data.length ≤ s.cursor+count*len) :
    stepWith p (m:=m) shape rnd node readout data s (.train len count) = (s,.refused) := by
  simp [stepWith,h]

theorem full_batch (len count : Nat) (hl : 0 < len) (hc : 0 < count)
    (ht : len ≤ 256) (h : s.cursor+count*len < data.length) :
    let next := (stepWith p (m:=m) shape rnd node readout data s (.train len count)).1
    next.cursor = s.cursor+count*len ∧ next.step = s.step+1 ∧ next.seed = s.seed := by
  simp [stepWith, Nat.ne_of_gt hl,Nat.ne_of_gt hc,Nat.not_lt.mpr ht,Nat.not_le.mpr h,optimize]

end GPT.Session

namespace GPT.Tensor
variable {r a b c e : Nat}

/-- Each term has its own multiplication rounding and one addition
    rounding. Evaluation proceeds from index zero, carrying the prefix. -/
def scanTerms (rnd : Rat → Rat) : {n : Nat} → (Fin n → Rat × Rat) → Rat → Rat
  | 0, _, z => z
  | _+1, t, z => scanTerms rnd (tl t) (rnd (z + rnd ((t 0).1 * (t 0).2)))

theorem term_order (rnd : Rat → Rat) (t : Fin r → Rat × Rat) (z : Rat) :
    scanTerms rnd t z = (List.ofFn t).foldl
      (fun x ab => rnd (x + rnd (ab.1 * ab.2))) z := by
  induction r generalizing z with
  | zero => simp [scanTerms]
  | succ r ih =>
    rw [scanTerms, List.ofFn_succ, List.foldl_cons]
    exact ih _ _

theorem term_exact (t : Fin r → Rat × Rat) (z : Rat) :
    scanTerms id t z = z + sum (fun k => (t k).1 * (t k).2) := by
  induction r generalizing z with
  | zero => simp [scanTerms,sum,Rat.add_zero]
  | succ r ih =>
    rw [scanTerms, ih, sum]
    simp only [id_eq,tl,Rat.add_assoc]

abbrev Address (a b c e : Nat) := (Fin c × Fin e) × (Fin a × Fin b)

def render (rnd : Rat → Rat) (A : Fin r → Mat c a) (B : Fin r → Mat e b)
    (p : Address a b c e) :=
  scanTerms rnd (fun k => (A k p.1.1 p.2.1, B k p.1.2 p.2.2)) 0

theorem inspect_exact (A : Fin r → Mat c a) (B : Fin r → Mat e b) (p : Address a b c e) :
    render id A B p = entry A B p.1.1 p.1.2 p.2.1 p.2.2 := by
  rw [render,term_exact,Rat.zero_add]; rfl

theorem inspect_transpose (rnd : Rat → Rat) (A : Fin r → Mat c a)
    (B : Fin r → Mat e b) (p : Address a b c e) :
    render rnd (fun k => tr (A k)) (fun k => tr (B k)) p.swap = render rnd A B p := rfl

/-- Inspecting a difference rounds after reading both images. Matching
    against a separately materialized list preserves every occurrence. -/
theorem inspect_deltas (rnd : Rat → Rat) (A C : Fin r → Mat c a) (B D : Fin r → Mat e b)
    (requests : List (Address a b c e)) :
    requests.map (fun p => rnd (render rnd A B p - render rnd C D p)) =
    List.zipWith (fun x y => rnd (x-y)) (requests.map (render rnd A B))
      (requests.map (render rnd C D)) := by
  induction requests with
  | nil => rfl
  | cons _ _ ih => simp only [List.map_cons,List.zipWith_cons_cons,ih]

end GPT.Tensor
