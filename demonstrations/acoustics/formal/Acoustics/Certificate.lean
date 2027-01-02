import Acoustics.Spectrum
import Acoustics.Construction

namespace Acoustics
open Lean.Grind

-- The exact check uses ascending vectors, including trailing zeros.
-- It never needs approximate coordinates for the forward complex root.
def plusPoly : List Rat → List Rat → List Rat
  | [], b => b
  | a, [] => a
  | a::as, b::bs => (a+b)::plusPoly as bs

def timesPoly (p : List Rat) : List Rat → List Rat
  | [] => []
  | b::bs => plusPoly (p.map (fun a => a*b)) (0::timesPoly p bs)

def arrayOf (n : Nat) (c : Scalar) := (List.range n).map c

def certificate (n : Nat) (c : Scalar) (q m : List Rat) : Prop :=
  timesPoly (arrayOf n c) q = plusPoly [1] (plusPoly m (List.replicate n 0 ++ m))

def checked (n : Nat) (c : Scalar) :=
  silent n c = true ∨ ∃ q m, certificate n c q m

variable {R : Type} [Lean.Grind.Field R]

-- Canonical embedding into a characteristic-zero field, in particular C.
structure CoeffMap (R : Type) [Lean.Grind.Field R] where
  toR : Rat → R
  zero : toR 0 = 0
  one : toR 1 = 1
  add : ∀ a b, toR (a + b) = toR a + toR b
  mul : ∀ a b, toR (a * b) = toR a * toR b

def value (a : CoeffMap R) (z : R) : List Rat → R
  | [] => 0
  | c::cs => a.toR c + z * value a z cs

theorem value_add (a : CoeffMap R) (z : R) (p q : List Rat) :
    value a z (plusPoly p q) = value a z p + value a z q := by
  induction p generalizing q with
  | nil => simp only [value, plusPoly]; grind
  | cons c p ih =>
    cases q with
    | nil => simp only [plusPoly, value]; grind
    | cons d q => simp only [plusPoly, value, ih, a.add]; grind

theorem value_scale (a : CoeffMap R) (z : R) (p : List Rat) (b : Rat) :
    value a z (p.map fun x => x*b) = value a z p * a.toR b := by
  induction p with
  | nil => simp only [List.map_nil, value]; grind
  | cons c p ih => simp only [List.map_cons, value, ih, a.mul]; grind

theorem value_product (a : CoeffMap R) (z : R) (p q : List Rat) :
    value a z (timesPoly p q) = value a z p * value a z q := by
  induction q with
  | nil => simp only [timesPoly, value]; grind
  | cons b q ih =>
    rw [timesPoly, value_add, value_scale, value, value, a.zero, ih]
    grind

theorem value_shift (a : CoeffMap R) (z : R) (p : List Rat) (n : Nat) :
    value a z (List.replicate n 0 ++ p) = z^n * value a z p := by
  induction n with
  | zero => simp [Semiring.pow_zero, Semiring.one_mul]
  | succ n ih =>
    rw [List.replicate_succ, List.cons_append, value, a.zero, ih, Semiring.pow_succ]
    grind

theorem certified_inverse (a : CoeffMap R) (z : R) (n : Nat) (root : z^n = -1)
    (c : Scalar) (q m : List Rat) (h : certificate n c q m) :
    value a z (arrayOf n c) * value a z q = 1 := by
  unfold certificate at h
  rw [← value_product, h, value_add, value_add, value_shift, root, value, value, a.one]
  grind

theorem certified_silence (a : CoeffMap R) (z : R) (n : Nat) (root : z^n = -1)
    (c : Scalar) (verified : checked n c) :
    silent n c = true ↔ value a z (arrayOf n c) = 0 := by
  constructor
  · intro h
    simp only [silent, List.all_eq_true, decide_eq_true_eq] at h
    unfold arrayOf
    generalize List.range n = l at *
    induction l with
    | nil => rfl
    | cons i l ih =>
      simp only [List.forall_mem_cons] at h
      rw [List.map_cons, value, h.1, a.zero, ih h.2]
      grind
  · intro hv
    rcases verified with h | ⟨q,m,h⟩
    · exact h
    · have bad := certified_inverse a z n root c q m h
      rw [hv, Semiring.zero_mul] at bad
      exact False.elim (Lean.Grind.Field.zero_ne_one bad)

