import Acoustics.Ledger

namespace Acoustics

-- N is the half-window. The exact complex data are the N coordinates
-- in Q[x]/(x^N+1). Test against any linear functional on this basis.
abbrev Term := Nat × Rat
-- Analytic interpretation of the signed normal form. The equality
-- applies in every commutative ring with a root of x^n+1.
open Lean.Grind in
theorem root_power {R : Type} [CommRing R] (x : R) (n e : Nat)
    (hn : 0 < n) (root : x^n = -1) :
    x^e = if e%(2*n) < n then x^(e%n) else -(x^(e%n)) := by
  have period : x^(2*n) = 1 := by
    rw [Nat.two_mul, Semiring.pow_add, root]
    grind
  have many (k : Nat) : x^((2*n)*k) = 1 := by
    induction k with
    | zero => rw [Nat.mul_zero, Semiring.pow_zero]
    | succ k ih => rw [Nat.mul_succ, Semiring.pow_add, ih, period, Semiring.one_mul]
  let r := e%(2*n)
  have rem : x^e = x^r := by
    calc
      x^e = x^(r+2*n*(e/(2*n))) := by rw [show r+2*n*(e/(2*n)) = e from Nat.mod_add_div _ _]
      _ = x^r := by rw [Semiring.pow_add, many, Semiring.mul_one]
  have rmod : r%n = e%n := Nat.mod_mod_of_dvd _ (Nat.dvd_mul_left n 2)
  rw [rem, ← rmod]
  change x^r = if r < n then _ else _
  split
  · rw [Nat.mod_eq_of_lt (by assumption)]
  · have hr : r < 2*n := Nat.mod_lt _ (by omega)
    have eq : r%n = r-n := by
      rw [Nat.mod_eq_sub_mod (by omega), Nat.mod_eq_of_lt (by omega)]
    rw [eq]
    calc
      x^r = x^(r-n+n) := by rw [Nat.sub_add_cancel (by omega)]
      _ = _ := by rw [Semiring.pow_add, root]; grind


def signedPower (n : Nat) (f : Scalar) (e : Nat) : Rat :=
  if e%(2*n) < n then f (e%n) else -(f (e%n))

def collect (n : Nat) (l : List Term) (i : Nat) :=
  total l (fun t => deposit (t.1%n) (if t.1%(2*n) < n then t.2 else -t.2) i)

def pairing (n : Nat) (f c : Scalar) := total (List.range n) (fun i => f i * c i)

theorem collected (n : Nat) (hn : 0 < n) (f : Scalar) (l : List Term) :
    pairing n f (collect n l) = total l (fun t => t.2 * signedPower n f t.1) := by
  induction l with
  | nil =>
    have h : ∀ i, collect n [] i = 0 := fun _ => rfl
    unfold pairing
    simp only [h, Rat.mul_zero, total_zero]
    rfl
  | cons t l ih =>
    let a := if t.1%(2*n) < n then t.2 else -t.2
    have expand : ∀ i, f i * collect n (t::l) i =
        f i * deposit (t.1%n) a i + f i * collect n l i := by
      intro i
      exact Rat.mul_add _ _ _
    unfold pairing at *
    simp only [expand]
    rw [total_add, deposit_total _ List.nodup_range, ih,
      ite_eq_left (List.mem_range.mpr (Nat.mod_lt t.1 hn))]
    have term : f (t.1%n) * a = t.2 * signedPower n f t.1 := by
      unfold signedPower a
      split <;> grind
    rw [term]
    rfl

def bin (n k : Nat) (v : Scalar) : Scalar :=
  collect n ((List.range (2*n)).map (fun r => (k*r, v r)))

theorem bin_correct (n k : Nat) (hn : 0 < n) (f v : Scalar) :
    pairing n f (bin n k v) =
    total (List.range (2*n)) (fun r => v r * signedPower n f (k*r)) := by
  unfold bin
  rw [collected n hn]
  simp [total, List.map_map, Function.comp_def]

-- A reduced coefficient vector vanishes iff all its linear probes vanish.
def silent (n : Nat) (c : Scalar) : Bool := (List.range n).all (fun i => decide (c i = 0))

theorem silent_iff (n : Nat) (c : Scalar) :
    silent n c = true ↔ ∀ f, pairing n f c = 0 := by
  simp only [silent, List.all_eq_true, decide_eq_true_eq]
  constructor
  · intro h f
    unfold pairing
    rw [← total_zero (List.range n)]
    apply congrArg List.sum
    apply List.map_congr_left
    intro i hi
    rw [h i hi, Rat.mul_zero]
  · intro h i hi
    have hh := h (deposit i 1)
    unfold pairing at hh
    have a : ∀ j, deposit i 1 j * c j = c j * deposit i 1 j := fun _ => Rat.mul_comm _ _
    simp only [a] at hh
    rwa [deposit_total _ List.nodup_range, ite_eq_left hi, Rat.mul_one] at hh

