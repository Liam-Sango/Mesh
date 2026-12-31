import Std

/-! Finite contractions, transposition, local scalar differentials and a
compositional reverse interpreter. No global analytic laws on ℚ are assumed. -/
namespace GPT.NN

abbrev V (ι : Type) := ι → Rat
variable {ι κ τ ρ : Type}

structure MathOps where
  exp : Rat → Rat
  log : Rat → Rat
  tanh : Rat → Rat
  sqrt : Rat → Rat

def total (s : List ι) (x : V ι) := (s.map x).sum
def add (x y : V ι) : V ι := fun i => x i + y i
def smul (a : Rat) (x : V ι) : V ι := fun i => a * x i
def dot (s : List ι) (x y : V ι) := total s (fun i => x i * y i)
def mat (s : List ι) (W : κ → V ι) (x : V ι) : V κ := fun j => dot s (W j) x
def mix (visible : List τ) (p : V τ) (v : τ → V ι) : V ι :=
  fun i => total visible (fun t => p t * v t i)
def transpose (W : κ → V ι) : ι → V κ := fun i j => W j i
def outer (g : V κ) (x : V ι) : κ → V ι := fun j i => g j * x i
def vsum (s : List ι) (f : ι → V κ) : V κ := fun j => total s (fun i => f i j)
def hot [DecidableEq ι] (j : ι) : V ι := fun i => if j = i then 1 else 0

@[simp] theorem total_nil (f : V ι) : total [] f = 0 := rfl
theorem total_cons (i : ι) (s : List ι) (f : V ι) :
    total (i::s) f = f i + total s f := by simp [total]
theorem total_eq {s : List ι} {x y : V ι} (h : ∀ i ∈ s, x i = y i) :
    total s x = total s y := by rw [total, total, List.map_congr_left h]
theorem total_add (s : List ι) (x y : V ι) :
    total s (fun i => x i + y i) = total s x + total s y := by
  induction s with
  | nil => simp [Rat.add_zero]
  | cons i s ih => rw [total_cons, ih, total_cons, total_cons]; grind
theorem total_sub (s : List ι) (x y : V ι) :
    total s (fun i => x i - y i) = total s x - total s y := by
  induction s with
  | nil => simp [Rat.sub_self]
  | cons i s ih => rw [total_cons, ih, total_cons, total_cons]; grind
theorem total_left (s : List ι) (a : Rat) (x : V ι) :
    total s (fun i => a * x i) = a * total s x := by
  induction s with
  | nil => simp
  | cons i s ih => rw [total_cons, ih, total_cons, Rat.mul_add]
theorem total_right (s : List ι) (x : V ι) (a : Rat) :
    total s (fun i => x i * a) = total s x * a := by
  induction s with
  | nil => simp
  | cons i s ih => rw [total_cons, ih, total_cons, Rat.add_mul]
theorem total_const (s : List ι) (a : Rat) :
    total s (fun _ => a) = s.length * a := by
  induction s with
  | nil => simp
  | cons i s ih => rw [total_cons, ih, List.length_cons, Rat.natCast_add]; simp; grind
theorem exchange (s : List ι) (t : List κ) (f : ι → V κ) :
    total s (fun i => total t (f i)) = total t (fun j => total s (fun i => f i j)) := by
  induction s with
  | nil => simp [total_const]
  | cons i s ih => simp only [total_cons, ih, total_add]
theorem total_nonneg {s : List ι} {f : V ι} (h : ∀ i ∈ s, 0 ≤ f i) :
    0 ≤ total s f := by
  induction s with
  | nil => exact Rat.le_refl
  | cons i s ih =>
    rw [total_cons]
    exact Rat.add_nonneg (h i (by simp)) (ih (fun j hj => h j (by simp [hj])))
theorem total_pos {s : List ι} {f : V ι} (hs : s ≠ []) (h : ∀ i ∈ s, 0 < f i) :
    0 < total s f := by
  cases s with
  | nil => contradiction
  | cons i s =>
    rw [total_cons]
    have h₀ := h i (by simp)
    have h₁ : 0 ≤ total s f :=
      total_nonneg (fun j hj => Rat.le_of_lt (h j (by simp [hj])))
    grind
theorem width_pos {s : List ι} (hs : s ≠ []) : (0 : Rat) < s.length :=
  Rat.natCast_pos.mpr (List.length_pos_iff.mpr hs)
