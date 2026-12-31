import Volume.Field

namespace Volume

variable {I X Y Z : Type}

/-- A row of a nonnegative smoothing pass may lose weight at a zero boundary. -/
def Smooth (r : Row I) : Prop :=
  (∀ p ∈ r, 0 ≤ p.2) ∧ dot (fun _ => 1) r ≤ 1

theorem dot_mono (r : Row I) (h : ∀ p ∈ r, 0 ≤ p.2) (u v : I → Rat)
    (le : ∀ i, u i ≤ v i) : dot u r ≤ dot v r := by
  induction r with
  | nil => exact Rat.le_refl
  | cons p r ih =>
    obtain ⟨i,w⟩ := p
    have hw : 0 ≤ w := h _ (by simp : (i,w) ∈ (i,w)::r)
    have rest := ih (fun p hp => h p (List.mem_cons_of_mem _ hp))
    exact Rat.le_trans (Rat.add_le_add_right.mpr (Rat.mul_le_mul_of_nonneg_left (le i) hw))
      (Rat.add_le_add_left.mpr rest)

def Safe (a m : Rat) := 0 ≤ a ∧ a ≤ m

theorem smooth_row (r : Row I) (h : Smooth r) (v : I → Rat)
    (m : Rat) (hm : 0 ≤ m) (hv : ∀ i, Safe (v i) m) : Safe (dot v r) m := by
  have lo := dot_mono r h.1 (fun _ => 0) v (fun i => (hv i).1)
  rw [dot_zero] at lo
  have hi := dot_mono r h.1 v (fun _ => 1 * m)
    (fun i => by rw [Rat.one_mul]; exact (hv i).2)
  rw [dot_right] at hi
  have last := Rat.mul_le_mul_of_nonneg_right h.2 hm
  rw [Rat.one_mul] at last
  exact ⟨lo, Rat.le_trans hi last⟩

def Diffusive (s : Step X Y Z) : Prop :=
  (∀ i, Smooth (s.x i)) ∧ (∀ j, Smooth (s.y j)) ∧ (∀ k, Smooth (s.z k))

theorem maximum_principle (ss : List (Step X Y Z)) (r : CP X Y Z)
    (m : Rat) (hm : 0 ≤ m) (hs : ∀ s ∈ ss, Diffusive s)
    (hr : ∀ i j k, Safe (decode r i j k) m) :
    ∀ i j k, Safe (decode (evolve ss r) i j k) m := by
  induction ss generalizing r with
  | nil => exact hr
  | cons s ss ih =>
    have h := hs s (by simp)
    apply ih (applyCP s r) (fun t ht => hs t (List.mem_cons_of_mem _ ht))
    rw [step_correct]
    intro i j k
    exact smooth_row _ (h.1 i) _ m hm fun a =>
      smooth_row _ (h.2.1 j) _ m hm fun b =>
        smooth_row _ (h.2.2 k) _ m hm (hr a b)

/-- One allocation of coefficients per term. Arbitrary precision limbs,
routing metadata, scratch and observations are outside this word model. -/
def perTerm (width : Nat) : CP X Y Z → Nat
  | [] => 0
  | _ :: rest => width + perTerm width rest

theorem count (width : Nat) (r : CP X Y Z) :
    perTerm width r = r.length * width := by
  induction r with
  | nil => simp [perTerm]
  | cons a r ih => simp only [perTerm, ih, List.length_cons, Nat.succ_mul, Nat.add_comm width]

variable {a b c : Nat}
abbrev Grid (a b c : Nat) := CP (Fin a) (Fin b) (Fin c)
abbrev Pass (a b c : Nat) := Step (Fin a) (Fin b) (Fin c)

theorem coefficients (ss : List (Pass a b c)) (r : Grid a b c) :
    perTerm (a+b+c) (evolve ss r) = r.length * (a+b+c) := by
  rw [count, rank_bound]

/-- Two adjacent complete coefficient banks in a serial pass. -/
theorem banks (ss : List (Pass a b c)) (s : Pass a b c) (r : Grid a b c) :
    perTerm (a+b+c) (evolve ss r) + perTerm (a+b+c) (applyCP s (evolve ss r)) =
    2 * (r.length * (a+b+c)) := by
  rw [coefficients, count, applyCP, List.length_map, rank_bound, Nat.two_mul]

/-- Padded tap slots in the model with kx, ky, kz fixed for all passes. -/
def visits (w : Nat) (r : Grid a b c) : List (Pass a b c) → Nat
  | [] => 0
  | s :: ss => perTerm w r + visits w (applyCP s r) ss

theorem schedule (kx ky kz : Nat) (ss : List (Pass a b c)) (r : Grid a b c) :
    visits (a*kx+b*ky+c*kz) r ss =
      ss.length * (r.length * (a*kx+b*ky+c*kz)) := by
  induction ss generalizing r with
  | nil => simp [visits]
  | cons s ss ih =>
    simp only [visits, count, ih, applyCP, List.length_map, List.length_cons, Nat.succ_mul]
    exact Nat.add_comm _ _

theorem repeat_sum (is : List I) (n : Nat) : (is.map (fun _ => n)).sum = is.length * n := by
  induction is with
  | nil => simp
  | cons i is ih => simp only [List.map_cons, List.sum_cons, ih, List.length_cons, Nat.succ_mul]; exact Nat.add_comm _ _

theorem dense_slots (a b c : Nat) :
    ((List.finRange a).flatMap fun _ => (List.finRange b).flatMap fun _ =>
      List.finRange c).length = a*b*c := by
  simp [List.length_flatMap, repeat_sum, Nat.mul_assoc]

/-- A full observation streams one scalar for each coordinate, even if
    the stored term list is short. The last coordinate varies fastest. -/
def coordinates (a b c : Nat) :=
  (List.finRange a).flatMap fun i => (List.finRange b).flatMap fun j =>
    (List.finRange c).map fun k => (i,j,k)

theorem full_output (ss : List (Pass a b c)) (r : Grid a b c) :
    let points := coordinates a b c
    let values := points.map (fun p => compact (pick p.1) (pick p.2.1) (pick p.2.2) (evolve ss r))
    values = points.map (fun p => conventional ss (decode r) p.1 p.2.1 p.2.2) ∧
    values.length = a*b*c := by
  exact ⟨tile ss r _, by simp [coordinates, List.length_flatMap, repeat_sum, Nat.mul_assoc]⟩

theorem payload_example :
    2048 * 2048 * 2048 * 8 = 64 * 1024^3 ∧
    3 * (2048 + 2048 + 2048) * 8 = 144 * 1024 ∧
    2048^3 * 9 = 4194304 * (3 * (2048 + 2048 + 2048)) := by decide

end Volume