def response (n : Nat) (y x : Scalar) : Option (Scalar × Scalar × Bool) :=
  if silent n x then none else some (y, x, !(silent n y))

theorem undefined_iff (n : Nat) (y x : Scalar) :
    response n y x = none ↔ ∀ f, pairing n f x = 0 := by
  rw [← silent_iff]
  simp [response]

theorem zero_phase (n : Nat) (y x : Scalar) (hx : silent n x = false) :
    response n y x = some (y,x,false) ↔ ∀ f, pairing n f y = 0 := by
  rw [← silent_iff]
  simp [response,hx]

def powers (n : Nat) (c : Scalar) : List Term :=
  (List.range n).flatMap fun i =>
    (List.range n).map fun j => (2*n+i-j,c i*c j)

def squaredMagnitude (n : Nat) (c : Scalar) := collect n (powers n c)

-- Conjugate exponents are negated modulo W. This is the double sum for
-- the product, before reduction, observed on an arbitrary basis probe.
theorem norm_correct (n : Nat) (hn : 0 < n) (f c : Scalar) :
    pairing n f (squaredMagnitude n c) =
      total (List.range n) (fun i => total (List.range n)
        (fun j => (c i*c j)*signedPower n f (2*n+i-j))) := by
  unfold squaredMagnitude powers
  rw [collected n hn]
  generalize List.range n = l
  suffices ∀ s : List Nat, total (s.flatMap fun i =>
      l.map fun j => (2*n+i-j,c i*c j)) (fun t => t.2*signedPower n f t.1) =
      total s (fun i => total l (fun j => (c i*c j)*signedPower n f (2*n+i-j))) from this l
  intro s
  induction s with
  | nil => rfl
  | cons a s ih =>
    simp only [total, List.flatMap_cons, List.map_append, List.sum_append, List.map_cons,
      List.sum_cons, List.map_map, Function.comp_def] at *
    rw [ih]

theorem bin_example :
    let x := fun i : Nat => if i = 0 then (1:Rat) else if i = 2 then -1 else 0
    silent 2 (bin 2 0 x) = true ∧ silent 2 (bin 2 2 x) = true ∧
    bin 2 1 x 0 = 2 ∧ bin 2 1 x 1 = 0 ∧ squaredMagnitude 2 (bin 2 1 x) 0 = 4 := by
  decide +kernel

theorem division_check (a b c d re im : Rat) (nz : c^2+d^2 ≠ 0)
    (hr : re = (a*c+b*d)/(c^2+d^2)) (hi : im = (a*d-b*c)/(c^2+d^2)) :
    re*c+im*d = a ∧ im*c-re*d = -b ∧ (re^2+im^2)*(c^2+d^2) = a^2+b^2 := by
  have r : re*(c^2+d^2) = a*c+b*d := by rw [hr, Rat.div_mul_cancel nz]
  have i : im*(c^2+d^2) = a*d-b*c := by rw [hi, Rat.div_mul_cancel nz]
  have cancel (x y : Rat) (h : x*(c^2+d^2) = y*(c^2+d^2)) : x = y := by
    rw [← Rat.mul_div_cancel (a := x) nz, h, Rat.mul_div_cancel nz]
  have rr : re*c+im*d = a := cancel _ _ (by grind)
  have ii : im*c-re*d = -b := cancel _ _ (by grind)
  exact ⟨rr,ii,by grind⟩

def intensity (p scale : Rat) : Int := max 0 (min 255 (128+p/scale).floor)

theorem clipped (p scale : Rat) : 0 ≤ intensity p scale ∧ intensity p scale ≤ 255 ∧
    (intensity p scale = 0 ∨ (intensity p scale : Rat) ≤ 128+p/scale) ∧
    (intensity p scale = 255 ∨ 128+p/scale < (intensity p scale : Rat)+1) := by
  let x := 128+p/scale
  have h := Rat.floor_le x
  have k : x < ((x.floor+1 : Int) : Rat) := Rat.floor_lt_iff.mp (by omega)
  simp only [Rat.intCast_add, Rat.intCast_one] at k
  have lower : intensity p scale ≠ 0 → intensity p scale ≤ x.floor := by
    unfold intensity x; omega
  have upper : intensity p scale ≠ 255 → x.floor ≤ intensity p scale := by
    unfold intensity x; omega
  refine ⟨by unfold intensity; omega, by unfold intensity; omega, ?_, ?_⟩
  · by_cases b : intensity p scale = 0
    · exact Or.inl b
    · exact Or.inr (Rat.le_trans (Rat.intCast_le_intCast.mpr (lower b)) h)
  · by_cases b : intensity p scale = 255
    · exact Or.inl b
    · have := Rat.intCast_le_intCast.mpr (upper b)
      right
      change x < _
      grind

end Acoustics
