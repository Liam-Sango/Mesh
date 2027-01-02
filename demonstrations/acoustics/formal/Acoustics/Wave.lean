import Std

namespace Acoustics

abbrev Site := Int × Int

def wrap (p i : Site) : Site := (i.1 % p.1, i.2 % p.2)
def move (p i d : Site) : Site := wrap p (i.1 + d.1, i.2 + d.2)

structure Tiles (n p : Site) : Prop where
  positive : 0 < p.1 ∧ 0 < p.2 ∧ 0 < n.1 ∧ 0 < n.2
  divides : p.1 ∣ n.1 ∧ p.2 ∣ n.2

variable {n p : Site}

theorem seam (h : Tiles n p) (i d : Site) :
    wrap p (move n i d) = move p (wrap p i) d := by
  simp only [move, wrap, Int.emod_emod_of_dvd _ h.divides.1,
    Int.emod_emod_of_dvd _ h.divides.2, Int.emod_add_emod]

theorem inside (h : Tiles n p) (i : Site) :
    0 ≤ (wrap p i).1 ∧ (wrap p i).1 < p.1 ∧
    0 ≤ (wrap p i).2 ∧ (wrap p i).2 < p.2 := by
  obtain ⟨hx,hy,_⟩ := h.positive
  exact ⟨Int.emod_nonneg _ (by omega), Int.emod_lt_of_pos _ hx,
         Int.emod_nonneg _ (by omega), Int.emod_lt_of_pos _ hy⟩

-- All four oriented faces count, even when two share a neighbor.
structure Cell where
  loss : Rat
  wall : Rat
  west : Rat
  east : Rat
  south : Rat
  north : Rat
  gain : Rat

abbrev Field := Site → Rat
abbrev Medium := Site → Cell

structure State where
  now : Field
  past : Field
  drive : Nat → Rat

def flux (c : Cell) (u w e s a : Rat) : Rat :=
  c.west*(w-u) + c.east*(e-u) + c.south*(s-u) + c.north*(a-u) - c.wall*u

def advance (c : Cell) (u v w e s a z : Rat) : Rat :=
  2*u - v + (flux c u w e s a - 2*c.loss*(u-v))/8 + c.gain*z

theorem balance (c : Cell) (u v w e s a z : Rat) :
    let y := advance c u v w e s a z
    (8-c.loss)*(y-2*u+v) + c.loss*(y-v) = flux c u w e s a + 8*c.gain*z := by
  simp only [advance]
  grind

def stencil (f : Cell → Rat → Rat → Rat → Rat → Rat → Rat → Rat → Rat)
    (size : Site) (m : Medium) (x : State) (i : Site) : Rat :=
  f (m i) (x.now i) (x.past i)
    (x.now (move size i (-1,0))) (x.now (move size i (1,0)))
    (x.now (move size i (0,-1))) (x.now (move size i (0,1))) (x.drive 0)

def step (size : Site) (m : Medium) (x : State) : State :=
  ⟨stencil advance size m x, x.now, fun j => x.drive (j+1)⟩

def expand (p : Site) (x : State) : State :=
  ⟨x.now ∘ wrap p, x.past ∘ wrap p, x.drive⟩

-- Verify a supplied full rectangle once, then extend periodically.
def within (n i : Site) : Prop :=
  0 ≤ i.1 ∧ i.1 < n.1 ∧ 0 ≤ i.2 ∧ i.2 < n.2

theorem entry {α : Type} (h : Tiles n p) (v : Site → α)
    (checked : ∀ i, within n i → v i = v (wrap p i)) :
    v ∘ wrap n = v ∘ wrap p := by
  funext i
  have hi : within n (wrap n i) :=
    inside (n := n) ⟨⟨h.positive.2.2.1, h.positive.2.2.2, h.positive.2.2⟩,
      Int.dvd_refl _, Int.dvd_refl _⟩ i
  change v (wrap n i) = v (wrap p i)
  rw [checked _ hi]
  simp only [wrap, Int.emod_emod_of_dvd _ h.divides.1, Int.emod_emod_of_dvd _ h.divides.2]

theorem commute (h : Tiles n p) (m : Medium) (x : State) :
    step n (m ∘ wrap p) (expand p x) = expand p (step p m x) := by
  unfold step expand
  congr 1
  funext i
  simp only [stencil, Function.comp_def, seam h]

def evolve (size : Site) (m : Medium) (x : State) : Nat → State
  | 0 => x
  | t+1 => step size m (evolve size m x t)

theorem propagation (h : Tiles n p) (m : Medium) (x : State) (t : Nat) :
    evolve n (m ∘ wrap p) (expand p x) t = expand p (evolve p m x t) := by
  induction t with
  | zero => rfl
  | succ t ih => rw [evolve, ih, commute h, evolve]

theorem observations (h : Tiles n p) (m : Medium) (x : State)
    (queries : List (Nat × Site)) :
    queries.map (fun q => (evolve n (m ∘ wrap p) (expand p x) q.1).now q.2) =
    queries.map (fun q => (evolve p m x q.1).now (wrap p q.2)) := by
  simp only [propagation h]
  rfl

theorem restart (size : Site) (m : Medium) (x : State) (t k : Nat) :
    evolve size m x (t+k) = evolve size m (evolve size m x t) k := by
  induction k with
  | zero => rfl
  | succ k ih => rw [Nat.add_succ, evolve, ih, evolve]

theorem defect (i j : Site) (same : wrap p i = wrap p j)
    (f : Field) (different : f i ≠ f j) : ¬ ∃ g : Field, f = g ∘ wrap p := by
  rintro ⟨g,rfl⟩
  exact different (congrArg g same)

end Acoustics
