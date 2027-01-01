import Analytics.Costs

namespace Analytics.Logic
open Analytics.Rel Analytics.Kernels

def neg (a : Truth) := a.map (!·)
def conj (a b : Truth) :=
  if a=some false ∨ b=some false then some false
  else if a=some true ∧ b=some true then some true else none
def disj (a b : Truth) := neg (conj (neg a) (neg b))

theorem table (a b : Truth) :
    (conj a b = some true ↔ a = some true ∧ b = some true) ∧
    (conj a b = some false ↔ a = some false ∨ b = some false) ∧
    (disj a b = some true ↔ a = some true ∨ b = some true) ∧
    (disj a b = some false ↔ a = some false ∧ b = some false) ∧
    (neg a = none ↔ a = none) := by
  cases a <;> cases b <;> repeat' first | decide | (rename_i x; cases x)

def selected (active : Truth) (day cutoff : Int) :=
  conj active (neg (disj (some (decide (day < 0))) (some (decide (day ≥ cutoff)))))

theorem where_clause (active : Truth) (day cutoff : Int) :
    selected active day cutoff = some true ↔ active = some true ∧ 0 ≤ day ∧ day < cutoff := by
  rw [selected,(table _ _).1]
  have inv (b : Truth) : neg b = some true ↔ b = some false := by cases b with
    | none => decide
    | some b => cases b <;> decide
  rw [inv,(table _ _).2.2.2.1]
  simp

theorem cents (x : Nat) : 100*(x/100) + x%100 = x ∧ x%100 < 100 := by omega

theorem sign (x : Int) :
    (if x < 0 then -(x.natAbs : Int) else (x.natAbs : Int)) = x := by split <;> omega

theorem tax_row {α : Type} (l : Bag α) (f : α → Int) (t : Int) :
    applyRow f l * (10000+t) = applyRow (fun x => f x*(10000+t)) l := by
  induction l with
  | nil => simp [applyRow]
  | cons p l ih =>
    obtain ⟨x,n⟩ := p
    simp only [applyRow]
    grind

theorem tax {α : Type} {l : Bag α} {xs : List α} (h : Represents l xs)
    (p : α → Bool) (f : α → Int) (t : Int) :
    applyRow f (sparse p l) * (10000+t) = scan p (fun x => f x*(10000+t)) xs := by
  rw [tax_row,projection h]

/-- p includes the present-price test. A zero sum with positive mass
    is different from a missing taxable basis. -/
theorem nullable_tax {α : Type} {l : Bag α} {xs : List α} (h : Represents l xs)
    (p : α → Bool) (f : α → Int) (t : Int) :
    (if mass (select (fun x => some (p x)) l) = 0 then none
     else some (applyRow f (sparse p l) * (10000+t))) =
    (if (xs.filter p).isEmpty then none else some (scan p (fun x => f x*(10000+t)) xs)) := by
  have hp : keeps (fun x => some (p x)) = p := by funext x; simp [keeps]
  rw [(h.select _).mass,hp,tax h]
  cases xs.filter p <;> rfl

theorem numerator (rs : List Scenarios.Row) (x y : Scenarios.Row → Int) :
    let w := Scenarios.massOf rs
    let a := Scenarios.sum x rs
    let b := Scenarios.sum y rs
    Scenarios.scan (fun r => (w*x r-a)*(w*y r-b)) rs =
      w*(w*Scenarios.sum (fun r => x r*y r) rs-a*b) := by
  dsimp only
  rw [Scenarios.centered]
  grind

theorem two_points (x y z w : Int) :
    2*(x*y+z*w) - (x+z)*(y+w) = (x-z)*(y-w) := by grind

/-- No regrouping of a signed prefix in machine arithmetic unless
    the absolute-sum budget permits every such subtotal. -/
theorem envelope (xs : List Int) :
    xs.sum.natAbs ≤ (xs.map Int.natAbs).sum := by
  induction xs with
  | nil => simp
  | cons x l ih => simp; omega

theorem width (xs : List Int) (ok : (xs.map Int.natAbs).sum < 2^63) :
    Costs.safe xs.sum := by
  have := envelope xs
  unfold Costs.safe
  omega

theorem witness :
    selected none 1 365 = none ∧ selected (some true) 365 365 = some false ∧
    selected (some true) 0 365 = some true ∧ selected (some true) (-1) 365 = some false ∧
    512*1000000*1000000*12000 < (2^63 : Nat) := by decide

end Analytics.Logic
