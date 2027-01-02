import Acoustics.Balance
import Acoustics.Bounds
import Acoustics.Certificate

namespace Acoustics

-- M09. Build one finite list over the representative sites. An emitter
-- contributes every reduced weighted sample, before phase or summation.
def weightedTable (m : Rat) (as : List Emitter) : List Rat :=
  as.flatMap fun a => a.samples.map fun x => a.mask*x/m

theorem clearing_least (l : List Rat) (k : Nat) (h : ∀ x ∈ l, x.den ∣ k) :
    clearing l ∣ k := by
  induction l with
  | nil => simp [clearing]
  | cons a l ih =>
    simp only [List.forall_mem_cons] at h
    exact Nat.lcm_dvd h.1 (ih h.2)

theorem sample_member (a : Emitter) (t : Nat) :
    sample a t = 0 ∨ sample a t ∈ a.samples := by
  unfold sample
  cases e : a.samples[(if a.periodic then (t+a.phase)%a.samples.length else t)]? with
  | none => exact Or.inl rfl
  | some x => exact Or.inr (List.mem_of_getElem? e)

theorem weighted_integer (m : Rat) (as : List Emitter) (t k : Nat)
    (h : ∀ x ∈ weightedTable m as, x.den ∣ k) :
    ∃ z : Int, (k : Rat)*(inject as t/m) = z := by
  induction as with
  | nil => exact ⟨0, by simp [inject, Rat.div_def]⟩
  | cons a l ih =>
    have first : ∃ z : Int, (k : Rat)*(a.mask*sample a t/m) = z := by
      rcases sample_member a t with hz | hx
      · exact ⟨0, by simp [hz, Rat.div_def]⟩
      · apply scaled_integer
        exact h _ (List.mem_flatMap.mpr ⟨a, by simp, List.mem_map.mpr ⟨_,hx,rfl⟩⟩)
    obtain ⟨x,hx⟩ := first
    obtain ⟨y,hy⟩ := ih (fun z hz => h z (by simp [weightedTable] at hz ⊢; grind))
    refine ⟨x+y,?_⟩
    change (k : Rat)*((a.mask*sample a t + inject l t)/m) = _
    rw [Rat.intCast_add, ← hx, ← hy]
    simp only [Rat.div_def]
    grind

-- K clears every injection difference at every later scale, including
-- silence before time zero. No joint period is needed.
theorem drive_integer (m : Rat) (as : List Emitter) (tables : List Rat)
    (all : ∀ x ∈ weightedTable m as, x ∈ tables) (D t : Nat) :
    ∃ z : Int, denominator D (clearing tables) t * (increment (inject as) t/m) = z := by
  let K := clearing tables
  have factor (n : Nat) : denominator D K n = ((K*D^n : Nat) : Rat) := by
    induction n with
    | zero => simp [denominator]
    | succ n ih =>
      rw [denominator, ih, Nat.pow_succ, Rat.natCast_mul, Rat.natCast_mul, Rat.natCast_mul]
      grind
  have step (n : Nat) := weighted_integer m as n (K*D^t) fun x hx =>
    Nat.dvd_trans (clears tables x (all x hx)) (Nat.dvd_mul_right K _)
  rw [factor]
  obtain ⟨x,hx⟩ := step t
  cases t with
  | zero => exact ⟨x,hx⟩
  | succ t =>
    obtain ⟨y,hy⟩ := step t
    refine ⟨x-y,?_⟩
    rw [increment, Rat.intCast_sub, ← hx, ← hy]
    simp only [Rat.div_def]
    grind

-- Tie the actual drive lane of the simulated bank at time t to that
-- construction. At the same boundary decode the requested full pressure.
theorem cleared_read {d : Nat} {n p : Point d} (g : Grid n p) (dt h : Rat)
    (dirs : List (Point d)) (c : Point d → Fluid d) (tables : List Rat)
    (D t : Nat) (hd : 0 < D) (i : Point d)
    (hm : ∀ j, (buildLaw p dt h dirs c j).mass + (buildLaw p dt h dirs c j).loss ≠ 0)
    (cover : ∀ j, let a := buildLaw p dt h dirs c j
      ∀ x ∈ weightedTable (a.mass+a.loss) (c j).sources, x ∈ tables) :
    let law := buildLaw p dt h dirs c
    let b := simulate p law D (encode (clearing tables) (rest d)) t
    let a := law (project p i)
    (∃ z : Int, b.scale * (increment a.injection b.time/(a.mass+a.loss)) = z) ∧
      b.current (project p i) / b.scale =
        (propagate n (buildLaw n dt h dirs (c ∘ project p)) (extend p (rest d)) t).now i := by
  intro law b a
  constructor
  · have clock (r : Nat) : (propagate p law (rest d) r).time = r := by
      induction r with
      | zero => rfl
      | succ r ih => simp only [propagate, physicalStep, ih]
    unfold b
    rw [bank_run p law _ _ hm]
    simp only [encode, clock]
    exact drive_integer _ _ _ (cover (project p i)) D t
  · exact constructed_read g dt h _ _ dirs c (rest d) t i
      (Rat.natCast_pos.mpr hd) (Rat.natCast_pos.mpr (clearing_pos tables)) hm

-- M11 consumes the actual decoded bank pressures and the unweighted
-- samples, one interval earlier. Both evaluations use the same root.
theorem cleared_window {d : Nat} {n p : Point d} (g : Grid n p) (dt h : Rat)
    (dirs : List (Point d)) (c : Point d → Fluid d) (tables : List Rat)
    (D : Nat) (hd : 0 < D) (i : Point d)
    (hm : ∀ j, (buildLaw p dt h dirs c j).mass + (buildLaw p dt h dirs c j).loss ≠ 0)
    (cover : ∀ j, let a := buildLaw p dt h dirs c j
      ∀ x ∈ weightedTable (a.mass+a.loss) (c j).sources, x ∈ tables)
    (src : Emitter) (start half k : Nat) (hh : 0 < half)
    {R : Type} [Lean.Grind.Field R] (a : CoeffMap R) (z : R) (root : z^half = -1) :
    let b := simulate p (buildLaw p dt h dirs c) D (encode (clearing tables) (rest d))
    let y := fun r => (b (start+1+r)).current (project p i) / (b (start+1+r)).scale
    let full := propagate n (buildLaw n dt h dirs (c ∘ project p)) (extend p (rest d))
    value a z (arrayOf half (bin half k y)) =
      powerSum a z ((List.range (2*half)).map fun r => (k*r,(full (start+1+r)).now i)) ∧
    value a z (arrayOf half (inputBin src (start+1) half k)) =
      powerSum a z ((List.range (2*half)).map fun r => (k*r,sample src (start+r))) := by
  intro b y full
  have readings : y = fun r => (full (start+1+r)).now i := by
    funext r
    exact (cleared_read g dt h dirs c tables D _ hd i hm cover).2
  rw [readings]
  exact ⟨root_dft a z half k hh root _,root_dft a z half k hh root _⟩

def slitTone (x : Rat) : List Emitter := [⟨1/2,[0],0,false⟩, ⟨1/4,[0,x,0,-x],1,true⟩]

theorem weighted_examples :
    clearing (weightedTable (5/4) (slitTone 5)) = 1 ∧
    clearing (weightedTable (5/4) (slitTone (1/3))) = 15 ∧
    increment (inject (slitTone (1/3))) 0 / (5/4) = 1/15 ∧
    increment (inject (slitTone (1/3))) 2 / (5/4) = -1/15 := by decide +kernel

end Acoustics
