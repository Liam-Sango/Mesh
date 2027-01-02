import Std

namespace Analytics.Scenarios

inductive Mask where
  | none | first | second | both
  deriving DecidableEq

structure Row where
  units : Int
  cost : Int
  weight : Nat
  copies : Nat
  mask : Mask
  complete : Bool

def mass (r : Row) : Int :=
  if r.complete then (r.weight : Int) * r.copies else 0

def sum (f : Row → Int) : List Row → Int
  | [] => 0
  | r :: rs => mass r * f r + sum f rs

def repeatAdd (x : Int) : Nat → Int
  | 0 => 0
  | n+1 => x + repeatAdd x n

theorem repeat_eq (x : Int) (n : Nat) : repeatAdd x n = (n : Int) * x := by
  induction n with
  | zero => simp [repeatAdd]
  | succ n ih => simp [repeatAdd, ih]; grind

def scan (f : Row → Int) : List Row → Int
  | [] => 0
  | r :: rs =>
    (if r.complete then repeatAdd ((r.weight : Int) * f r) r.copies else 0) + scan f rs

theorem scan_eq (f : Row → Int) (rs : List Row) : scan f rs = sum f rs := by
  induction rs with
  | nil => rfl
  | cons r rs ih =>
    simp only [scan, sum, ih, mass, repeat_eq]
    split <;> grind

structure Model where
  q : Int
  c : Int

def compile (rs : List Row) : Model := ⟨sum Row.units rs, sum Row.cost rs⟩

def raw (rs : List Row) (p : Int) (k : Int) : Int :=
  scan (fun r => r.units * p * k - r.cost) rs

theorem compile_eq (rs : List Row) (p k : Int) :
    raw rs p k = (compile rs).q * p * k - (compile rs).c := by
  simp only [raw, scan_eq, compile]
  induction rs with
  | nil => simp [sum]
  | cons r rs ih => simp only [sum]; grind

def value (m : Model) (p : Int) : Int := (m.q * p + m.q) * p - m.c
def partialPrice (m : Model) (p : Int) : Int := 2 * m.q * p + m.q

def forward (m : Model) (p : Int) : Int × Int :=
  let t := m.q * p
  let dt := 0 * p + m.q * 1
  (t * p + t - m.c, dt * p + t * 1 + dt - 0)

theorem jet (rs : List Row) (p h : Int) :
    raw rs (p+h) (p+h+1) =
      value (compile rs) p + h * partialPrice (compile rs) p + h*h*(compile rs).q := by
  rw [compile_eq]
  unfold value partialPrice
  grind

theorem sensitivity (rs : List Row) (p : Int) :
    forward (compile rs) p = (value (compile rs) p, partialPrice (compile rs) p) ∧
    value (compile rs) p = raw rs p (p+1) ∧
    2 * partialPrice (compile rs) p = raw rs (p+1) (p+1+1) - raw rs (p-1) (p-1+1) := by
  rw [compile_eq, compile_eq, compile_eq]
  simp only [forward, value, partialPrice, Prod.mk.injEq]
  grind

theorem settings (rs : List Row) (ps : List Int) :
    ps.map (forward (compile rs)) =
    ps.map (fun p => (raw rs p (p+1), (raw rs (p+1) (p+1+1) - raw rs (p-1) (p-1+1))/2)) := by
  apply List.map_congr_left
  intro p _
  obtain ⟨a, b, c⟩ := sensitivity rs p
  rw [a, b, ← c, Int.mul_ediv_cancel_left _ (by decide : (2:Int) ≠ 0)]

-- Remainder after removing q times the monic product (z-a)(z-b).
def remPair (m : Model) (a b z : Int) : Int :=
  (m.q + m.q * (a+b)) * z - m.c - m.q*a*b

theorem reduction (m : Model) (a b z : Int) :
    value m z = remPair m a b z + m.q * (z-a) * (z-b) := by
  unfold value remPair
  grind

theorem grid (rs : List Row) (a b c d : Int) :
    let f := remPair (compile rs)
    [f a b a, f a b b, f c d c, f c d d] =
      [a,b,c,d].map (fun p => raw rs p (p+1)) := by
  simp only [List.map, compile_eq, remPair, List.cons.injEq]
  grind

def solve (m : Model) (rounded : Bool) (goal : Int) : Option Int :=
  if rounded = true ∨ m.q = 0 ∨ (goal + m.c) % m.q ≠ 0 then none
  else some ((goal + m.c) / m.q)

