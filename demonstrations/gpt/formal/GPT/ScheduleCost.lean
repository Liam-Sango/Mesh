import GPT.Accounting

namespace GPT.ScheduleCost
open GPT.Tensor GPT.Accounting

/-- Count nominal scalar multiplications. The enclosure and transfer
    overheads do not appear in these counts. Both paths use one term
    loop per weight pair. Saved intermediates avoid the first matmul
    of each reverse pass. -/
def freshBack (r : Nat) := repeatCost (upReverse 8 12 16 24 + downReverse 16 24 8 12) r
def retainedBack (r : Nat) := 2 * hostBoth r

theorem maps (r : Nat) :
    freshBack r = 26880*r ∧ retainedBack r = 21504*r ∧
    meshBoth r + freshBack r = 46080*r ∧
    hostBoth r + retainedBack r = 32256*r ∧
    (hostBoth r + retainedBack r)*10 = (meshBoth r + freshBack r)*7 ∧
    (hostBoth r < denseBoth ↔ r ≤ 6) := by
  have h := crossover r
  have h₁ : freshBack r = 26880*r := by
    rw [freshBack, repeated, Nat.mul_comm]
    rfl
  unfold retainedBack
  omega

theorem rank_two :
    meshBoth 2 = 38400 ∧ hostBoth 2 = 21504 ∧ freshBack 2 = 53760 ∧
    retainedBack 2 = 43008 ∧ 46080*2-32256*2 = (27648 : Nat) := by
  have := maps 2
  have := crossover 2
  omega

/-- One key transform replaces two. No reverse recomputation of the
    four dot products. Keep the same number of product-scan visits. -/
def separate (t : Nat) :=
  work (edges t) t (2*localSlots 4 16) (meshDot 4 16).1 + pullKeys 4 16 (edges t) t
def scheduled (t : Nat) :=
  work (edges t) t (localSlots 4 16) (meshDot 4 16).1 +
  work (edges t) t (2*localSlots 4 16) (2*4*16+4*4)

theorem attention (t : Nat) :
    separate t = 4096*t+276*edges t ∧ scheduled t = 3072*t+212*edges t ∧
    separate t = scheduled t + 1024*t + 64*edges t := by
  simp only [separate,scheduled,work,repeated,localSlots,meshDot,pullKeys,pullPair]
  omega

def offset (t s : Nat) := t*(t+1)/2+s

theorem packed (s t : Nat) (h : s ≤ t) :
    edges t ≤ offset t s ∧ offset t s < edges (t+1) ∧ offset t t + 1 = edges (t+1) := by
  have h₁ := triangle t
  rw [offset,offset,edges]
  omega

theorem unique (s t u v : Nat) (h : s ≤ t) (k : u ≤ v)
    (e : offset t s = offset v u) : t = v ∧ s = u := by
  have mono : ∀ a b, a ≤ b → edges a ≤ edges b := by
    intro a b ab
    induction b with
    | zero =>
      have : a=0 := by omega
      simp [this]
    | succ b ih =>
      by_cases hh : a = b+1
      · exact Nat.le_of_eq (congrArg edges hh)
      · have := ih (by omega)
        rw [show edges (b+1) = edges b + (b+1) from rfl]
        omega
  have ht := packed s t h
  have hv := packed u v k
  have eq : t=v := by
    by_cases lt : t<v
    · have := mono (t+1) v lt; omega
    by_cases gt : v<t
    · have := mono (v+1) t gt; omega
    omega
  subst v
  unfold offset at e
  omega

/-- Calls exclude imports, exports, validation and host functions. One
    result per rectangular map and one per causal row. -/
theorem calls (t : Nat) :
    (2+384+96)*t = 241*(2*t) ∧
    2*(t+edges t) = t*(t+3) ∧ 2*(t+edges t-t) = t*(t+1) := by
  have h := triangle t
  simp only [Nat.mul_add, Nat.mul_one] at h ⊢
  omega

theorem storage (r t : Nat) :
    repeatCost (2*192*r) t = 384*r*t ∧
    2*repeatCost 4 (edges t) = 4*(t*(t+1)) ∧
    repeatCost 64 (edges t) + 64*t = repeatCost 64 (edges t + t) := by
  have := triangle t
  simp only [repeated]
  grind

