import Inference.Evidence

namespace Inference

-- The second coordinate stores mass times an additive observation.
-- The observation can have either sign. Apply componentwise for vectors.
structure Pair where
  z : Rat
  h : Rat

def plus (a b : Pair) : Pair := ⟨a.z+b.z, a.h+b.h⟩
def times (a b : Pair) : Pair := ⟨a.z*b.z, a.z*b.h+b.z*a.h⟩

def atom (p score : Rat) : Pair := ⟨p,p*score⟩
def zeroPair : Pair := ⟨0,0⟩
def accum (rows : List Pair) := rows.foldr plus zeroPair

theorem combined_score (a b u v : Rat) :
    times (atom a u) (atom b v) = atom (a*b) (u+v) := by
  simp only [times,atom]
  congr 1
  grind

theorem pair_distributes (a b c : Pair) :
    times (plus a b) c = plus (times a c) (times b c) := by
  simp only [times,plus]
  congr 1 <;> grind

theorem accum_append (a b : List Pair) :
    accum (a ++ b) = plus (accum a) (accum b) := by
  induction a with
  | nil => simp only [List.nil_append, accum, List.foldr_nil, zeroPair, plus, Rat.zero_add]
  | cons x xs ih =>
    change plus x (accum (xs ++ b)) = plus (plus x (accum xs)) (accum b)
    rw [ih]
    simp only [plus,Rat.add_assoc]

theorem accum_map (a : Pair) (b : List Pair) :
    accum (b.map (times a)) = times a (accum b) := by
  induction b with
  | nil => simp only [accum, List.map_nil, List.foldr_nil, zeroPair, times,
      Rat.mul_zero, Rat.zero_mul, Rat.add_zero]
  | cons x xs ih =>
    change plus (times a x) (accum (xs.map (times a))) = times a (plus x (accum xs))
    rw [ih]
    simp only [plus,times]
    congr 1 <;> grind

theorem join_score (a b : List Pair) :
    accum (a.flatMap fun x => b.map (times x)) = times (accum a) (accum b) := by
  induction a with
  | nil => simp only [accum,List.flatMap_nil,List.foldr_nil,zeroPair,times,
      Rat.mul_zero,Rat.zero_mul,Rat.add_zero]
  | cons x xs ih =>
    rw [List.flatMap_cons,accum_append,accum_map,ih]
    exact (pair_distributes _ _ _).symm

-- A complete message calculation for any fixed separator. Choices are
-- disjoint and joins have disjoint private axes as certified in M03.
inductive Terms where
  | cell (w a : Rat)
  | choice (l r : Terms)
  | compatible (l r : Terms)

def expand : Terms → List Pair
  | .cell w a => [atom w a]
  | .choice l r => expand l ++ expand r
  | .compatible l r => (expand l).flatMap fun x => (expand r).map (times x)

def stream : Terms → Pair
  | .cell w a => atom w a
  | .choice l r => plus (stream l) (stream r)
  | .compatible l r => times (stream l) (stream r)

theorem weighted_run (p : Terms) : stream p = accum (expand p) := by
  induction p with
  | cell w a =>
    simp only [stream, expand, accum, List.foldr_cons, List.foldr_nil,
      zeroPair, plus, Rat.add_zero]
  | choice l r hl hr => rw [stream,expand,accum_append,hl,hr]
  | compatible l r hl hr => rw [stream,expand,join_score,hl,hr]

theorem expectation (p : Terms) :
    normal (stream p).z (stream p).h =
    normal (accum (expand p)).z (accum (expand p)).h := by rw [weighted_run]

theorem event_complement (Ω : List Env) (f : Field) (event : Env → Bool)
    (h : collect .total Ω f ≠ 0) :
    normal (collect .total Ω f) (collect .total Ω (mask (fun x => !(event x)) f)) =
    some (1 - collect .total Ω (mask event f) / collect .total Ω f) := by
  have s := partition_event Ω f event
  rw [normal,ite_eq_right h]
  have a := Rat.div_mul_cancel (a := collect .total Ω (mask event f)) h
  congr 1
  have equal : collect .total Ω (mask (fun x => !(event x)) f) =
      (1 - collect .total Ω (mask event f) / collect .total Ω f) * collect .total Ω f := by grind
  rw [equal, Rat.mul_div_cancel h]

-- A replacement changes both the failure numerator and evidence mass.
-- Fractions may be ranked by cross products of positive denominators.
theorem sensitivity (before after z z' : Rat) (h : z ≠ 0) (h' : z' ≠ 0) :
    (before/z - after/z') * (z*z') = before*z' - after*z := by
  have := Rat.div_mul_cancel (a := before) h
  have := Rat.div_mul_cancel (a := after) h'
  grind

theorem compare_risk (a b z z' : Rat) (h : 0 < z) (h' : 0 < z') :
    a/z ≤ b/z' ↔ a*z' ≤ b*z := by
  have ha := Rat.div_mul_cancel (a := a) (show z ≠ 0 by grind)
  have hb := Rat.div_mul_cancel (a := b) (show z' ≠ 0 by grind)
  have hp := Rat.mul_pos h h'
  constructor
  · intro e
    have := Rat.mul_le_mul_of_nonneg_right e (show 0 ≤ z*z' by grind)
    grind
  · intro e
    by_cases k : a/z ≤ b/z'
    · exact k
    · have lt := Rat.mul_lt_mul_of_pos_right (show b/z' < a/z by grind) hp
      have left : b/z' * (z*z') = b*z := by grind
      have right : a/z * (z*z') = a*z' := by grind
      rw [left,right] at lt
      grind

end Inference