theorem target (rs : List Row) (rounded : Bool) (goal p : Int) :
    solve (compile rs) rounded goal = some p ↔
      rounded = false ∧ (compile rs).q ≠ 0 ∧ raw rs p 1 = goal := by
  rw [compile_eq, Int.mul_one]
  unfold solve
  constructor
  · split
    · simp
    · rename_i h
      intro hp
      have hd : (compile rs).q ∣ goal + (compile rs).c :=
        Int.dvd_iff_emod_eq_zero.mpr (by grind)
      have := Int.ediv_mul_cancel hd
      grind
  · rintro ⟨hr, hn, he⟩
    have eq : goal + (compile rs).c = (compile rs).q * p := by grind
    rw [eq]
    have hm := Int.dvd_iff_emod_eq_zero.mp (show (compile rs).q ∣ (compile rs).q * p from ⟨p, rfl⟩)
    simp [hr, hn, hm, Int.mul_ediv_cancel_left _ hn]

theorem truncation : (4:Int)/10 + 4/10 + 4/10 ≠ (4+4+4)/10 := by decide

def massOf (rs : List Row) := sum (fun _ => 1) rs

theorem partition (f : Row → Int) (xs ys : List Row) :
    sum f (xs ++ ys) = sum f xs + sum f ys := by
  induction xs with
  | nil => simp [sum]
  | cons r rs ih => simp [sum, ih, Int.add_assoc]

theorem allNull (rs : List Row) (h : ∀ r ∈ rs, r.complete = false) (f : Row → Int) :
    sum f rs = 0 := by
  induction rs with
  | nil => rfl
  | cons r rs ih =>
    simp at h
    simp [sum, mass, h.1, ih h.2]

-- Integer numerator equality before division. x,y are feature projections.
theorem centered (rs : List Row) (x y : Row → Int) (w a b : Int) :
    scan (fun r => (w*x r-a)*(w*y r-b)) rs =
      w*w*sum (fun r => x r*y r) rs - w*b*sum x rs - w*a*sum y rs + a*b*massOf rs := by
  rw [scan_eq]
  unfold massOf
  induction rs with
  | nil => simp [sum]
  | cons r rs ih => simp only [sum]; grind

theorem covariance (rs : List Row) (x y : Row → Int) (v : Int)
    (hw : massOf rs > 0) :
    let w := massOf rs
    let a := sum x rs
    let b := sum y rs
    v*w*w*w = scan (fun r => (w*x r-a)*(w*y r-b)) rs ↔
      v*w*w = w*sum (fun r => x r*y r) rs - a*b := by
  dsimp only
  rw [centered]
  have h : massOf rs ≠ 0 := by omega
  constructor
  · intro he
    have hh : massOf rs * (v * massOf rs * massOf rs -
        (massOf rs * sum (fun r => x r * y r) rs - sum x rs * sum y rs)) = 0 := by grind
    have hz := (Int.mul_eq_zero.mp hh).resolve_left h
    omega
  · intro he
    rw [he]
    grind

open Mask

def allowed : Mask → Mask → Bool
  | .none, _ | _, .both | .first, .first | .second, .second => true
  | _, _ => false

def cell (rs : List Row) (k : Mask) := sum (fun r => if r.mask = k then 1 else 0) rs

def zeta (rs : List Row) : Mask → Int :=
  let a := cell rs .none
  let b := cell rs .first + a
  let c := cell rs .second
  let d := cell rs .both + c
  fun k => match k with
  | .none => a
  | .first => b
  | .second => c + a
  | .both => d + b

theorem rollup (rs : List Row) (k : Mask) :
    zeta rs k = scan (fun r => if allowed r.mask k then 1 else 0) rs := by
  rw [scan_eq]
  induction rs with
  | nil => cases k <;> simp [zeta, cell, sum]
  | cons r rs ih =>
    cases k <;> cases hm : r.mask <;>
      simp [zeta, cell, sum, hm, allowed] at ih ⊢ <;> grind

def exampleRows : List Row :=
  [⟨4,10,1,2,.none,true⟩, ⟨8,14,2,1,.first,true⟩,
   ⟨0,99,1,1,.second,false⟩, ⟨12,12,2,2,.both,true⟩]

