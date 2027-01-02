import Acoustics.Operator

namespace Acoustics

def uniform (i : Site) : Cell :=
  ⟨0,0,1,1,1,1,if i = (0,0) then 1 else 0⟩

def pulse : State := ⟨fun _ => 0, fun _ => 0, fun j => if j = 0 then 1 else 0⟩

theorem example_tiles : Tiles (10,10) (5,5) := by
  constructor
  · decide
  · exact ⟨⟨2,rfl⟩,⟨2,rfl⟩⟩

theorem pulse_result :
    (evolve (5,5) uniform pulse 1).now (0,0) = 1 ∧
    (evolve (5,5) uniform pulse 2).now (0,0) = 3/2 ∧
    (evolve (5,5) uniform pulse 2).now (4,0) = 1/8 ∧
    (evolve (5,5) uniform pulse 2).now (3,0) = 0 := by decide +kernel

theorem seam_receiver :
    (evolve (10,10) (uniform ∘ wrap (5,5)) (expand (5,5) pulse) 2).now (9,0) = 1/8 := by
  rw [propagation example_tiles]
  exact pulse_result.2.2.1

theorem single_source :
    ¬ ∃ g : Field, (fun i : Site => if i = (0,0) then (1:Rat) else 0) = g ∘ wrap (5,5) :=
  defect (0,0) (5,0) rfl _ (by decide)

def slots (x y : Nat) := 2*x*y

theorem state_count (x y a b : Nat) :
    slots (x*a) (y*b) = a*b*slots x y := by unfold slots; grind

theorem storage (x y : Nat) : slots (x*16) (y*16) = 256*slots x y :=
  state_count x y 16 16

theorem sparse_bound (cells tape top lower tails : Nat)
    (h : top ≤ 7*cells) (l : lower = cells) (s : tails + 1 = tape) :
    top + lower + tails ≤ 8*cells + tape - 1 := by omega

end Acoustics
