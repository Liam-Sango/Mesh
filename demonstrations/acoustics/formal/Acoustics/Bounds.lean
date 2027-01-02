import Acoustics.Ledger
import Acoustics.Banks

namespace Acoustics

-- LCM of *normalized* row or weighted source denominators.
def clearing : List Rat → Nat
  | [] => 1
  | a::l => Nat.lcm a.den (clearing l)

theorem clearing_pos (l : List Rat) : 0 < clearing l := by
  induction l with
  | nil => decide
  | cons a l ih => exact Nat.lcm_pos (Nat.pos_of_ne_zero a.den_nz) ih

theorem clears (l : List Rat) (a : Rat) (h : a ∈ l) : a.den ∣ clearing l := by
  induction l with
  | nil => simp at h
  | cons b l ih =>
    rcases List.mem_cons.mp h with h | h
    · subst b; exact Nat.dvd_lcm_left _ _
    · exact Nat.dvd_trans (ih h) (Nat.dvd_lcm_right _ _)

theorem scaled_integer (a : Rat) (k : Nat) (h : a.den ∣ k) :
    ∃ z : Int, (k : Rat)*a = z := by
  obtain ⟨j,rfl⟩ := h
  refine ⟨a.num*j,?_⟩
  have identity := a.num_divInt_den
  rw [Rat.divInt_eq_div, Rat.intCast_natCast] at identity
  have nz : (a.den : Rat) ≠ 0 := by simp [a.den_nz]
  have cancel : a*a.den = (a.num : Rat) := by
    conv => lhs; lhs; rw [← identity]
    exact Rat.div_mul_cancel nz
  rw [Rat.natCast_mul, Rat.intCast_mul, Rat.intCast_natCast]
  grind

theorem integer_dot (l : List (Rat × Rat))
    (h : ∀ t ∈ l, (∃ a : Int, t.1 = a) ∧ (∃ b : Int, t.2 = b)) :
    ∃ z : Int, total l (fun t => t.1*t.2) = z := by
  induction l with
  | nil => exact ⟨0,rfl⟩
  | cons t l ih =>
    simp only [List.forall_mem_cons] at h
    obtain ⟨⟨a,ha⟩,⟨b,hb⟩⟩ := h.1
    obtain ⟨z,hz⟩ := ih h.2
    refine ⟨a*b+z,?_⟩
    change t.1*t.2 + total l _ = _
    rw [ha,hb,hz,Rat.intCast_add,Rat.intCast_mul]

-- Magnitude envelope applies to each prefix too. Pairs are the signed
-- row weight and gathered operand, including the normalized drive lane.
def mag (x : Rat) := if x < 0 then -x else x

theorem mag_product (x y : Rat) : mag x*mag y = mag (x*y) := by
  have a : 0 ≤ mag x := by unfold mag; grind
  have b : 0 ≤ mag y := by unfold mag; grind
  have c := Rat.mul_nonneg a b
  have h : mag x*mag y = x*y ∨ mag x*mag y = -(x*y) := by
    unfold mag
    split <;> split <;> grind
  rcases h with h | h <;> rw [h] at c ⊢ <;> unfold mag <;> grind

theorem dot_bound (l : List (Rat × Rat)) (u : Rat)
    (h : ∀ t ∈ l, mag t.2 ≤ u) :
    mag (total l (fun t => t.1*t.2)) ≤ total l (fun t => mag t.1)*u := by
  induction l with
  | nil => simp [mag,total] <;> grind
  | cons t l ih =>
    simp only [List.forall_mem_cons] at h
    have a : 0 ≤ mag t.1 := by unfold mag; split <;> grind
    have b := Rat.mul_le_mul_of_nonneg_left h.1 a
    have c := ih h.2
    let x := total l (fun t => t.1*t.2)
    have triangle : mag (t.1*t.2+x) ≤ mag t.1*mag t.2 + mag x := by
      rw [mag_product]
      unfold mag
      grind
    change mag (t.1*t.2+x) ≤ (mag t.1 + total l (fun t => mag t.1))*u
    unfold x at *
    grind

theorem growth (a : Nat → Rat) (u r : Rat) (hr : 0 ≤ r) (initial : a 0 ≤ u)
    (step : ∀ n, a (n+1) ≤ r * a n) (n : Nat) :
    a n ≤ u*r^n := by
  induction n with
  | zero => simpa using initial
  | succ n ih =>
    have h := Rat.mul_le_mul_of_nonneg_left ih hr
    rw [Rat.pow_succ]
    have := step n
    grind

theorem layout (a b t slots bytes : Nat) :
    t*(a*b) = a*(t*b) ∧ slots*bytes*(a*b) = a*(slots*bytes*b) := by grind

theorem saving (a b t : Nat) (ha : 1 < a) (hb : 0 < b) (ht : 0 < t) :
    t*b < t*(a*b) := by
  rw [(layout a b t 1 1).1]
  have := Nat.mul_lt_mul_of_pos_right ha (Nat.mul_pos ht hb)
  simpa using this

theorem strip_peak (w rows : Nat) (taps : Nat → Nat) (h : ∀ i, taps i ≤ 6)
    (s : List Nat) (hw : s.length = w) :
    (s.map (fun i => taps i + 3)).sum ≤ 9*w ∧
    9*w+ w + rows*(w+1+2*(9*w)) = (10*w+rows*(19*w+1)) := by
  constructor
  · subst w
    induction s with
    | nil => simp
    | cons x s ih =>
      have := h x
      simp only [List.map_cons,List.sum_cons,List.length_cons]
      omega
  · grind

theorem flagship_width :
    64^8 = (2^48 : Nat) ∧ 640^6 < (2^57 : Nat) ∧
    16*160*640^5 < (2^63 : Nat) ∧ 16*16*64^7 < (2^63 : Nat) ∧
    8*64^8 < (2^63 : Nat) ∧ 64*32^9 < (2^63 : Nat) ∧
    8192*1024*8 = (64*2^20 : Nat) := by decide

end Acoustics
