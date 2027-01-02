import Acoustics.Analysis

namespace Acoustics

-- Rational model of the integer numerators. The encoder omits velocities
-- only in pressure-only mode. The augmented physical theorem retains them.
structure Banks (d : Nat) where
  current : Point d → Rat
  history : Point d → Rat
  scale : Rat
  time : Nat

variable {d : Nat} {n p : Point d}

def encode (k : Rat) (x : Signal d) : Banks d :=
  ⟨fun i => k*x.now i, fun i => k*x.past i, k, x.time⟩

def rowUpdate (p : Point d) (c : Point d → Material d) (D : Rat)
    (b : Banks d) (i : Point d) : Rat :=
  let w := c i
  let a := D/(w.mass+w.loss)
  let z := increment w.injection b.time / (w.mass+w.loss)
  (a*(2*w.mass-w.wall-tapWeight w.taps))*b.current i +
    (a*(w.loss-w.mass))*b.history i + lanes p i b.current a 1 w.taps +
    D*(b.scale*z)

def rotate (p : Point d) (c : Point d → Material d) (D : Rat) (b : Banks d) : Banks d :=
  ⟨rowUpdate p c D b, fun i => D*b.current i, D*b.scale, b.time+1⟩

theorem scaled_lanes (i : Point d) (u : Point d → Rat) (a k : Rat) (l : Taps d) :
    lanes p i (fun j => k*u j) a 1 l = lanes p i u a k l := by
  induction l with
  | nil => rfl
  | cons tap l ih =>
    cases tap
    simp only [lanes, ih, Rat.one_mul]

theorem bank_step (p : Point d) (c : Point d → Material d) (D k : Rat)
    (h : ∀ i, (c i).mass + (c i).loss ≠ 0) (x : Signal d) :
    rotate p c D (encode k x) = encode (D*k) (physicalStep p c x) := by
  unfold rotate encode
  congr 1
  · funext i
    simp only [rowUpdate, scaled_lanes]
    apply strip_row
    · exact Rat.div_mul_cancel (h i)
    · rw [pressure_balance p c x i (h i)]
      congr 1
      rw [Rat.mul_comm, Rat.div_mul_cancel (h i)]
  · funext i
    exact (Rat.mul_assoc _ _ _).symm

def simulate (p : Point d) (c : Point d → Material d) (D : Rat) (b : Banks d) :
    Nat → Banks d
  | 0 => b
  | t+1 => rotate p c D (simulate p c D b t)

def denominator (D K : Rat) : Nat → Rat
  | 0 => K
  | t+1 => D * denominator D K t

theorem bank_run (p : Point d) (c : Point d → Material d) (D K : Rat)
    (h : ∀ i, (c i).mass + (c i).loss ≠ 0) (x : Signal d) (t : Nat) :
    simulate p c D (encode K x) t = encode (denominator D K t) (propagate p c x t) := by
  induction t with
  | zero => rfl
  | succ t ih => rw [simulate, ih, bank_step p c D _ h, propagate, denominator]

theorem bank_read (grid : Grid n p) (c : Point d → Material d) (D K : Rat)
    (hd : 0 < D) (hk : 0 < K) (h : ∀ i, (c i).mass + (c i).loss ≠ 0)
    (x : Signal d) (t : Nat) (i : Point d) :
    let b := simulate p c D (encode K x) t
    b.current (project p i) / b.scale =
      (propagate n (c ∘ project p) (extend p x) t).now i := by
  have pos : 0 < denominator D K t := by
    induction t with
    | zero => exact hk
    | succ t ih => exact Rat.mul_pos hd ih
  rw [bank_run p c D K h, physical_run grid]
  simp only [encode, extend, Function.comp_apply]
  rw [Rat.mul_comm, Rat.mul_div_cancel (by grind)]

end Acoustics
