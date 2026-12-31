import Acoustics.Analysis
import Acoustics.Energy

namespace Acoustics

-- Finite sites and oriented bonds. A release bond ends at an auxiliary
-- vertex with pressure fixed to zero. Parallel bonds remain separate.
structure Bond where
  i : Nat
  j : Nat
  ghost : Bool
  rho : Rat
  b : Rat
  v : Rat
  w : Rat
  z : Rat

abbrev Scalar := Nat → Rat

def total {α : Type} (s : List α) (f : α → Rat) := (s.map f).sum

theorem total_add {α : Type} (s : List α) (f g : α → Rat) :
    total s (fun i => f i + g i) = total s f + total s g := by
  induction s with
  | nil => simp [total] <;> grind
  | cons a l ih => simp only [total, List.map_cons, List.sum_cons] at *; grind

theorem total_le {α : Type} (s : List α) (f g : α → Rat)
    (h : ∀ i ∈ s, f i ≤ g i) : total s f ≤ total s g := by
  induction s with
  | nil => exact Rat.le_refl
  | cons a l ih =>
    simp only [List.forall_mem_cons] at h
    have := ih h.2
    simp only [total,List.map_cons,List.sum_cons] at *
    grind

theorem total_sub {α : Type} (s : List α) (f g : α → Rat) :
    total s (fun i => f i - g i) = total s f - total s g := by
  induction s with
  | nil => simp [total] <;> grind
  | cons a l ih => simp only [total, List.map_cons, List.sum_cons] at *; grind

theorem total_zero {α : Type} (s : List α) : total s (fun _ => 0) = 0 := by
  induction s with
  | nil => rfl
  | cons a l ih => simp only [total, List.map_cons, List.sum_cons] at *; grind

theorem total_scale {α : Type} (s : List α) (r : Rat) (f : α → Rat) :
    total s (fun i => r*f i) = r*total s f := by
  induction s with
  | nil => simp [total]
  | cons a l ih => simp only [total, List.map_cons, List.sum_cons] at *; grind

def deposit (j : Nat) (a : Rat) (i : Nat) : Rat := if i = j then a else 0

theorem deposit_total (s : List Nat) (unique : s.Nodup) (f : Scalar) (j : Nat) (a : Rat) :
    total s (fun i => f i * deposit j a i) = if j ∈ s then f j * a else 0 := by
  induction s with
  | nil => simp [total]
  | cons i s ih =>
    obtain ⟨fresh,nd⟩ := List.nodup_cons.mp unique
    change f i * deposit j a i + total s _ = _
    rw [ih nd]
    by_cases e : i = j
    · subst i; simp [deposit, fresh] <;> grind
    · simp [deposit, e, Ne.symm e] <;> grind

def scatter (edges : List Bond) (l r : Bond → Rat) (i : Nat) :=
  total edges (fun e => deposit e.i (l e) i + deposit e.j (r e) i)

def insideGraph (s : List Nat) (es : List Bond) : Prop :=
  ∀ e ∈ es, e.i ∈ s ∧ e.j ∈ s

theorem incidence (s : List Nat) (es : List Bond) (unique : s.Nodup)
    (inside : insideGraph s es) (f : Scalar) (l r : Bond → Rat) :
    total s (fun i => f i * scatter es l r i) =
    total es (fun e => f e.i * l e + f e.j * r e) := by
  induction es with
  | nil =>
    have hz : ∀ i, scatter [] l r i = 0 := fun _ => rfl
    simp only [hz, Rat.mul_zero, total_zero]
    rfl
  | cons e es ih =>
    unfold insideGraph at inside
    simp only [List.forall_mem_cons] at inside
    have expand : ∀ i, f i * scatter (e::es) l r i =
        f i * deposit e.i (l e) i + f i * deposit e.j (r e) i +
          f i * scatter es l r i := by
      intro i
      simp only [scatter, total, List.map_cons, List.sum_cons]
      grind
    simp only [expand]
    rw [total_add, total_add, ih inside.2, deposit_total s unique, deposit_total s unique,
      ite_eq_left inside.1.1, ite_eq_left inside.1.2]
    rfl

-- Twice energy per unit volume. The last site equation also holds at
-- ghost endpoints with zero u, y and s after multiplication by y+u.
def stored (s : List Nat) (es : List Bond) (m u : Scalar) : Rat :=
  total s (fun i => m i * (u i)^2) + total es (fun e => e.rho * e.v * e.w)

