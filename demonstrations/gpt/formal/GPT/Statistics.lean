import Std

/- Decision algorithms act on the supplied observations. They do not
   assert that a trial is independent, representative or correctly timed. -/
namespace GPT.Statistics

abbrev Pair := Rat × Rat  -- variant, ordinary
def excess (x : Pair) := x.1 - x.2

theorem signed (p : Pair) :
    excess p ≤ 1/50 ↔ p.1 ≤ p.2 + 1/50 := by
  unfold excess
  grind

theorem mean_screen (s n : Rat) (h : 0 < n) :
    s / n ≤ 1/50 ↔ s ≤ (1/50)*n := by
  have := Rat.lt_div_iff (a := 1/50) (b := s) h
  grind

theorem panel (xs : List Pair) (m : Rat) (h : (xs.map excess).max? = some m) :
    m ≤ 1/50 ↔ ∀ x ∈ xs, x.1 ≤ x.2 + 1/50 := by
  obtain ⟨hm, upper⟩ := List.max?_eq_some_iff.mp h
  constructor
  · intro le x hx
    exact (signed x).mp (Rat.le_trans (upper _ (List.mem_map.mpr ⟨x,hx,rfl⟩)) le)
  · intro all
    obtain ⟨x,hx,rfl⟩ := List.mem_map.mp hm
    exact (signed x).mpr (all x hx)

abbrev Observation := Nat × Rat
def crossing (xs : List Observation) := xs.find? fun x => decide (x.2 ≤ 4)

theorem first (xs : List Observation) (x : Observation) :
    crossing xs = some x ↔
    x.2 ≤ 4 ∧ ∃ pre post, xs = pre ++ x :: post ∧ ∀ z ∈ pre, 4 < z.2 := by
  simp [crossing, List.find?_eq_some_iff_append, show ∀ a b : Rat, (¬a ≤ b) ↔ b < a by intros; grind]

theorem censor (xs : List Observation) :
    crossing xs = none ↔ ∀ z ∈ xs, 4 < z.2 := by
  simp [crossing, show ∀ a b : Rat, (¬a ≤ b) ↔ b < a by intros; grind]

theorem ratios (m c n : Rat) (hm : 0 < m) (hc : 0 < c) (hn : 0 < n) :
    (n/m)/(n/c) = c/m ∧ (m/c ≤ 1 ↔ m ≤ c) ∧ (1 ≤ c/m ↔ m ≤ c) := by
  have hn' : n/c ≠ 0 := by
    have := Rat.div_mul_cancel (a := n) (show c ≠ 0 by grind)
    intro e
    rw [e, Rat.zero_mul] at this
    grind
  have hc' : c ≠ 0 := by grind
  have e : c/m * (n/c) = n/m := by
    rw [Rat.div_def c, Rat.mul_comm c, Rat.mul_assoc, Rat.mul_comm c,
        Rat.div_mul_cancel hc', Rat.mul_comm, ← Rat.div_def]
  have h₁ := Rat.lt_div_iff (a := 1) (b := m) hc
  have h₂ := Rat.div_lt_iff (a := c) (c := 1) hm
  refine ⟨?_, by grind, by grind⟩
  conv => lhs; rw [← e, Rat.mul_div_cancel hn']

def ordered (xs : List Rat) := xs.mergeSort fun a b => decide (a ≤ b)

theorem sort (xs : List Rat) :
    (ordered xs).Perm xs ∧ (ordered xs).Pairwise (· ≤ ·) := by
  refine ⟨List.mergeSort_perm _ _, ?_⟩
  have h := List.pairwise_mergeSort (le := fun a b : Rat => decide (a ≤ b))
    (by simp; grind) (by simp; grind) xs
  simpa [ordered] using h

theorem endpoints (xs : List Rat) (len : xs.length = 20) :
    let ys := ordered xs
    ∃ (l : 5 < ys.length) (u : 14 < ys.length),
      ys[5] ∈ xs ∧ ys[14] ∈ xs ∧ ys[5] ≤ ys[14] ∧
      (∀ i (hi : i < ys.length), i < 5 → ys[i] ≤ ys[5]) ∧
      (∀ j (hj : j < ys.length), 14 < j → ys[14] ≤ ys[j]) := by
  obtain ⟨p,q⟩ := sort xs
  have h := p.length_eq
  have l : 5 < (ordered xs).length := by omega
  have u : 14 < (ordered xs).length := by omega
  have r := List.pairwise_iff_getElem.mp q
  exact ⟨l,u,p.mem_iff.mp (List.getElem_mem l),p.mem_iff.mp (List.getElem_mem u),
    r 5 14 l u (by decide),fun i hi => r i 5 hi l,fun j hj => r 14 j u hj⟩

inductive Verdict | pass | fail | inconclusive deriving DecidableEq

def timeGate (lo hi : Rat) : Verdict :=
  if hi ≤ 1 then .pass else if 1 < lo then .fail else .inconclusive
def rateGate (lo hi : Rat) : Verdict :=
  if 1 ≤ lo then .pass else if hi < 1 then .fail else .inconclusive

theorem gates (lo hi : Rat) (h : lo ≤ hi) :
    (timeGate lo hi = .pass ↔ hi ≤ 1) ∧ (timeGate lo hi = .fail ↔ 1 < lo) ∧
    (timeGate lo hi = .inconclusive ↔ lo ≤ 1 ∧ 1 < hi) ∧
    (rateGate lo hi = .pass ↔ 1 ≤ lo) ∧ (rateGate lo hi = .fail ↔ hi < 1) ∧
    (rateGate lo hi = .inconclusive ↔ lo < 1 ∧ 1 ≤ hi) := by
  unfold timeGate rateGate
  split <;> split <;> grind

theorem calibration (a b c : Rat) (hab : a ≤ b) (hbc : b ≤ c) (x : Rat) :
    b ≤ x ↔ (a ≤ x ∧ b ≤ x) ∨ (a ≤ x ∧ c ≤ x) ∨ (b ≤ x ∧ c ≤ x) := by
  grind

/-- Number of binary strings of length n with exactly k ones. -/
def ways : Nat → Nat → Nat
  | 0, 0 => 1
  | 0, _+1 => 0
  | _+1, 0 => 1
  | n+1, k+1 => ways n k + ways n (k+1)

theorem tails :
    2 * ((List.range 6).map (ways 20)).sum = 43400 ∧
    2^20 = (1048576 : Nat) ∧ 2^8 = (256 : Nat) := by decide +kernel

/-- Missing pairs, invalid trial assumptions and nonpositive
    denominators disable the decision before division or sorting. -/
def admissible (xs : List Pair) (valid : Bool) :=
  valid && decide (xs.length = 20) && xs.all (fun p => decide (0 < p.1 ∧ 0 < p.2))

theorem guard (xs : List Pair) (valid : Bool) :
    admissible xs valid ↔ valid ∧ xs.length = 20 ∧ ∀ p ∈ xs, 0 < p.1 ∧ 0 < p.2 := by
  simp [admissible, and_assoc]

end GPT.Statistics
