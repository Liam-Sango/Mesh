import Acoustics.Banks

namespace Acoustics

inductive Boundary where
  | rigid | link | release | impedance (z : Rat)
  deriving DecidableEq

structure Emitter where
  mask : Rat
  samples : List Rat
  phase : Nat
  periodic : Bool

def sample (a : Emitter) (t : Nat) : Rat :=
  a.samples[(if a.periodic then (t+a.phase)%a.samples.length else t)]?.getD 0

def inject (as : List Emitter) (t : Nat) : Rat :=
  (as.map (fun a => a.mask * sample a t)).sum

theorem silent_tail (a : Emitter) (t : Nat) (hp : a.periodic = false)
    (ht : a.samples.length ≤ t) : sample a t = 0 := by
  simp [sample, hp, List.getElem?_eq_none ht]

theorem phase_wrap (a : Emitter) (t : Nat) (hp : a.periodic = true) :
    sample a (t+a.samples.length) = sample a t := by
  simp [sample, hp, Nat.add_right_comm t a.samples.length a.phase]

theorem inject_step (as : List Emitter) (t : Nat) :
    increment (inject as) t =
      (as.map (fun a => a.mask * increment (sample a) t)).sum := by
  cases t with
  | zero => rfl
  | succ n =>
    induction as with
    | nil => simp [increment, inject] <;> grind
    | cons a l ih =>
      simp only [increment, inject, List.map_cons, List.sum_cons] at *
      grind

structure Fluid (d : Nat) where
  rho : Rat
  speed : Rat
  damping : Rat
  faces : Point d → Boundary
  sources : List Emitter

variable {d : Nat} {n p : Point d}

-- Each candidate direction has one outward velocity and one pressure
-- lane. Only a link reads its neighbor. A ghost uses the local density.
structure Contribution where
  tap : Rat
  wall : Rat
  loss : Rat
  velocity : Rat × Rat

def face (q rho other : Rat) : Boundary → Contribution
  | .link =>
    let a := q / ((rho+other)/2)
    ⟨q*a, 0, 0, a, -a⟩
  | .release => ⟨0, q*(q/rho), 0, q/rho, 0⟩
  | .rigid => ⟨0, 0, 0, 0, 0⟩
  | .impedance z => ⟨0, 0, q/(2*z), 0, 0⟩

theorem face_impulse (q rho other u v : Rat) (b : Boundary) :
    let c := face q rho other b
    q*(c.velocity.1*u+c.velocity.2*v) = c.tap*(u-v)+c.wall*u := by
  cases b <;> simp only [face] <;> grind

theorem link_impulse (q rho other u v : Rat) (h : (rho+other)/2 ≠ 0) :
    let c := face q rho other .link
    (rho+other)/2 * (c.velocity.1*u+c.velocity.2*v) = q*(u-v) := by
  have := Rat.div_mul_cancel (a := q) h
  simp only [face]
  grind

theorem ghost_impulse (q rho u : Rat) (h : rho ≠ 0) :
    rho * ((face q rho 0 .release).velocity.1*u) = q*u := by
  have := Rat.div_mul_cancel (a := q) h
  simp only [face]
  grind

def assemble (dt h : Rat) (dirs : List (Point d)) (c : Fluid d)
    (neighbor : Point d → Rat) : Material d :=
  let f := fun j => face (dt/h) c.rho (neighbor j) (c.faces j)
  ⟨1/(c.rho*c.speed^2), dt*c.damping/2 + (dirs.map (fun j => (f j).loss)).sum,
   (dirs.map (fun j => (f j).wall)).sum, dirs.map (fun j => (j,(f j).tap)),
   inject c.sources, fun j => (f j).velocity⟩

def buildLaw (n : Point d) (dt h : Rat) (dirs : List (Point d))
    (cells : Point d → Fluid d) (i : Point d) : Material d :=
  assemble dt h dirs (cells i) (fun j => (cells (shift n i j)).rho)

theorem law_projection (grid : Grid n p) (dt h : Rat) (dirs : List (Point d))
    (c : Point d → Fluid d) :
    buildLaw n dt h dirs (c ∘ project p) = buildLaw p dt h dirs c ∘ project p := by
  funext i
  simp only [buildLaw, Function.comp_apply, grid_seam grid]

theorem constructed_read (grid : Grid n p) (dt h D K : Rat) (dirs : List (Point d))
    (c : Point d → Fluid d) (x : Signal d) (t : Nat) (i : Point d)
    (hd : 0 < D) (hk : 0 < K)
    (hm : ∀ i, (buildLaw p dt h dirs c i).mass + (buildLaw p dt h dirs c i).loss ≠ 0) :
    let b := simulate p (buildLaw p dt h dirs c) D (encode K x) t
    b.current (project p i) / b.scale =
      (propagate n (buildLaw n dt h dirs (c ∘ project p)) (extend p x) t).now i := by
  rw [law_projection grid]
  exact bank_read grid _ D K hd hk hm x t i

theorem flux_change (q : Rat) (i : Point d) (u : Point d → Rat) (f : Point d → Boundary)
    (rho : Rat) (other : Point d → Rat) (dirs : List (Point d)) :
    let c := fun j => face q rho (other j) (f j)
    (dirs.map (fun j => q*((c j).velocity.1*u i + (c j).velocity.2*u (shift n i j)))).sum =
      (dirs.map (fun j => (c j).wall)).sum*u i -
      links n i u (dirs.map (fun j => (j,(c j).tap))) := by
  induction dirs with
  | nil => simp [links] <;> grind
  | cons j ds ih =>
    simp only [List.map_cons, List.sum_cons, links] at *
    rw [face_impulse]
    grind

theorem preserve_balance (m g y u v outgoing old change s last : Rat)
    (prev : m*(u-v) = -old - g*(u+v) + last)
    (impulse : outgoing - old = -change)
    (cur : (m+g)*y = 2*m*u + (g-m)*v + change + (s-last)) :
    m*(y-u) = -outgoing - g*(y+u) + s := by grind

def aperture (x pitch width : Nat) : Prop :=
  (pitch-width)/2 ≤ x%pitch ∧ x%pitch < (pitch-width)/2 + width

theorem slit_repeats (x pitch width period : Nat) (h : pitch ∣ period) :
    aperture (x%period) pitch width ↔ aperture x pitch width := by
  simp only [aperture, Nat.mod_mod_of_dvd _ h]

theorem edit_conflict {α : Type} (i j : Point d) (same : project p i = project p j)
    (f : Point d → α) (different : f i ≠ f j) : ¬ ∃ g, f = g ∘ project p := by
  rintro ⟨g,rfl⟩
  exact different (congrArg g same)

theorem edited_slit : aperture 1 4 2 ∧ ¬ aperture 0 4 2 ∧
    (face (1/2) 1 3 .link).tap = 1/8 ∧
    (face (1/2) 1 3 .release).wall = 1/4 ∧
    (face (1/2) 1 3 (.impedance 1)).loss = 1/4 ∧
    (face (1/2) 1 3 .rigid).tap = 0 := by
  unfold aperture
  decide +kernel

end Acoustics