theorem limits :
    edges 256 = 32896 ∧ scheduled 256 = 7760384 ∧
    24*(256+1)*64 = (394752 : Nat) ∧ 24*(8*192+384) = (46080 : Nat) ∧
    8*4*32896 = (1052672 : Nat) ∧ 8*384*8*256 = (6291456 : Nat) := by
  have h : edges 256 = 32896 := by have := triangle 256; omega
  rw [(attention 256).2.1,h]
  decide

/-- Include replay as two mathematical products per original triple.
    Each up cell has 96 input positions, each down cell has 384. -/
def replayWork (r u d : Nat) := 2*r*(96*u+384*d)

theorem refinement (r u d : Nat) :
    replayWork r u d ≤ 768*r*(u+d) := by
  rw [replayWork, Nat.mul_assoc 2 r, Nat.mul_assoc 768 r,
      Nat.mul_left_comm 2 r, Nat.mul_left_comm 768 r]
  apply Nat.mul_le_mul_left
  omega

theorem full_pair :
    separate 256 = 10127872 ∧ separate 256 - scheduled 256 = 2367488 ∧
    (meshBoth 2 + freshBack 2)*256 = 23592960 ∧
    (hostBoth 2 + retainedBack 2)*256 = 16515072 ∧
    replayWork 2 1 0 = 384 ∧
    2*256*(384+96)*8+8 = (1966088 : Nat) := by
  rw [(attention 256).1,(attention 256).2.1,limits.1,
    (maps 2).2.2.1,(maps 2).2.2.2.1]
  decide

/-- E10's explicit feature comparator builds the reverse tape in
    binary64 and independently recomputes the keys at wider precision.
    Each lifted coordinate takes three products on each side. -/
def wideForward (t : Nat) :=
  work (edges t) t (2*localSlots 4 16 + 2*3*width 4 16) (width 4 16)
def widePair (t : Nat) := wideForward t + pullKeys 4 16 (edges t) t

def directMaps (r : Nat) := (r+1)*denseBoth
def directPair (t r : Nat) := (directMaps r + freshBack r)*t

theorem conventional (t r : Nat) :
    wideForward t = (2048+6*65536)*t + 65536*edges t ∧
    widePair t = (4096+6*65536)*t + (65536+208)*edges t ∧
    directMaps r = (r+1)*73728 ∧
    directPair t r = ((r+1)*73728 + 26880*r)*t := by
  rw [directPair,directMaps,(maps r).1,(crossover r).1,widePair,wideForward,work,
    (shapes 4 16).2.1,show width 4 16 = 65536 by decide,repeated,repeated,(reverse_counts ..).2]
  omega

/-- Charge up to four corner products in addition to every nominal
    forward product, plus two scaling checks per stored score. -/
def guardedAttention (t : Nat) :=
  scheduled t + 4*work (edges t) t (localSlots 4 16) (meshDot 4 16).1 + 2*edges t

/-- The grid scan tests at most 416r+384 inputs with two products
    each. The integer branch uses three scales by eight per operand as written
    and two products per triple. The wider branch uses only two.
    Bound both with the larger down-map dimension. -/
def guardedMaps (t r replays : Nat) :=
  (5*hostBoth r + retainedBack r + 2*(384+96))*t +
  replays*(2*(416*r+384) + 11*r*384)

theorem conventional_full :
    wideForward 256 = 2257059840 ∧ widePair 256 = 2264426496 ∧
    directMaps 2 * 256 = 56623104 ∧ directPair 256 2 = 70385664 ∧
    (denseBoth + freshBack 2)*256 = 32636928 := by
  rw [(conventional 256 2).1,(conventional 256 2).2.1,(conventional 256 2).2.2.1,
    (conventional 256 2).2.2.2,limits.1,(crossover 2).1,(maps 2).1]
  decide

theorem guarded (n : Nat) (h : n ≤ 3) :
    guardedAttention 256 = 17822464 ∧
    120*guardedAttention 256 < width 4 16 * edges 256 ∧
    guardedMaps 256 2 n ≤ 38813568 ∧
    guardedMaps 256 2 n < directPair 256 2 ∧
    (denseBoth + freshBack 2)*256 < guardedMaps 256 2 0 := by
  have att : guardedAttention 256 = 17822464 := by
    rw [guardedAttention,limits.2.1,score_boundary.2.1,limits.1]
  rw [att,limits.1,show width 4 16 = 65536 by decide,conventional_full.2.2.2.1,
      conventional_full.2.2.2.2]
  simp only [guardedMaps,(crossover 2).2.1,(maps 2).2.1]
  refine ⟨trivial,by decide,?_,?_,by decide⟩ <;> omega

end GPT.ScheduleCost