theorem certified_response (a : CoeffMap R) (z : R) (n : Nat) (root : z^n = -1)
    (y x : Scalar) (vx : checked n x) (vy : checked n y) :
    (response n y x = none ↔ value a z (arrayOf n x) = 0) ∧
    (response n y x = some (y,x,false) ↔
      value a z (arrayOf n x) ≠ 0 ∧ value a z (arrayOf n y) = 0) := by
  simp only [ne_eq, ← certified_silence a z n root x vx, ← certified_silence a z n root y vy]
  unfold response
  cases silent n x <;> cases silent n y <;> simp

def inputBin (s : Emitter) (first n k : Nat) :=
  bin n k (fun r => sample s (first-1+r))

theorem source_window (s : Emitter) (first n k : Nat) (hn : 0 < n) (f : Scalar) :
    pairing n f (inputBin s first n k) =
      total (List.range (2*n)) (fun r => sample s (first-1+r) * signedPower n f (k*r)) :=
  bin_correct n k hn f _

theorem source_certificate :
    let s : Emitter := ⟨1/4,[0,1,0,-1],1,true⟩
    silent 2 (inputBin s 1 2 0) = true ∧
    certificate 2 (inputBin s 1 2 1) [1/2,0] [0] ∧
    certificate 4 (fun i => if i < 2 then 1 else 0) [1/2,-1/2,1/2,-1/2] [-1/2,0,0] := by
  unfold certificate
  decide +kernel

-- A06 resets phase. One period spans exactly W/H cycles in the window.
def squareTable (h : Nat) : Emitter :=
  ⟨1,(List.range h).map (fun i => if i < h/2 then 1 else -1),0,true⟩

theorem square_source (h w t : Nat) (positive : 0 < h) (even : 2 ∣ h) (divides : h ∣ w) :
    (squareTable h).phase = 0 ∧
    sample (squareTable h) t = (if t%h < h/2 then 1 else -1) ∧
    w/h*h = w ∧ w/h ≤ w/2 := by
  have ht := Nat.mod_lt t positive
  have hw := Nat.div_mul_cancel divides
  have bound := Nat.mul_le_mul_left (w/h) (show 2 ≤ h by omega)
  refine ⟨rfl, ?_, hw, by omega⟩
  simp [sample,squareTable,ht]

-- All ranges and the two out-going pairs suffice on a periodic grid.
def admissible (c east north : Cell) : Prop :=
  0 ≤ c.loss ∧ c.loss ≤ 1 ∧ 0 ≤ c.wall ∧ c.wall ≤ 2 ∧
  0 ≤ c.west ∧ c.west ≤ 2 ∧ 0 ≤ c.east ∧ c.east ≤ 2 ∧
  0 ≤ c.south ∧ c.south ≤ 2 ∧ 0 ≤ c.north ∧ c.north ≤ 2 ∧
  -1 ≤ c.gain ∧ c.gain ≤ 1 ∧ c.east = east.west ∧ c.north = north.south

theorem profile_bound (c e n : Cell) (h : admissible c e n) :
    2*(c.west+c.east+c.south+c.north)+c.wall < 4*(8-c.loss) ∧
    c.east = e.west ∧ c.north = n.south := by
  unfold admissible at h
  grind

-- Candidate generation. Substitute x² by inserting zero odd coefficients.
def liftEven : List Rat → List Rat
  | [] => []
  | a::p => a::0::liftEven p

theorem value_lift (a : CoeffMap R) (z : R) (p : List Rat) :
    value a z (liftEven p) = value a (z*z) p := by
  induction p with
  | nil => rfl
  | cons c p ih =>
    simp only [liftEven,value,ih,a.zero]
    grind

-- Multiplication before negacyclic reduction. The high product
-- coefficients are m. Low coefficients minus m give the reduced r.
def reducedProduct (n : Nat) (p q r m : List Rat) : Prop :=
  timesPoly p q = plusPoly r (plusPoly m (List.replicate n 0 ++ m))

theorem reduction_value (a : CoeffMap R) (z : R) (n : Nat) (root : z^n = -1)
    (p q r m : List Rat) (h : reducedProduct n p q r m) :
    value a z r = value a z p * value a z q := by
  unfold reducedProduct at h
  rw [← value_product, h, value_add, value_add, value_shift, root]
  grind

