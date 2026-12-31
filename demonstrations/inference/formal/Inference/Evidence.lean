import Inference.Elimination

namespace Inference

def evidence (i : Nat) : Option Nat → Field
  | none => fun _ => 1
  | some v => fun x => if x i = v then 1 else 0

def replace (f : Model) (k : Nat) (g : Field) : Model :=
  fun j => if j = k then g else f j

theorem overwrite (f : Model) (k : Nat) (a b : Field) :
    replace (replace f k a) k b = replace f k b := by
  funext j
  simp only [replace]
  split <;> rfl

theorem retract (f : Model) (k i : Nat) (a : Field)
    (neutral : f k = evidence i none) :
    replace (replace f k a) k (evidence i none) = f := by
  rw [overwrite, ← neutral]
  funext j
  unfold replace
  split <;> grind

theorem independent_slot (f : Model) (k j : Nat) (hj : j ≠ k) (g : Field) :
    replace f k g j = f j := by simp [replace,hj]

theorem nonnegative_evidence (i : Nat) (ev : Option Nat) (x : Env) :
    0 ≤ evidence i ev x := by
  cases ev <;> simp only [evidence] <;> grind

theorem consistent_test (i v : Nat) (x : Env) :
    evidence i (some v) x = if x i = v then 1 else 0 := rfl

theorem incompatible (i a b : Nat) (ne : a ≠ b) (x : Env) :
    evidence i (some a) x * evidence i (some b) x = 0 := by
  simp only [evidence]
  grind

def posterior (Ω : List Env) (w : Field) (e q : Env → Bool) :=
  normal (collect .total Ω (mask e w)) (collect .total Ω (mask q (mask e w)))

theorem observed_event (Ω : List Env) (w : Field) (e q : Env → Bool) :
    posterior Ω w e q =
    normal (collect .total Ω (mask e w)) (collect .total Ω (mask (fun x => q x && e x) w)) := by
  rw [posterior,mask_and]

theorem impossible_observation (Ω : List Env) (w : Field) (e q : Env → Bool)
    (h : collect .total Ω (mask e w) = 0) : posterior Ω w e q = none := by
  rw [posterior,h,impossible]

theorem partition_event (Ω : List Env) (f : Field) (q : Env → Bool) :
    collect .total Ω (mask q f) + collect .total Ω (mask (fun x => !(q x)) f) =
    collect .total Ω f := by
  change mix .total (collect .total Ω (mask q f))
    (collect .total Ω (mask (fun x => !(q x)) f)) = _
  rw [← collect_mix]
  apply collect_congr
  intro x
  simp only [mix,mask]
  grind

end Inference