theorem instanceData :
    massOf exampleRows = 8 ∧ forward (compile exampleRows) 3 = (768,504) ∧
    solve (compile exampleRows) false 264 = some 5 ∧
    solve (compile exampleRows) true 264 = Option.none ∧
    solve (compile []) false 0 = Option.none ∧
    solve (compile exampleRows) false 265 = Option.none ∧
    sum (fun r => r.units*r.cost) exampleRows = 880 ∧
    zeta exampleRows .both = 8 := by decide


theorem expanded (r : Row) (f : Row → Int) :
    (if r.complete then repeatAdd (f r) (r.copies * r.weight) else 0) = mass r * f r := by
  simp only [mass, repeat_eq, Int.natCast_mul]
  split <;> grind

theorem mean (rs : List Row) (x : Row → Int) (a : Int)
    (hw : massOf rs > 0) :
    a * massOf rs = scan x rs ↔
    sum x rs % massOf rs = 0 ∧ sum x rs / massOf rs = a := by
  rw [scan_eq]
  constructor
  · intro h
    rw [← h, Int.mul_comm a]
    exact ⟨Int.dvd_iff_emod_eq_zero.mp ⟨a,rfl⟩, Int.mul_ediv_cancel_left _ (by omega)⟩
  · rintro ⟨hm, he⟩
    rw [← he]
    exact Int.ediv_mul_cancel (Int.dvd_iff_emod_eq_zero.mpr hm)

theorem positive (rs : List Row) (valid : ∀ r ∈ rs, 0 < r.weight ∧ 0 < r.copies) :
    0 ≤ massOf rs ∧ (massOf rs > 0 ↔ ∃ r ∈ rs, r.complete = true) := by
  unfold massOf
  induction rs with
  | nil => simp [sum]
  | cons r rs ih =>
    simp at valid
    obtain ⟨hne, hi⟩ := ih valid.2
    simp only [sum, mass, Int.mul_one]
    have hp : 0 < (r.weight : Int) * r.copies := Int.mul_pos (by omega) (by omega)
    split <;> grind

-- Count expanded price-line visits and compact coefficient visits independently
-- of the implementation's arithmetic charges. Three scans give value and tangent.
def visits (g n : Nat) : Nat → Nat × Nat
  | 0 => (g, 0)
  | k+1 => let r := visits g n k; (r.1, r.2 + 3*n)

theorem visits_eq (g n k : Nat) : visits g n k = (g, k * (3*n)) := by
  induction k with
  | zero => simp [visits]
  | succ k ih => simp [visits, ih, Nat.succ_mul]

theorem fixtureCosts :
    visits 3 5 1000 = (3,15000) ∧
    5*3 + (4+8)*1000 = 12015 ∧
    (3*6*5+1)*1000 = 91000 ∧
    4*2+2*3+5 = 19 ∧ 3*4 = 12 ∧
    4 + 2*(2*2+2*2+3*3) = 38 ∧ 2*(2*2+4) = 16 ∧
    14*3+7+2+4*3 = 63 ∧ (3+4*6)*8 = 216 ∧
    2*3+4 = 10 ∧ 2+3+2+5 = 12 := by rw [visits_eq]; decide

inductive Rule where
  | fixed | rounded | ranked | predicate | variableMembers
  deriving DecidableEq
inductive Refusal where
  | rounding | discrete | newCohort
  deriving DecidableEq

def differentiate (m : Model) (p : Int) : Rule → Except Refusal (Int × Int)
  | .fixed => .ok (forward m p)
  | .rounded => .error .rounding
  | .ranked | .predicate => .error .discrete
  | .variableMembers => .error .newCohort

theorem guarded (rs : List Row) (p : Int) (r : Rule) (y d : Int) :
    differentiate (compile rs) p r = .ok (y,d) ↔
      r = .fixed ∧ y = raw rs p (p+1) ∧
      2*d = raw rs (p+1) (p+1+1) - raw rs (p-1) (p-1+1) := by
  obtain ⟨a,b,c⟩ := sensitivity rs p
  rw [← c]
  cases r <;> simp [differentiate,a,b,eq_comm] <;> omega

theorem refused (m : Model) (p : Int) :
    differentiate m p .rounded = .error .rounding ∧
    differentiate m p .ranked = .error .discrete ∧
    differentiate m p .predicate = .error .discrete ∧
    differentiate m p .variableMembers = .error .newCohort := ⟨rfl,rfl,rfl,rfl⟩

end Analytics.Scenarios
