import Std

namespace Acoustics

-- Any number of axes. A nonperiodic exterior has no outgoing stencil
-- tap across the cut. Taking period = extent always preserves an axis.
abbrev Point (d : Nat) := Fin d → Int

variable {d : Nat} {n p : Point d}

structure Grid (n p : Point d) : Prop where
  positive : ∀ a, 0 < n a ∧ 0 < p a
  divides : ∀ a, p a ∣ n a

def project (p i : Point d) : Point d := fun a => i a % p a
def shift (n i δ : Point d) := project n (fun a => i a + δ a)

theorem grid_entry {α : Type} (h : Grid n p) (f : Point d → α)
    (check : ∀ i, (∀ a, 0 ≤ i a ∧ i a < n a) → f i = f (project p i)) :
    f ∘ project n = f ∘ project p := by
  funext i
  have inside : ∀ a, 0 ≤ project n i a ∧ project n i a < n a := by
    intro a
    have hn := (h.positive a).1
    exact ⟨Int.emod_nonneg _ (by omega), Int.emod_lt_of_pos _ hn⟩
  have id : project p (project n i) = project p i := by
    funext a
    exact Int.emod_emod_of_dvd _ (h.divides a)
  simp only [Function.comp_apply, check _ inside, id]

theorem grid_seam (h : Grid n p) (i δ : Point d) :
    project p (shift n i δ) = shift p (project p i) δ := by
  funext a
  simp only [shift, project, Int.emod_emod_of_dvd _ (h.divides a), Int.emod_add_emod]

abbrev Taps (d : Nat) := List (Point d × Rat)

def links (n i : Point d) (u : Point d → Rat) : Taps d → Rat
  | [] => 0
  | (δ,b)::rest => b * (u (shift n i δ) - u i) + links n i u rest

theorem grid_links (h : Grid n p) (i : Point d) (u : Point d → Rat) (l : Taps d) :
    links n i (u ∘ project p) l = links p (project p i) u l := by
  induction l with
  | nil => rfl
  | cons tap rest ih => simp only [links, ih, Function.comp_apply, grid_seam h]

structure Material (d : Nat) where
  mass : Rat
  loss : Rat
  wall : Rat
  taps : Taps d
  injection : Nat → Rat
  -- Velocity increments per oriented face, indexed by direction and sign.
  -- The second coefficient vanishes for a fixed-zero exterior.
  velocityRow : Point d → Rat × Rat

structure Signal (d : Nat) where
  now : Point d → Rat
  past : Point d → Rat
  velocity : Point d → Point d → Rat
  time : Nat

def increment (s : Nat → Rat) : Nat → Rat
  | 0 => s 0
  | t+1 => s (t+1) - s t

def extend (p : Point d) (x : Signal d) : Signal d :=
  ⟨x.now ∘ project p, x.past ∘ project p, x.velocity ∘ project p, x.time⟩

def physicalStep (n : Point d) (c : Point d → Material d) (x : Signal d) : Signal d where
  now i := ((2*(c i).mass - (c i).wall)*x.now i + ((c i).loss - (c i).mass)*x.past i +
      links n i x.now (c i).taps + increment (c i).injection x.time) /
      ((c i).mass + (c i).loss)
  past := x.now
  velocity i δ := x.velocity i δ + ((c i).velocityRow δ).1 * x.now i +
      ((c i).velocityRow δ).2 * x.now (shift n i δ)
  time := x.time + 1

theorem physical_commute (h : Grid n p) (c : Point d → Material d) (x : Signal d) :
    physicalStep n (c ∘ project p) (extend p x) = extend p (physicalStep p c x) := by
  simp only [physicalStep, extend, Function.comp_apply, grid_seam h, grid_links h]
  rfl

def propagate (n : Point d) (c : Point d → Material d) (x : Signal d) : Nat → Signal d
  | 0 => x
  | t+1 => physicalStep n c (propagate n c x t)

theorem physical_run (h : Grid n p) (c : Point d → Material d) (x : Signal d) (t : Nat) :
    propagate n (c ∘ project p) (extend p x) t = extend p (propagate p c x t) := by
  induction t with
  | zero => rfl
  | succ t ih => rw [propagate, ih, physical_commute h, propagate]

theorem physical_resume (c : Point d → Material d) (x : Signal d) (t k : Nat) :
    propagate n c x (t+k) = propagate n c (propagate n c x t) k := by
  induction k with
  | zero => rfl
  | succ k ih => rw [Nat.add_succ, propagate, ih, propagate]

-- A sample list can include duplicate receivers, arbitrary times and frames.
def traceAt (n : Point d) (c : Point d → Material d) (x : Signal d)
    (qs : List (Nat × Point d)) := qs.map fun q => (propagate n c x q.1).now q.2

theorem physical_observe (h : Grid n p) (c : Point d → Material d) (x : Signal d)
    (qs : List (Nat × Point d)) :
    traceAt n (c ∘ project p) (extend p x) qs =
    traceAt p c x (qs.map fun q => (q.1, project p q.2)) := by
  simp only [traceAt, List.map_map, physical_run h]
  rfl

theorem flagship_grid : Grid (d := 2) (fun _ => 16384) (fun _ => 1024) :=
  ⟨fun _ => by decide, fun _ => ⟨16,rfl⟩⟩

def roomPeriod (a : Fin 3) : Int := if a = 0 then 8 else if a = 1 then 6 else 4

theorem room_grid : Grid (fun a => roomPeriod a * (if a = 2 then 1 else 2)) roomPeriod := by
  constructor
  · intro a
    unfold roomPeriod
    repeat (first | split | decide) <;> try decide
  · intro a
    exact ⟨_,rfl⟩

theorem flagship_cost :
    1024^2 * 8 = (8388608 : Nat) ∧ 16384^2 * 8 = (2147483648 : Nat) ∧
    1024^2 * 3 * 8 = (24 * 2^20 : Nat) ∧ 16384^2 * 3 * 8 = (6 * 2^30 : Nat) ∧
    16384^2 = (256 * 1024^2 : Nat) := by decide

end Acoustics
