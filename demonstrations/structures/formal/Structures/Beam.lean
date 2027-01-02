import Structures.Linear

namespace Structures

-- Cubic Hermite bending on s in [0,1]. Endpoint slope coordinates
-- b,d already include L. Multiply the force rows by EI/L³ and map
-- the two work-conjugate rotation entries back by L.
def c2 (a b c d : Rat) := 3*(c-a)-2*b-d
def c3 (a b c d : Rat) := 2*(a-c)+b+d
def curve (a b c d s : Rat) := a+b*s+c2 a b c d*s^2+c3 a b c d*s^3
def slope (a b c d s : Rat) := b+2*c2 a b c d*s+3*c3 a b c d*s^2
def bend (a b c d s : Rat) := 2*c2 a b c d+6*c3 a b c d*s

theorem interpolation (a b c d : Rat) :
    curve a b c d 0 = a ∧ curve a b c d 1 = c ∧
    slope a b c d 0 = b ∧ slope a b c d 1 = d := by
  unfold curve slope c2 c3
  repeat constructor
  all_goals grind

theorem shift_section (a b c d s h : Rat) :
    curve a b c d (s+h) = curve a b c d s + h*slope a b c d s +
      h^2*(c2 a b c d + 3*c3 a b c d*s) + h^3*c3 a b c d ∧
    slope a b c d (s+h) = slope a b c d s + h*bend a b c d s +
      3*h^2*c3 a b c d ∧
    bend a b c d (s+h) = bend a b c d s + 6*h*c3 a b c d := by
  unfold curve slope bend
  repeat constructor
  all_goals grind

-- Exact integral of (2u+6vs)(2p+6qs) from zero to one.
def curvatureWork (u v p q : Rat) := 4*u*p+6*(u*q+p*v)+12*v*q

theorem virtual_bending (a b c d x y z w : Rat) :
    curvatureWork (c2 a b c d) (c3 a b c d) (c2 x y z w) (c3 x y z w) =
      x*(12*a+6*b-12*c+6*d)+y*(6*a+4*b-6*c+2*d)+
      z*(-12*a-6*b+12*c-6*d)+w*(6*a+2*b-6*c+4*d) := by
  unfold curvatureWork c2 c3
  grind

theorem end_recovery (a b c d : Rat) :
    6*c3 a b c d = 12*a+6*b-12*c+6*d ∧
    -bend a b c d 0 = 6*a+4*b-6*c+2*d ∧
    bend a b c d 1 = 6*a+2*b-6*c+4*d := by
  unfold bend c2 c3
  repeat constructor
  all_goals grind

theorem uniform_load (a b c d : Rat) :
    12*a+6*b+4*c2 a b c d+3*c3 a b c d = 6*a+b+6*c-d := by
  unfold c2 c3
  grind

theorem beam_energy (u v : Rat) :
    curvatureWork u v u v = (2*u+3*v)^2+3*v^2 := by
  unfold curvatureWork
  grind

theorem frame_strain (normal ky kz y z : Rat) :
    (normal-ky*z+kz*y)+(normal-ky*(-z)+kz*(-y)) = 2*normal := by grind

theorem torsion (t G J twist L : Rat) (law : t*L = G*J*twist) :
    t*twist*L = G*J*twist^2 := by
  have h := congrArg (fun r => r*twist) law
  grind

theorem tip_load (p : Rat) :
    12*(2*p)-6*(3*p) = 6*p ∧ -6*(2*p)+4*(3*p) = 0 ∧
    bend 0 0 (2*p) (3*p) 1 = 0 := by
  unfold bend c2 c3
  repeat constructor
  all_goals grind

-- One plane in physical coordinates. sigma is +1 for local y and
-- -1 for local z. Both trial and virtual rotations carry sigma L.
theorem tip_scaling (f m a b k L sigma : Rat) (sgn : sigma*sigma = 1)
    (force : f = k*(12*a-6*sigma*L*b))
    (moment : m = k*sigma*L*(-6*a+4*sigma*L*b)) :
    12*k*L*a = 4*L*f+6*sigma*m ∧
    2*k*L*L*b = sigma*L*f+2*m := by
  rw [force,moment]
  have h := congrArg (fun t => k*L*a*t) sgn
  have j := congrArg (fun t => k*L*L*b*t) sgn
  constructor <;> grind

end Structures
