import Volume.Projection
import Volume.Conservation

namespace Volume

/-- Excess energy in joules for a uniform volumetric heat capacity.
    The sum uses cell averages in kelvins above ambient. -/
def energy (capacity hx hy hz sum : Rat) : Rat :=
  capacity * hx * hy * hz * sum

variable {a b c : Nat}

/-- Each cell of the dense box contributes its own energy. Contracting
    the three profiles before applying the material factor agrees. -/
theorem box_energy (ss : List (Pass a b c)) (r : Grid a b c)
    (xs : List (Fin a)) (ys : List (Fin b)) (zs : List (Fin c))
    (capacity hx hy hz : Rat) :
    energy capacity hx hy hz
        (compact (unitWeights xs) (unitWeights ys) (unitWeights zs) (evolve ss r)) =
      (xs.map fun i => (ys.map fun j => (zs.map fun k =>
        energy capacity hx hy hz (conventional ss (decode r) i j k)).sum).sum).sum := by
  have distribute {I : Type} (is : List I) (f : I → Rat) :
      energy capacity hx hy hz (is.map f).sum =
        (is.map fun i => energy capacity hx hy hz (f i)).sum := by
    induction is with
    | nil => simp [energy]
    | cons i is ih =>
      unfold energy at *
      simp only [List.map_cons, List.sum_cons, Rat.mul_add, ih]
  rw [total]
  simp only [distribute]

theorem periodic_energy (steps : Nat) (r : Grid (a+1) (b+1) (c+1))
    (capacity hx hy hz : Rat) :
    energy capacity hx hy hz (compact (allRows _) (allRows _) (allRows _)
      (evolve (List.replicate steps (diffuse .periodic)) r)) =
    energy capacity hx hy hz (compact (allRows _) (allRows _) (allRows _) r) := by
  rw [periodic_total]

theorem material_example :
    energy 4194304 (1/128) (1/128) (1/128) 3 = 6 ∧
    energy 8388608 (1/128) (1/128) (1/128) 3 = 12 := by decide +kernel

/-- Equal-width payloads only. The executable reference uses enclosures. -/
theorem larger_payloads :
    4096^3 * 8 = 512 * 1024^3 ∧ 3 * (3 * 4096) * 8 = 288 * 1024 ∧
    8192^3 * 8 = 4 * 1024^4 ∧ 3 * (3 * 8192) * 8 = 576 * 1024 := by decide

/-- VOL1. One positive pulse, a one-cubic-metre cell and the two
    exterior laws. The signed cases follow the same box_energy law. -/
theorem pulse_joules :
    let full := allRows 2
    let read := fun b => energy 16 1 1 1 (compact full full full (evolve [diffuse b] impulse))
    let corner := fun b => energy 16 1 1 1
        (compact (pick 0) (pick 0) (pick 0) (evolve [diffuse b] impulse))
    read .periodic = 16 ∧ read .zero = 27/4 ∧
    corner .periodic = 2 ∧ corner .zero = 2 := by decide +kernel

end Volume