def following (s : List Nat) (es : List Bond) (m y : Scalar) : Rat :=
  total s (fun i => m i * (y i)^2) + total es (fun e => e.rho * e.w * e.z)

theorem global_work (s : List Nat) (es : List Bond) (unique : s.Nodup)
    (inside : insideGraph s es) (m g src u y : Scalar) (q : Rat)
    (site : ∀ i ∈ s, y i + u i = 0 ∨
      m i*(y i-u i) = -scatter es (fun e => q*e.w) (fun e => -(q*e.w)) i -
        g i*(y i+u i)+src i)
    (edge : ∀ e ∈ es, e.rho*(e.w-e.v) = q*(u e.i-u e.j) ∧
      e.rho*(e.z-e.w) = q*(y e.i-y e.j)) :
    following s es m y - stored s es m u =
    total s (fun i => (y i+u i)*src i) - total s (fun i => g i*(y i+u i)^2) := by
  let l := fun e : Bond => q*e.w
  let r := fun e : Bond => -(q*e.w)
  let f := fun i => y i + u i
  have a : total s (fun i => m i*(y i)^2 - m i*(u i)^2) =
      total s (fun i => ((y i+u i)*src i - g i*(y i+u i)^2) - f i*scatter es l r i) := by
    apply congrArg List.sum
    apply List.map_congr_left
    intro i hi
    rcases site i hi with h | h
    · unfold f; grind
    · have := site_energy _ _ _ _ _ _ h
      unfold l r f
      grind
  have b : total es (fun e => e.rho*e.w*e.z - e.rho*e.v*e.w) =
      total es (fun e => f e.i*l e + f e.j*r e) := by
    apply congrArg List.sum
    apply List.map_congr_left
    intro e he
    have := edge_energy _ _ _ _ _ _ _ _ _ (edge e he).1 (edge e he).2
    unfold f l r
    grind
  rw [total_sub, total_sub, total_sub, incidence s es unique inside f l r] at a
  rw [total_sub] at b
  unfold following stored
  grind

theorem square_pos (a : Rat) : 0 ≤ a^2 := by
  by_cases h : 0 ≤ a
  · have := Rat.mul_nonneg h h; grind
  · have hh : 0 ≤ -a := by grind
    have := Rat.mul_nonneg hh hh
    grind

def charge (e : Bond) : Rat := if e.ghost then e.b else 2*e.b

def stiffness (es : List Bond) (u : Scalar) :=
  total es (fun e => e.b*(u e.i-u e.j)^2)

theorem stiffness_bound (s : List Nat) (es : List Bond) (unique : s.Nodup)
    (inside : insideGraph s es) (u m : Scalar)
    (ok : ∀ e ∈ es, 0 ≤ e.b ∧ (e.ghost → u e.j = 0))
    (stable : ∀ i ∈ s, scatter es charge charge i ≤ 4*m i) :
    stiffness es u ≤ 4 * total s (fun i => m i * (u i)^2) := by
  have h := incidence s es unique inside (fun i => (u i)^2) charge charge
  rw [← total_scale]
  refine Rat.le_trans (b := total es (fun e => (u e.i)^2*charge e+(u e.j)^2*charge e)) ?_ ?_
  · apply total_le
    intro e he
    obtain ⟨hb,hg⟩ := ok e he
    cases g : e.ghost
    · have := Rat.mul_le_mul_of_nonneg_left (face_bound (u e.i) (u e.j)) hb
      simp only [charge, g, Bool.false_eq_true, ite_false]
      grind
    · simp only [charge, g, ite_true, hg g]; grind
  · rw [← h]
    apply total_le
    intro i hi
    have := Rat.mul_le_mul_of_nonneg_left (stable i hi) (square_pos (u i))
    grind

theorem pressure_stability (s : List Nat) (es : List Bond) (unique : s.Nodup)
    (inside : insideGraph s es) (u m : Scalar)
    (ok : ∀ e ∈ es, 0 ≤ e.b ∧ (e.ghost → u e.j = 0) ∧ 0 ≤ e.rho ∧
      e.rho*(e.w-e.v)^2 = e.b*(u e.i-u e.j)^2)
    (stable : ∀ i ∈ s, scatter es charge charge i ≤ 4*m i) :
    0 ≤ stored s es m u := by
  have bound := stiffness_bound s es unique inside u m
    (fun e h => ⟨(ok e h).1, (ok e h).2.1⟩) stable
  have vel : total es (fun e => 0 - e.b*(u e.i-u e.j)^2) ≤
      total es (fun e => 4*(e.rho*e.v*e.w)) := by
    apply total_le
    intro e he
    obtain ⟨_,_,hr,h⟩ := ok e he
    have := Rat.mul_nonneg hr (square_pos (e.v+e.w))
    have := edge_storage e.rho e.v e.w
    grind
  rw [total_sub, total_zero, total_scale] at vel
  unfold stored
  unfold stiffness at bound
  grind

