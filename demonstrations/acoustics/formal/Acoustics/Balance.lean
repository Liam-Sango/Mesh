import Acoustics.Construction
import Acoustics.Ledger

namespace Acoustics

variable {d : Nat}

def outward (q : Rat) (dirs : List (Point d)) (x : Signal d) (i : Point d) :=
  total dirs (fun j => q*x.velocity i j)

def previous (s : Nat → Rat) : Nat → Rat
  | 0 => 0
  | t+1 => s t

theorem difference (s : Nat → Rat) (t : Nat) : increment s t = s t - previous s t := by
  cases t <;> simp [increment, previous] <;> grind

theorem assembled_change (n i : Point d) (dt h : Rat) (dirs : List (Point d))
    (c : Point d → Fluid d) (x : Signal d) :
    let a := buildLaw n dt h dirs c
    outward (dt/h) dirs (physicalStep n a x) i - outward (dt/h) dirs x i =
      - (links n i x.now (a i).taps - (a i).wall*x.now i) := by
  intro a
  unfold outward
  rw [← total_sub]
  have expand : ∀ j, dt/h*(physicalStep n a x).velocity i j - dt/h*x.velocity i j =
      dt/h*(((a i).velocityRow j).1 * x.now i +
            ((a i).velocityRow j).2 * x.now (shift n i j)) := by
    intro j
    simp only [physicalStep]
    grind
  simp only [expand]
  have := flux_change (n := n) (dt/h) i x.now (c i).faces (c i).rho
    (fun j => (c (shift n i j)).rho) dirs
  unfold a buildLaw assemble total
  rw [this]
  grind

def compatible (q : Rat) (dirs : List (Point d)) (a : Point d → Material d)
    (x : Signal d) : Prop :=
  ∀ i, (a i).mass*(x.now i-x.past i) =
    -outward q dirs x i - (a i).loss*(x.now i+x.past i) + previous (a i).injection x.time

def rest (d : Nat) : Signal d := ⟨fun _ => 0, fun _ => 0, fun _ _ => 0, 0⟩

theorem rest_compatible (q : Rat) (dirs : List (Point d)) (a : Point d → Material d) :
    compatible q dirs a (rest d) := by
  intro i
  simp only [rest, previous, outward, Rat.mul_zero, total_zero]
  grind

theorem staggered_run (n : Point d) (dt h : Rat) (dirs : List (Point d))
    (c : Point d → Fluid d)
    (nz : ∀ i, (buildLaw n dt h dirs c i).mass+(buildLaw n dt h dirs c i).loss ≠ 0)
    (t : Nat) :
    let a := buildLaw n dt h dirs c
    compatible (dt/h) dirs a (propagate n a (rest d) t) := by
  intro a
  induction t with
  | zero => exact rest_compatible _ _ _
  | succ t ih =>
    let x := propagate n a (rest d) t
    intro i
    change (a i).mass*((physicalStep n a x).now i-x.now i) =
      -outward (dt/h) dirs (physicalStep n a x) i -
        (a i).loss*((physicalStep n a x).now i+x.now i) + (a i).injection x.time
    apply preserve_balance _ _ _ _ _ _ _ _ _ _ (ih i) (assembled_change n i dt h dirs c x)
    rw [pressure_balance n a x i (nz i), difference]
    change (2*(a i).mass - (a i).wall)*x.now i + ((a i).loss-(a i).mass)*x.past i +
        links n i x.now (a i).taps + ((a i).injection x.time - previous (a i).injection x.time) =
      2*(a i).mass*x.now i + ((a i).loss-(a i).mass)*x.past i +
        (links n i x.now (a i).taps-(a i).wall*x.now i) +
        ((a i).injection x.time-previous (a i).injection x.time)
    grind

end Acoustics
