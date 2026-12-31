import GPT.NNBase

namespace GPT.Decoding
open GPT.NN
abbrev Byte := Fin 256

def earlier (x : V Byte) (a b : Byte) : Prop := x b < x a ∨ (x b = x a ∧ a.val ≤ b.val)
instance (x : V Byte) (a b : Byte) : Decidable (earlier x a b) := by
  unfold earlier; infer_instance

def put (x : V Byte) (i : Byte) : List Byte → List Byte
  | [] => [i]
  | j::t => if earlier x i j then i::j::t else j::put x i t

def order (x : V Byte) (s : List Byte) := s.foldl (fun l i => put x i l) []

theorem permutation (x : V Byte) (i : Byte) (s : List Byte) :
    (put x i s).Perm (i::s) := by
  induction s with
  | nil => exact .refl _
  | cons j t ih =>
    rw [put]; split
    · exact .refl _
    · exact (ih.cons _).trans (.swap ..)

theorem ordered (x : V Byte) (i : Byte) {s : List Byte} (h : s.Pairwise (earlier x)) :
    (put x i s).Pairwise (earlier x) := by
  induction s with
  | nil => simp [put]
  | cons j t ih =>
    obtain ⟨front,tail⟩ := List.pairwise_cons.mp h
    rw [put]; split
    · refine List.pairwise_cons.mpr ⟨?_,h⟩
      intro k hk
      rcases List.mem_cons.mp hk with rfl|mem
      · assumption
      · have := front k mem
        unfold earlier at *
        grind
    · refine List.pairwise_cons.mpr ⟨?_,ih tail⟩
      intro k hk
      have hmem := (permutation x i t).mem_iff.mp hk
      rcases List.mem_cons.mp hmem with rfl|mem
      · unfold earlier at *; grind
      · exact front k mem

theorem sort_ok (x : V Byte) (s : List Byte) :
    (order x s).Perm s ∧ (order x s).Pairwise (earlier x) := by
  have aux (l : List Byte) (h : l.Pairwise (earlier x)) :
      let y := s.foldl (fun t i => put x i t) l
      y.Perm (l++s) ∧ y.Pairwise (earlier x) := by
    induction s generalizing l with
    | nil => simp [h]
    | cons i t ih =>
      obtain ⟨he,hs⟩ := ih _ (ordered x i h)
      exact ⟨he.trans (((permutation x i l).append_right t).trans
        (List.perm_middle.symm)), hs⟩
  exact aux [] (by simp)

theorem top_k (x : V Byte) (s : List Byte) (k : Nat) :
    let r := order x s
    (r.take k).length = min k s.length ∧
    ∀ i ∈ r.take k, ∀ j ∈ r.drop k, earlier x i j := by
  obtain ⟨hp,hs⟩ := sort_ok x s
  have h := List.take_append_drop k (order x s)
  rw [← h] at hs
  exact ⟨by simp [hp.length_eq], (List.pairwise_append.mp hs).2.2⟩

theorem greedy (x : V Byte) (s : List Byte) {i : Byte} {t : List Byte}
    (h : order x s = i :: t) : i ∈ s ∧ ∀ j ∈ s, earlier x i j := by
  obtain ⟨hp,hs⟩ := sort_ok x s
  rw [h] at hp hs
  refine ⟨hp.mem_iff.mp (by simp),?_⟩
  intro j hj
  rcases List.mem_cons.mp (hp.mem_iff.mpr hj) with rfl|mem
  · simp [earlier]
  · exact (List.pairwise_cons.mp hs).1 _ mem

def choose (w : V Byte) (z : Rat) : Rat → List Byte → Option Byte
  | _, [] => none
  | a, i::t => if z < a + w i then some i else choose w z (a+w i) t

theorem cdf (w : V Byte) (s : List Byte) (a z : Rat)
    (lo : a ≤ z) (hi : z < a + total s w) :
    ∃ i pre post, s = pre ++ i::post ∧ choose w z a s = some i ∧
      a + total pre w ≤ z ∧ z < a + total pre w + w i := by
  induction s generalizing a with
  | nil => simp at hi; grind
  | cons i t ih =>
    rw [choose]; split
    · exact ⟨i,[],t,rfl,rfl,by simp [Rat.add_zero,lo],by simp [Rat.add_zero]; assumption⟩
    · rw [total_cons] at hi
      obtain ⟨j,l,r,eq,pick,low,high⟩ := ih (a+w i) (by grind) (by grind)
      exact ⟨j,i::l,r,by simp [eq],pick,by rw [total_cons]; grind,by rw [total_cons]; grind⟩

def next (s : Nat) := (1664525*s + 1013904223) % 4294967296
def ticket (s : Nat) : Rat := (next s : Rat) / 4294967296
def weight (m : MathOps) (x : V Byte) (i : Byte) (temp : Rat) : V Byte :=
  fun j => m.exp ((x j - x i) / temp)

theorem draw_bounds (s : Nat) : 0 ≤ ticket s ∧ ticket s < 1 := by
  unfold ticket
  have e : (next s : Rat) < 4294967296 := by
    have h : next s < 4294967296 := Nat.mod_lt _ (by decide)
    exact_mod_cast h
  have nz : (0 : Rat) < 4294967296 := by decide
  constructor
  · rw [Rat.div_def]; exact Rat.mul_nonneg (by exact_mod_cast Nat.zero_le (next s)) (Rat.le_of_lt (Rat.inv_pos.mpr nz))
  · rw [Rat.div_lt_iff nz,Rat.one_mul]
    exact e

theorem select (s : List Byte) (w : V Byte) (seed : Nat)
    (ne : s ≠ []) (pos : ∀ j ∈ s, 0 < w j) :
    ∃ i pre post, s = pre ++ i::post ∧
      choose w (ticket seed*total s w) 0 s = some i ∧
      total pre w ≤ ticket seed*total s w ∧
      ticket seed*total s w < total pre w + w i := by
  have h := total_pos ne pos
  obtain ⟨a,b⟩ := draw_bounds seed
  have lb := Rat.mul_nonneg a (Rat.le_of_lt h)
  have ub := Rat.mul_lt_mul_of_pos_right b h
  simpa only [Rat.zero_add] using cdf w s 0 _ lb (by simpa [Rat.zero_add] using ub)

def generate (m : MathOps) (x : V Byte) (s : List Byte) (k : Nat) (temp : Rat) (seed : Nat) :=
  match (order x s).take k with
  | [] => (none, seed)
  | i::l =>
    if temp < 0 then (none, seed)
    else if temp = 0 then (some i, seed)
    else
      let w := weight m x i temp
      (choose w (ticket seed*total (i::l) w) 0 (i::l), next seed)

theorem seam : choose (fun _ => 1) 1 0 [0,1] = some 1 ∧
    order (fun _ => 2) [1,0,2] = [0,1,2] ∧
    order (fun j => if j = 1 then 1+1/4503599627370496 else 1) [0,1] = [1,0] := by
  decide +kernel

end GPT.Decoding