theorem inverse_level (a : CoeffMap R) (z : R) (n : Nat) (root : z^n = -1)
    (p alt folded lower result m k : List Rat)
    (pair : reducedProduct n p alt (liftEven folded) m)
    (base : value a (z*z) folded * value a (z*z) lower = 1)
    (lift : reducedProduct n alt (liftEven lower) result k) :
    value a z p * value a z result = 1 := by
  have combine := reduction_value a z n root _ _ _ _ pair
  rw [value_lift] at combine
  rw [reduction_value a z n root _ _ _ _ lift, value_lift, ← Semiring.mul_assoc,
      ← combine, base]

-- Connecting signed collection to the same single root used above.
theorem value_append (a : CoeffMap R) (z : R) (p q : List Rat) :
    value a z (p ++ q) = value a z p + z^p.length * value a z q := by
  induction p with
  | nil => simp only [List.nil_append, value, List.length_nil, Semiring.pow_zero]; grind
  | cons c p ih =>
    simp only [List.cons_append, value, List.length_cons, ih, Semiring.pow_succ]
    grind

theorem value_zeros (a : CoeffMap R) (z : R) (s : List Nat) (c : Scalar)
    (h : ∀ i ∈ s, c i = 0) : value a z (s.map c) = 0 := by
  induction s with
  | nil => rfl
  | cons j s ih =>
    simp only [List.forall_mem_cons] at h
    rw [List.map_cons, value, h.1, a.zero, ih h.2]
    grind

theorem value_deposit (a : CoeffMap R) (z : R) (n i : Nat) (hi : i < n) (c : Rat) :
    value a z (arrayOf n (deposit i c)) = a.toR c * z^i := by
  induction n with
  | zero => omega
  | succ n ih =>
    unfold arrayOf
    rw [List.range_succ, List.map_append, value_append, List.length_map, List.length_range,
      List.map_singleton, value, value]
    by_cases h : i = n
    · subst i
      rw [value_zeros a z _ _ (by intro j hj; simp [deposit, show j ≠ n by
            have := List.mem_range.mp hj; omega])]
      simp only [deposit, ite_true]
      grind
    · have := ih (by omega)
      unfold arrayOf at this
      rw [this, show deposit i c n = 0 by simp [deposit, Ne.symm h], a.zero]
      grind

theorem value_pointwise (a : CoeffMap R) (z : R) (s : List Nat) (p q : Scalar) :
    value a z (s.map (fun i => p i + q i)) =
      value a z (s.map p) + value a z (s.map q) := by
  induction s with
  | nil => simp only [List.map_nil,value]; grind
  | cons j s ih => simp only [List.map_cons,value,a.add,ih]; grind

def powerSum (a : CoeffMap R) (z : R) : List Term → R
  | [] => 0
  | t::l => a.toR t.2 * z^t.1 + powerSum a z l

theorem root_collect (a : CoeffMap R) (z : R) (n : Nat) (hn : 0 < n) (root : z^n = -1)
    (l : List Term) : value a z (arrayOf n (collect n l)) = powerSum a z l := by
  induction l with
  | nil => exact value_zeros a z _ _ (fun i _ => rfl)
  | cons t l ih =>
    let c := if t.1%(2*n) < n then t.2 else -t.2
    change value a z ((List.range n).map fun i => deposit (t.1%n) c i + collect n l i) = _
    rw [value_pointwise a z _ (deposit (t.1%n) c) (collect n l), powerSum]
    change value a z (arrayOf n _) + value a z (arrayOf n (collect n l)) = _
    rw [ih, value_deposit _ _ _ _ (Nat.mod_lt _ hn), root_power z n t.1 hn root]
    have neg : a.toR (-t.2) + a.toR t.2 = 0 := by
      rw [← a.add, Rat.neg_add_cancel, a.zero]
    unfold c
    split <;> grind

theorem root_dft (a : CoeffMap R) (z : R) (n k : Nat) (hn : 0 < n)
    (root : z^n = -1) (v : Scalar) :
    value a z (arrayOf n (bin n k v)) =
      powerSum a z ((List.range (2*n)).map (fun r => (k*r,v r))) :=
  root_collect a z n hn root _

end Acoustics
