import Inference.Elimination

namespace Inference

-- A rooted bag schedule is a binary tree of joins and projections.
-- Every factor owns one leaf. A separator retains the shared variables.
inductive Plan where
  | input (id : Nat)
  | join (a b : Plan)
  | hide (inside : List Nat) (p : Plan)

def slots : Plan → List Nat
  | .input i => [i]
  | .join a b => slots a ++ slots b
  | .hide _ a => slots a

def hidden : Plan → List Nat
  | .input _ => []
  | .join a b => hidden a ++ hidden b
  | .hide l a => l ++ hidden a

abbrev Scopes := Nat → List Nat

def avoids (s : Scopes) (axes ids : List Nat) :=
  ∀ i ∈ axes, ∀ j ∈ ids, i ∉ s j

def separated (s : Scopes) : Plan → Prop
  | .input _ => True
  | .join a b => separated s a ∧ separated s b ∧
      avoids s (hidden a) (slots b) ∧ avoids s (hidden b) (slots a)
  | .hide _ a => separated s a

def respects (s : Scopes) (f : Model) :=
  ∀ j x y, sameOn (s j) x y → f j x = f j y

theorem local_tables (t : Nat → Table) :
    respects (fun j => (t j).scope) (fun j => readRow (t j)) :=
  fun i => scope_only (t i)

-- A running-intersection certificate along each crossing path proves
-- the local test. The path must include the cut's two endpoints.
theorem crossing {α : Type} (bags : α → List Nat) (path : α → α → List α)
    (connected : ∀ i u v, i ∈ bags u → i ∈ bags v → ∀ w ∈ path u v, i ∈ bags w)
    (i : Nat) (u v a b : α) (hu : i ∈ bags u) (hv : i ∈ bags v)
    (ha : a ∈ path u v) (hb : b ∈ path u v) : i ∈ bags a ∧ i ∈ bags b :=
  ⟨connected i u v hu hv a ha, connected i u v hu hv b hb⟩

theorem region_local {s : Scopes} {f : Model} (hf : respects s f)
    (axes ids : List Nat) (ha : avoids s axes ids) :
    independent axes (product f ids) := by
  intro i hi x v
  induction ids with
  | nil => rfl
  | cons j js ih =>
    have hj : f j (put x i v) = f j x := by
      apply hf
      intro k hk
      have ne : i ≠ k := fun e => ha i hi j (by simp) (e.symm ▸ hk)
      simp [put,ne]
    have tail : avoids s axes js := fun k h m hm => ha k h m (by simp [hm])
    simp only [product, hj, ih tail]

structure Valid (s : Scopes) (ids axes : List Nat) (p : Plan) : Prop where
  owners : (slots p).Perm ids
  variables : (hidden p).Perm axes
  localTest : separated s p

theorem recheck {s : Scopes} {a b : Plan} {i j : Nat}
    (hi : i ∈ hidden a) (hj : j ∈ slots b) (h : i ∈ s j) :
    ¬ separated s (.join a b) := fun legal => legal.2.2.1 i hi j hj h

-- A valid schedule always exists for nonempty input. This universal
-- fallback materializes the joint under a hide, so it may be unaffordable.
def flat (first : Nat) : List Nat → Plan
  | [] => .input first
  | j::js => .join (.input j) (flat first js)

theorem flat_properties (s : Scopes) (first : Nat) (rest : List Nat) :
    separated s (flat first rest) ∧ hidden (flat first rest) = [] ∧
      slots (flat first rest) = rest ++ [first] := by
  induction rest with
  | nil => simp [flat,separated,hidden,slots]
  | cons j js ih =>
    obtain ⟨legal,h,ids⟩ := ih
    simp [flat,separated,hidden,slots,h,ids,legal,avoids]

theorem has_plan (s : Scopes) (first : Nat) (rest axes : List Nat) :
    Valid s (first::rest) axes (.hide axes (flat first rest)) := by
  obtain ⟨legal,h,ids⟩ := flat_properties s first rest
  constructor
  · rw [slots,ids]
    exact List.perm_append_singleton first rest
  · rw [hidden,h,List.append_nil]
  · exact legal

end Inference