theorem impulse_square (q rho a v w x : Rat)
    (gain : rho*a = q) (h : w-v = a*x) : rho*(w-v)^2 = q*a*x^2 := by grind

-- AC2 uses the same incidence operator. A fixed wall is an extra bond
-- to zero, so no diagonal or boundary work is hidden in this form.
def cross (es : List Bond) (u v : Scalar) :=
  total es (fun e => e.b*(u e.i-u e.j)*(v e.i-v e.j))

def kinetic (s : List Nat) (m u v : Scalar) :=
  total s (fun i => m i*(u i-v i)^2)

def inward (u : Scalar) (e : Bond) := e.b*(u e.j-u e.i)

theorem calibration_work (s : List Nat) (es : List Bond) (unique : s.Nodup)
    (inside : insideGraph s es) (m g src v u y : Scalar)
    (site : ∀ i ∈ s, y i = v i ∨
      m i*(y i-2*u i+v i)+g i*(y i-v i) =
        scatter es (inward u) (fun e => -inward u e) i + src i) :
    kinetic s m y u + cross es y u - (kinetic s m u v + cross es u v) =
      total s (fun i => src i*(y i-v i)-g i*(y i-v i)^2) := by
  let f := fun i => y i - v i
  let l := inward u
  let r := fun e => -inward u e
  have a : total s (fun i => m i*(y i-u i)^2 - m i*(u i-v i)^2) =
      total s (fun i => (src i*(y i-v i)-g i*(y i-v i)^2)+f i*scatter es l r i) := by
    apply congrArg List.sum
    apply List.map_congr_left
    intro i hi
    unfold f l r
    rcases site i hi with h | h <;> grind
  have b : total es (fun e => e.b*(u e.i-u e.j)*(v e.i-v e.j) -
      e.b*(y e.i-y e.j)*(u e.i-u e.j)) =
      total es (fun e => f e.i*l e + f e.j*r e) := by
    apply congrArg List.sum
    apply List.map_congr_left
    intro e _
    unfold f l r inward
    grind
  rw [total_sub, total_add, incidence s es unique inside f l r] at a
  rw [total_sub] at b
  unfold kinetic cross
  grind

theorem calibration_stability (s : List Nat) (es : List Bond) (unique : s.Nodup)
    (inside : insideGraph s es) (m u v : Scalar)
    (ok : ∀ e ∈ es, 0 ≤ e.b ∧ (e.ghost → u e.j = v e.j))
    (stable : ∀ i ∈ s, scatter es charge charge i ≤ 4*m i) :
    0 ≤ kinetic s m u v + cross es u v := by
  have bound := stiffness_bound s es unique inside (fun i => u i-v i) m
    (fun e h => ⟨(ok e h).1, fun g => by rw [(ok e h).2 g]; grind⟩) stable
  have vel : total es (fun e => 0 - e.b*((u e.i-v e.i)-(u e.j-v e.j))^2) ≤
      total es (fun e => 4*(e.b*(u e.i-u e.j)*(v e.i-v e.j))) := by
    apply total_le
    intro e he
    have := Rat.mul_nonneg (ok e he).1 (square_pos ((u e.i-u e.j)+(v e.i-v e.j)))
    grind
  rw [total_sub, total_zero, total_scale] at vel
  unfold kinetic cross
  unfold stiffness at bound
  grind

theorem passive (s : List Nat) (g x : Scalar) (h : ∀ i ∈ s, 0 ≤ g i)
    (old new : Rat) (balance : new-old = 0 - total s (fun i => g i*(x i)^2)) :
    new ≤ old := by
  have hpos := total_le s (fun _ => 0) (fun i => g i*(x i)^2)
    (fun i hi => Rat.mul_nonneg (h i hi) (square_pos (x i)))
  rw [total_zero] at hpos
  grind

end Acoustics