theorem nz {a : Rat} (h : 0 < a) : a ≠ 0 := (Rat.lt_iff_le_and_ne.mp h).2.symm
theorem square_nonneg (x : Rat) : 0 ≤ x * x := by
  rcases (Rat.le_total : 0 ≤ x ∨ x ≤ 0) with h|h
  · exact Rat.mul_nonneg h h
  · have : 0 ≤ -x := by grind
    have q := Rat.mul_nonneg this this
    rw [Rat.neg_mul, Rat.mul_neg, Rat.neg_neg] at q
    exact q

theorem dot_add (s : List ι) (x y d : V ι) :
    dot s (add x y) d = dot s x d + dot s y d := by
  simp only [dot, add, Rat.add_mul, total_add]
theorem dot_smul (s : List ι) (a : Rat) (x d : V ι) :
    dot s (smul a x) d = a * dot s x d := by
  simp only [dot, smul, Rat.mul_assoc, total_left]
theorem dot_vsum (s : List ι) (t : List κ) (x : κ → V ι) (d : V ι) :
    dot s (vsum t x) d = total t (fun j => dot s (x j) d) := by
  simp only [dot, vsum, ← total_right]
  exact exchange s t (fun i j => x j i * d i)
theorem dot_hot [DecidableEq ι] {s : List ι} {i : ι} (nd : s.Nodup)
    (hi : i ∈ s) (d : V ι) : dot s (hot i) d = d i := by
  unfold dot
  induction s with
  | nil => contradiction
  | cons j s ih =>
    obtain ⟨hj, ns⟩ := List.nodup_cons.mp nd
    rw [total_cons]
    by_cases e : i = j
    · subst i
      have z : total s (fun k => hot j k * d k) = total s (fun _ => 0) := by
        apply total_eq; intro k hk
        have : j ≠ k := fun h => hj (h.symm ▸ hk)
        simp [hot, this]
      rw [z, total_const]
      simp [hot, Rat.add_zero]
    · rw [ih ns ((List.mem_cons.mp hi).resolve_left e)]
      simp [hot, e, Rat.zero_add]

/-- Dense transpose applied to an arbitrary output seed. -/
theorem mat_adj (s : List ι) (t : List κ) (W : κ → V ι) (g : V κ) (d : V ι) :
    dot t g (mat s W d) = dot s (mat t (transpose W) g) d := by
  unfold dot mat transpose
  simp only [dot, ← total_left, ← total_right]
  rw [exchange t s (fun j i => g j * (W j i * d i))]
  apply total_eq; intro i _
  apply total_eq; intro j _
  grind

/-- Both arguments vary. Matrix entries are independent here. A tied table
uses the *same* direction a second time and adds its pulls. -/
theorem dense_adj (s : List ι) (t : List κ) (W dW : κ → V ι) (x dx : V ι) (g : V κ) :
    dot t g (add (mat s dW x) (mat s W dx)) =
      total t (fun j => dot s (outer g x j) (dW j)) +
        dot s (mat t (transpose W) g) dx := by
  rw [← mat_adj]
  simp only [dot, add, Rat.mul_add, total_add, mat, outer, ← total_left]
  congr 1
  apply total_eq; intro j _
  apply total_eq; intro i _
  grind

def scatter [DecidableEq κ] (steps : List τ) (idx : τ → κ) (seed : τ → V ι) : κ → V ι :=
  fun j i => total steps (fun t => hot (idx t) j * seed t i)

theorem gather_adj [DecidableEq κ] {rows : List κ} (s : List ι) (steps : List τ)
    (idx : τ → κ) (nd : rows.Nodup) (valid : ∀ t ∈ steps, idx t ∈ rows)
    (seed : τ → V ι) (dW : κ → V ι) :
    total steps (fun t => dot s (seed t) (dW (idx t))) =
      total rows (fun j => dot s (scatter steps idx seed j) (dW j)) := by
  have h : ∀ j, dot s (scatter steps idx seed j) (dW j) =
      total steps (fun t => hot (idx t) j * dot s (seed t) (dW j)) := by
    intro j
    change dot s (vsum steps (fun t => smul (hot (idx t) j) (seed t))) (dW j) = _
    simp only [dot_vsum, dot_smul]
  simp only [h]
  rw [exchange rows steps (fun j t => hot (idx t) j * dot s (seed t) (dW j))]
  apply total_eq; intro t ht
  exact (dot_hot nd (valid t ht) (fun j => dot s (seed t) (dW j))).symm

/-- First-order scalar semantics. The caller supplies primitive values at
the evaluation point. Validity guards cover the domains of log and sqrt. -/
structure J where
  x : Rat
  d : Rat

