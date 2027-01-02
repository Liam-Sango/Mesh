import Std

/- Every admitted action is supplied to both implementations. Include
   any stream cursor, failure flag and observable side effects in state. -/
namespace Preservation

variable {X R A O : Type}

structure System (X A O : Type) where
  step : X → A → X
  observe : X → O

def run (s : System X A O) (x : X) : List A → X
  | [] => x
  | a :: rest => run s (s.step x a) rest

def trace (s : System X A O) (x : X) : List A → List O
  | [] => [s.observe x]
  | a :: rest => s.observe x :: trace s (s.step x a) rest

structure Contract (f : System X A O) (g : System R A O) (rel : X → R → Prop) : Prop where
  step : ∀ x r a, rel x r → rel (f.step x a) (g.step r a)
  read : ∀ x r, rel x r → f.observe x = g.observe r

variable {f : System X A O} {g : System R A O} {rel : X → R → Prop}

theorem pipeline (c : Contract f g rel) (xs : List A) {x r} (h : rel x r) :
    rel (run f x xs) (run g r xs) := by
  induction xs generalizing x r with
  | nil => exact h
  | cons a xs ih => exact ih (c.step x r a h)

theorem identical (c : Contract f g rel) (xs : List A) {x r} (h : rel x r) :
    trace f x xs = trace g r xs := by
  induction xs generalizing x r with
  | nil => simp only [trace, c.read x r h]
  | cons a xs ih => rw [trace, trace, c.read x r h, ih (c.step x r a h)]

theorem semantics (c : Contract f g rel) {M : Type} (meaning : X → M)
    (decode : R → M) (invariant : ∀ x r, rel x r → meaning x = decode r)
    (xs : List A) {x r} (h : rel x r) :
    meaning (run f x xs) = decode (run g r xs) ∧ trace f x xs = trace g r xs :=
  ⟨invariant _ _ (pipeline c xs h), identical c xs h⟩

theorem distinguishable (xs : List A) {x r} (h : rel x r)
    (diff : trace f x xs ≠ trace g r xs) : ¬ Contract f g rel :=
  fun c => diff (identical c xs h)

/-- One lower-is-better cost and an independent latency ceiling.
    The bounds are assumptions about these same runs in the same units. -/
structure Bounds (base compact elapsed limit : Nat) : Prop where
  certified : ∃ lower upper : Nat,
    lower ≤ base ∧ compact ≤ upper ∧ upper < lower ∧ elapsed ≤ limit

theorem preserved_savings (c : Contract f g rel) (xs : List A) {x r} (h : rel x r)
    {base compact elapsed limit} (b : Bounds base compact elapsed limit) :
    trace f x xs = trace g r xs ∧ compact < base ∧ elapsed ≤ limit := by
  obtain ⟨_, _, h₁, h₂, h₃, ht⟩ := b.certified
  exact ⟨identical c xs h, by omega, ht⟩

-- A change in the hidden accumulator can affect a later read.
def count : System Nat Nat Nat := ⟨Nat.add, id⟩
def split : System (Nat × Nat) Nat Nat :=
  ⟨fun (a,b) d => (a+d,b), fun (a,b) => a+b⟩

theorem example_contract : Contract count split (fun n p => n = p.1 + p.2) := by
  constructor
  · intro x p a h
    simp only [count, split]
    change x + a = p.1 + a + p.2
    omega
  · intro x p h
    exact h

theorem example_entry : trace count 5 [1,2] = trace split (2,3) [1,2] :=
  identical example_contract _ (by decide : 5 = 2 + 3)

end Preservation
