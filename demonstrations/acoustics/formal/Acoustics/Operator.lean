import Acoustics.Wave

namespace Acoustics

-- One row of the block matrix before equal columns are coalesced.
def row (c : Cell) (u v w e s a z : Rat) : Rat :=
  (16-2*c.loss-c.wall-c.west-c.east-c.south-c.north)*u +
  (2*c.loss-8)*v + c.west*w + c.east*e + c.south*s + c.north*a + 8*c.gain*z

theorem coalesce (x a b : Rat) : a*x + b*x = (a+b)*x := by grind

theorem scaled_row (c : Cell) (k u v w e s a z : Rat) :
    row c (k*u) (k*v) (k*w) (k*e) (k*s) (k*a) (k*z) =
      (8*k)*advance c u v w e s a z := by
  unfold row advance flux
  grind

def scale (k : Rat) (x : State) : State :=
  ⟨fun i => k*x.now i, fun i => k*x.past i, fun j => k*x.drive j⟩

def applyBlock (p : Site) (m : Medium) (x : State) : State :=
  ⟨stencil row p m x, fun i => 8*x.now i, fun j => 8*x.drive (j+1)⟩

theorem scaled_step (p : Site) (m : Medium) (k : Rat) (x : State) :
    applyBlock p m (scale k x) = scale (8*k) (step p m x) := by
  unfold applyBlock scale step
  congr 1
  · funext i
    exact scaled_row _ _ _ _ _ _ _ _ _
  · funext i
    exact (Rat.mul_assoc _ _ _).symm
  · funext j
    exact (Rat.mul_assoc _ _ _).symm

def blocks (p : Site) (m : Medium) (x : State) : Nat → State
  | 0 => x
  | t+1 => applyBlock p m (blocks p m x t)

def factor : Nat → Rat
  | 0 => 1
  | t+1 => 8 * factor t

theorem factor_pos (t : Nat) : 0 < factor t := by
  induction t with
  | zero => decide
  | succ t ih => exact Rat.mul_pos (by decide : (0:Rat) < 8) ih

theorem scaled_run (p : Site) (m : Medium) (x : State) (t : Nat) :
    blocks p m x t = scale (factor t) (evolve p m x t) := by
  induction t with
  | zero => cases x; simp [scale, factor, blocks, evolve]
  | succ t ih => rw [blocks, ih, scaled_step, factor, evolve]

theorem recover {n p : Site} (h : Tiles n p) (m : Medium) (x : State) (t : Nat) (i : Site) :
    (blocks p m x t).now (wrap p i) / factor t =
      (evolve n (m ∘ wrap p) (expand p x) t).now i := by
  rw [scaled_run, propagation h]
  change factor t * _ / factor t = _
  rw [Rat.mul_comm, Rat.mul_div_cancel (by have := factor_pos t; grind)]
  rfl

theorem finite_tape (p : Site) (m : Medium) (x : State) (length : Nat)
    (zero : ∀ j, length ≤ j → x.drive j = 0) (t j : Nat) (hj : length ≤ j) :
    (blocks p m x t).drive j = 0 := by
  induction t generalizing j with
  | zero => exact zero j hj
  | succ t ih =>
    change 8 * (blocks p m x t).drive (j+1) = 0
    rw [ih (j+1) (by omega), Rat.mul_zero]

end Acoustics
