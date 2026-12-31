import GPT.TensorCosts
namespace GPT.Accounting
open GPT.Tensor

def attention (d q : Nat) := 2*d*q + 2*d*d
def affine (d : Nat) := d+d
def common (v t d : Nat) := v*d + t*d + affine d
def block (d q ff : Nat) := attention d q + 2*affine d + ff
def ordinary (d h : Nat) := block d d (2*d*h)
def base (v t d h layers : Nat) := common v t d + repeatCost (ordinary d h) layers
def shared := common 256 256 96 + repeatCost (ordinary 96 384) 3
def expanded (n : Nat) := shared + block 96 (3*24+4*n) (2*96*384) + localSlots 4 n
def full (n : Nat) := shared + block 96 (3*24+4*n) (2*96*384) + directSlots 4 n
def structured (r : Nat) := shared + block 96 96 (2*ffnSlots 8 12 16 24 r)

theorem parameter_count (v t d h l : Nat) :
    base v t d h l = (v+t)*d + 2*d + l*(4*d*d + 4*d + 2*d*h) := by
  simp only [base,common,ordinary,block,attention,affine,repeated]
  grind

theorem models (n r : Nat) :
    expanded n = 488640 + 768*n + 4*n*n ∧
    full n + 4*n*n = expanded n + (n^4)^2 ∧
    structured r = 419520 + 832*r := by
  simp only [expanded,full,structured,shared,common,ordinary,block,attention,affine,
    repeated,(shapes 4 n).1,(shapes 4 n).2.1,(ffn_sizes r).1]
  refine ⟨by grind,by grind,by grind⟩

theorem sizes :
    base 256 256 96 384 4 = 493248 ∧ structured 2 = 421184 ∧
    expanded 16 = 501952 ∧ full 16 = 4295468224 ∧
    8557*expanded 16 < full 16 ∧ full 16 < 8558*expanded 16 ∧
    4*directSlots 4 16 = 16*1024^3 ∧ 4*localSlots 4 16 = 4096 ∧
    9*4+24*expanded 16 = 12046884 := by
  simp only [base,common,affine,repeated,ordinary,block,attention,(models 16 2).1,
    (models 16 2).2.2,full,shared,(shapes 4 16).1,(shapes 4 16).2.1]
  decide

def edges : Nat → Nat
  | 0 => 0
  | t+1 => edges t + (t+1)

theorem triangle (t : Nat) : 2 * edges t = t*(t+1) := by
  induction t with
  | zero => rfl
  | succ t ih => rw [edges]; grind

def work (pairs tokens key dotCost : Nat) :=
  repeatCost key tokens + repeatCost dotCost pairs
theorem paired (t k d : Nat) :
    2*work (edges t) t k d = 2*t*k + t*(t+1)*d := by
  rw [work,repeated,repeated,← triangle]; grind

theorem score_boundary :
    edges 256 = 32896 ∧
    work (edges 256) 256 (localSlots 4 16) (meshDot 4 16).1 = 2499072 ∧
    work (edges 256) 256 (directSlots 4 16) (width 4 16) = 1101667500032 ∧
    256*width 4 16 = 16777216 ∧ 256*cpSlots 4 16 = 16384 := by
  have h : edges 256 = 32896 := by have := triangle 256; omega
  rw [h]
  simp only [work,repeated,(shapes 4 16).2.1,flagship_dot.2.1,(shapes 4 16).1,
    (shapes 4 16).2.2,cartesian_count]
  decide

/-- Counts of host multiply-accumulate visits. Scalar normalization,
nonlinearities, clipping and optimizer use their own tariffs. -/
def standard (v d f heads width l t : Nat) :=
  repeatCost (gemm v d 1) t +
    repeatCost (repeatCost (4*gemm d d 1 + gemm f d 1 + gemm d f 1) t +
                  repeatCost (2*heads*width) (edges t)) l

theorem standard_mac (v d f h w l t : Nat) :
    standard v d f h w l t =
    t*v*d + l*(t*(4*d*d+2*d*f)+edges t*2*h*w) := by
  simp only [standard,repeated,gemm_count]
  grind

def layers (d t heads f q : Nat) := 5*d + 2*q + 64 + heads*t + 2*f
def tape (cnt l d t heads f v q : Nat) :=
  repeatCost (repeatCost (layers d t heads f q) l + (l+2)*d + 2*v) cnt

theorem tape_words (b : Nat) :
    tape b 4 96 256 4 384 256 136 = 11520*b ∧
    8*tape 256 4 96 256 4 384 256 136 = 23592960 := by
  simp only [tape,layers,repeated]
  constructor
  · grind
  · decide

def bytes (parameters grads tokens caches other : Nat) :=
  24*parameters + 8*grads + 8*tape tokens 4 96 256 4 384 256 136 + caches + other

theorem working (p t c x : Nat) :
    bytes p p t c x = 32*p + 92160*t + c + x := by
  rw [bytes,(tape_words t).1]; grind

theorem peak (schedule : List (List Nat)) (n k : Nat)
    (observed : (schedule.map List.sum).max? = some n)
    (limit : ∀ a ∈ schedule, a.sum ≤ k) : n ≤ k := by
  obtain ⟨a,h,rfl⟩ := List.mem_map.mp (List.max?_eq_some_iff.mp observed).1
  exact limit a h

theorem qualify (x y a b : Nat) (valid : 0 < x ∧ 0 < y)
    (lower : a*y ≤ x) (upper : x ≤ b*y) : a ≤ b := by
  exact Nat.le_of_mul_le_mul_right (Nat.le_trans lower upper) valid.2

end GPT.Accounting
