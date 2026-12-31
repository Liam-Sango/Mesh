import Volume.Physical

namespace Volume

variable {a b c R : Nat}

/-- The packed input has exactly R triples of arrays. The offsets are
    proved in bounds even when an axis is empty (no valid coordinate). -/
def unpack (data : Fin (R * (a+b+c)) → Rat) (q : Fin R) :
    Term (Fin a) (Fin b) (Fin c) :=
  have stop : q.val * (a+b+c) + (a+b+c) ≤ R * (a+b+c) := by
    rw [← Nat.succ_mul]
    exact Nat.mul_le_mul_right _ q.isLt
  ⟨fun i => data ⟨q.val*(a+b+c) + i.val, by omega⟩,
   fun j => data ⟨q.val*(a+b+c) + a + j.val, by omega⟩,
   fun k => data ⟨q.val*(a+b+c) + a + b + k.val, by omega⟩⟩

def supplied (data : Fin (R * (a+b+c)) → Rat) : Grid a b c :=
  (List.finRange R).map (unpack data)

theorem source_sum {I X Y Z : Type} (ts : List I) (f : I → Term X Y Z) (i : X) (j : Y) (k : Z) :
    decode (ts.map f) i j k = (ts.map fun q => (f q).x i * (f q).y j * (f q).z k).sum := by
  induction ts with
  | nil => rfl
  | cons t ts ih => simp only [List.map_cons, decode, outer, ih, List.sum_cons]

theorem entry (data : Fin (R * (a+b+c)) → Rat) (i : Fin a) (j : Fin b) (k : Fin c) :
    (supplied (a:=a) (b:=b) (c:=c) (R:=R) data).length = R ∧
    decode (supplied (R:=R) data) i j k =
      ((List.finRange R).map fun q =>
        let t := unpack (a:=a) (b:=b) (c:=c) (R:=R) data q
        t.x i * t.y j * t.z k).sum := by
  exact ⟨by simp [supplied], source_sum _ _ _ _ _⟩

/-- Includes indicators and clipped triangular profiles. Amplitude is
    applied once, to the first factor only. -/
def sourceTerm {X Y Z : Type} (A : Rat) (x : X → Rat) (y : Y → Rat) (z : Z → Rat) : Term X Y Z :=
  ⟨fun i => A * x i, y, z⟩

theorem amplitude {X Y Z : Type} (A : Rat) (x : X → Rat) (y : Y → Rat) (z : Z → Rat)
    (i : X) (j : Y) (k : Z) :
    decode [sourceTerm A x y z] i j k = A * (x i * y j * z k) := by
  simp only [decode, sourceTerm, outer, Rat.add_zero, Rat.mul_assoc]

def termCountOK (r : Nat) := decide (0 < r ∧ r ≤ 512)

def offsetsOK (t : Taps) :=
  decide (0 < t.length ∧ t.length ≤ 31) &&
    t.all (fun p => decide (-2048 ≤ p.1 ∧ p.1 ≤ 2048)) &&
    decide (t.map Prod.fst).Nodup

theorem valid_offsets (t : Taps) : offsetsOK t = true ↔
    (0 < t.length ∧ t.length ≤ 31) ∧
    (∀ p ∈ t, -2048 ≤ p.1 ∧ p.1 ≤ 2048) ∧ (t.map Prod.fst).Nodup := by
  simp [offsetsOK, and_assoc]

def checkEnergy (thermal heatOnly : Bool) (capacity : Option Rat) (hx hy hz sum : Rat) :=
  match capacity with
  | some k => if thermal && heatOnly && decide (0 < k) then some (energy k hx hy hz sum) else none
  | none => none

theorem energy_domain (thermal heatOnly : Bool) (capacity : Option Rat) (hx hy hz sum e : Rat) :
    checkEnergy thermal heatOnly capacity hx hy hz sum = some e ↔
      thermal = true ∧ heatOnly = true ∧
      ∃ k, capacity = some k ∧ 0 < k ∧ energy k hx hy hz sum = e := by
  cases capacity <;> simp [checkEnergy, and_assoc]

def checkTime (thermal heatOnly : Bool) (steps : Nat) (hx hy hz diffusivity : Rat) :=
  if thermal && heatOnly && decide (hx = hy ∧ hy = hz ∧ 0 < diffusivity)
  then some (elapsed steps hx diffusivity) else none

theorem clock_domain (thermal heatOnly : Bool) (steps : Nat) (hx hy hz d t : Rat) :
    checkTime thermal heatOnly steps hx hy hz d = some t ↔
      thermal = true ∧ heatOnly = true ∧ hx = hy ∧ hy = hz ∧ 0 < d ∧ elapsed steps hx d = t := by
  unfold checkTime
  split <;> simp_all <;> grind

theorem admissibility_examples :
    termCountOK 512 ∧ ¬termCountOK 513 ∧
    offsetsOK [(-2, -1), (2, 2)] ∧ ¬offsetsOK [(0, 1), (0, 2)] ∧
    ¬offsetsOK [(2049, 1)] ∧
    checkEnergy true true (some 3) 1 2 4 (-27/4) = some (-162) ∧
    checkTime true true 1 1 2 4 1 = none ∧ checkTime true true 2 2 2 2 2 = some 1 := by
  decide +kernel

/-- Mixed readout list. One requested scalar is a finite sum of scaled
    rows, permitting independent derivative branches, physical units and
    different positions. Prefixes are specified by the expanded history. -/
structure Reading (a b c : Nat) where
  position : Nat
  weight : Rat
  x : Row (Fin a)
  y : Row (Fin b)
  z : Row (Fin c)

theorem trace (ss : List (Pass a b c)) (r : Grid a b c) (qs : List (List (Reading a b c))) :
    (qs.map fun q => (q.map fun p =>
      p.weight * compact p.x p.y p.z (evolve (ss.take p.position) r)).sum) =
    (qs.map fun q => (q.map fun p =>
      p.weight * dense p.x p.y p.z (conventional (ss.take p.position) (decode r))).sum) := by
  simp only [readout]

end Volume
