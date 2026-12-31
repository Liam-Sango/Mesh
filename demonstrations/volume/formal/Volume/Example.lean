import Volume.Bounds

namespace Volume

def heat : Taps := [(-1, 1/4), (0, 1/2), (1, 1/4)]

def diffuse (b : Boundary) {a d c : Nat} : Pass a d c :=
  ⟨stencil b heat, stencil b heat, stencil b heat⟩

/-- A proof for all rows, including length one. Missing taps lose weight. -/
theorem heat_smooth {n : Nat} (b : Boundary) (j : Fin n) :
    Smooth (stencil b heat j) := by
  simp only [heat, stencil, List.filterMap_cons, List.filterMap_nil]
  cases locate b j (-1) <;> cases locate b j 0 <;> cases locate b j 1 <;>
    simp [Smooth, dot] <;> decide +kernel

theorem diffusion {a b c : Nat} (mode : Boundary) (steps : Nat) (r : Grid a b c)
    (m : Rat) (hm : 0 ≤ m) (hr : ∀ i j k, Safe (decode r i j k) m) :
    ∀ i j k, Safe (decode (evolve (List.replicate steps (diffuse mode)) r) i j k) m := by
  apply maximum_principle _ _ m hm _ hr
  intro s hs
  have eq := (List.mem_replicate.mp hs).2
  subst s
  exact ⟨heat_smooth mode, heat_smooth mode, heat_smooth mode⟩

def pulse : Fin 2 → Rat := fun i => if i.val = 0 then 1 else 0

def impulse : Grid 2 2 2 := [⟨pulse, pulse, pulse⟩]

theorem pulse_valid (i j k : Fin 2) : Safe (decode impulse i j k) 1 := by
  simp [decode, impulse, pulse, outer, Safe, Rat.add_zero]
  by_cases hi : i = 0 <;> by_cases hj : j = 0 <;> by_cases hk : k = 0 <;> simp [hi, hj, hk] <;> decide +kernel

theorem pulse_periodic :
    compact (pick 1) (pick 1) (pick 1) (evolve [diffuse .periodic] impulse) = 1/8 := by
  decide +kernel

theorem pulse_zero :
    compact (pick 1) (pick 1) (pick 1) (evolve [diffuse .zero] impulse) = 1/64 := by
  decide +kernel

end Volume