namespace J
def const (x : Rat) : J := ⟨x, 0⟩
def plus (a b : J) : J := ⟨a.x + b.x, a.d + b.d⟩
def minus (a b : J) : J := ⟨a.x - b.x, a.d - b.d⟩
def times (a b : J) : J := ⟨a.x * b.x, a.d * b.x + a.x * b.d⟩
def recip (a : J) : J := ⟨a.x⁻¹, -(a.x⁻¹ * a.x⁻¹) * a.d⟩
def root (m : MathOps) (a : J) : J :=
  ⟨m.sqrt a.x, (1/2 : Rat) * (m.sqrt a.x)⁻¹ * a.d⟩
def exponential (m : MathOps) (a : J) : J := ⟨m.exp a.x, m.exp a.x * a.d⟩
def logarithm (m : MathOps) (a : J) : J := ⟨m.log a.x, a.x⁻¹ * a.d⟩
def th (m : MathOps) (a : J) : J := ⟨m.tanh a.x, (1 - m.tanh a.x * m.tanh a.x) * a.d⟩
def sum (s : List ι) (f : ι → J) : J :=
  ⟨total s (fun i => (f i).x), total s (fun i => (f i).d)⟩
end J

/-- A node carries its independently computed forward differential and
an implementation of the pullback into the *same* parameter space. -/
structure Node (params : List ρ) where
  x : Rat
  push : V ρ → Rat
  back : Rat → V ρ
  paired : ∀ g d, g * push d = dot params (back g) d

namespace Node
variable {p : List ρ}
def param [DecidableEq ρ] (p : List ρ) (nd : p.Nodup) (w : V ρ) (k : ρ)
    (hk : k ∈ p) : Node p where
  x := w k
  push d := d k
  back g := smul g (hot k)
  paired g d := by rw [dot_smul, dot_hot nd hk]
def const (p : List ρ) (a : Rat) : Node p where
  x := a
  push _ := 0
  back _ _ := 0
  paired _ _ := by simp [dot, total_const]
def plus (a b : Node p) : Node p where
  x := a.x + b.x
  push d := a.push d + b.push d
  back g := add (a.back g) (b.back g)
  paired g d := by rw [dot_add, Rat.mul_add, a.paired, b.paired]
def times (a b : Node p) : Node p where
  x := a.x * b.x
  push d := a.push d * b.x + a.x * b.push d
  back g := add (a.back (g*b.x)) (b.back (g*a.x))
  paired g d := by rw [dot_add, ← a.paired, ← b.paired]; grind
def unary (a : Node p) (y slope : Rat) : Node p where
  x := y
  push d := slope * a.push d
  back g := a.back (g*slope)
  paired g d := by rw [← a.paired, Rat.mul_assoc]
def sum (s : List ι) (f : ι → Node p) : Node p where
  x := total s (fun i => (f i).x)
  push d := total s (fun i => (f i).push d)
  back g := vsum s (fun i => (f i).back g)
  paired g d := by
    rw [dot_vsum, ← total_left]
    exact total_eq (fun i _ => (f i).paired g d)

def eval (a : Node p) (d : V ρ) : J := ⟨a.x, a.push d⟩
theorem shared (a : Node p) (g h : Rat) (d : V ρ) :
    dot p (add (a.back g) (a.back h)) d = dot p (a.back (g+h)) d := by
  rw [dot_add, ← a.paired, ← a.paired, ← a.paired, Rat.add_mul]
theorem shared_component [DecidableEq ρ] (nd : p.Nodup) {k : ρ} (hk : k ∈ p)
    (a : Node p) (g h : Rat) :
    a.back g k + a.back h k = a.back (g+h) k := by
  have hdot : ∀ z : V ρ, dot p z (hot k) = z k := by
    intro z
    rw [← dot_hot nd hk z]
    exact total_eq (fun _ _ => Rat.mul_comm ..)
  have e := shared a g h (hot k)
  rw [hdot, hdot] at e
  exact e

def pull (s : List ι) (x : ι → Node p) (g : V ι) : V ρ :=
  vsum s (fun i => (x i).back (g i))
theorem pull_paired (s : List ι) (x : ι → Node p) (g : V ι) (d : V ρ) :
    dot s g (fun i => (x i).push d) = dot p (pull s x g) d := by
  unfold pull
  rw [dot_vsum]
  exact total_eq (fun i _ => (x i).paired (g i) d)
end Node

end GPT.NN
