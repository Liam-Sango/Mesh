import Acoustics.Wave

namespace Acoustics

-- Components of the exact energy balance, with energy multiplied by two.
def density (c : Cell) (u v : Rat) : Rat :=
  (8-c.loss)*(u-v)^2 + c.wall*u*v

theorem work (c : Cell) (u v w e s a z : Rat) :
    let y := advance c u v w e s a z
    density c y u - density c u v =
      (flux c u w e s a + c.wall*u + 8*c.gain*z)*(y-v) - c.loss*(y-v)^2 := by
  have h := balance c u v w e s a z
  unfold density
  grind

theorem face_pair (b u u' v v' y y' : Rat) :
    b*(u'-u)*(y-v) + b*(u-u')*(y'-v') =
      b*(u-u')*(v-v') - b*(y-y')*(u-u') := by grind

theorem split_product (u v : Rat) :
    4*u*v = (u+v)^2 - (u-v)^2 := by grind

theorem face_bound (a b : Rat) :
    (a-b)^2 ≤ 2*(a^2+b^2) := by
  have h : 0 ≤ (a+b)*(a+b) := by
    by_cases hab : 0 ≤ a+b
    · exact Rat.mul_nonneg hab hab
    · have hn : 0 ≤ -(a+b) := by grind
      have := Rat.mul_nonneg hn hn
      grind
  grind

end Acoustics
