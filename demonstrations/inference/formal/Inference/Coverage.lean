import Inference.Complexity
import Inference.Elimination

namespace Inference

theorem outside_coordinate (d : Domains) (l : List Nat) (x y : Env)
    (mem : y ∈ worlds d l x) (i : Nat) (outside : i ∉ l) : y i = x i := by
  induction l generalizing x with
  | nil => simp only [worlds,List.mem_singleton] at mem; rw [mem]
  | cons j js ih =>
    rw [worlds] at mem
    obtain ⟨v,_,hv⟩ := List.mem_flatMap.mp mem
    have ne : j ≠ i := by grind
    rw [ih _ hv (by grind)]
    simp [put,ne]

theorem coverage (d : Domains) (l : List Nat) (x y : Env) (nd : l.Nodup) :
    y ∈ worlds d l x ↔ inRange d y l ∧ ∀ i, i ∉ l → y i = x i := by
  induction l generalizing x with
  | nil =>
    simp only [worlds, List.mem_singleton]
    exact ⟨fun e => ⟨by simp [inRange],fun i _ => congrFun e i⟩,
      fun h => funext fun i => h.2 i (by simp)⟩
  | cons j js ih =>
    obtain ⟨out,tail⟩ := List.nodup_cons.mp nd
    constructor
    · intro mem
      refine ⟨?_,outside_coordinate d _ _ _ mem⟩
      rw [worlds] at mem
      obtain ⟨v,ran,hv⟩ := List.mem_flatMap.mp mem
      have ⟨r,rest⟩ := (ih _ tail).mp hv
      have atJ := rest j out
      simp [put] at atJ
      have hj := List.mem_range.mp ran
      intro i hi
      simp at hi
      rcases hi with rfl|hi
      · grind
      · exact r _ hi
    · intro h
      rw [worlds]
      apply List.mem_flatMap.mpr
      refine ⟨y j,List.mem_range.mpr (h.1 j (by simp)),(ih _ tail).mpr ⟨?_,?_⟩⟩
      · exact fun i hi => h.1 i (by simp [hi])
      · intro i hi
        by_cases ne : j = i
        · simp [put,ne]
        · simp [put,ne,h.2 i (by grind)]

theorem distinct_blocks {α : Type} (l : List Nat) (rows : Nat → List α)
    (tag : α → Nat) (nd : l.Nodup) (inner : ∀ i, (rows i).Nodup)
    (key : ∀ i x, x ∈ rows i → tag x = i) : (l.flatMap rows).Nodup := by
  induction l with
  | nil => simp
  | cons i l ih =>
    obtain ⟨out,tail⟩ := List.nodup_cons.mp nd
    rw [List.flatMap_cons,List.nodup_append]
    refine ⟨inner i,ih tail,?_⟩
    intro a ha b hb eq
    obtain ⟨j,hj,mem⟩ := List.mem_flatMap.mp hb
    have := key i a ha
    have := key j b mem
    grind

theorem no_duplicates (d : Domains) (l : List Nat) (x : Env) (nd : l.Nodup) :
    (worlds d l x).Nodup := by
  induction l generalizing x with
  | nil => simp [worlds]
  | cons i is ih =>
    obtain ⟨out,tail⟩ := List.nodup_cons.mp nd
    rw [worlds]
    refine distinct_blocks _ _ (fun y => y i) List.nodup_range (fun _ => ih _ tail) ?_
    intro v y hy
    rw [outside_coordinate _ _ _ _ hy _ out]
    simp [put]

-- Grow a Bayesian DAG in topological order. Each new conditional row
-- contributes exactly unit mass for its particular parent assignment.
theorem row_map (row : List Rat) (w : Rat) :
    collect .total (row.map fun p => p*w) id = collect .total row (fun p => p*w) := by
  induction row with
  | nil => rfl
  | cons x xs ih =>
    change mix .total _ (collect .total (xs.map _) id) = mix .total _ (collect .total xs _)
    rw [ih]; rfl


theorem extend_dag (parents : List Env) (weight : Field) (row : Env → List Rat)
    (hp : ∀ x, 0 ≤ weight x) (unit : ∀ x, collect .total (row x) id = 1) :
    collect .total (parents.flatMap fun x => (row x).map fun p => p * weight x) id =
      collect .total parents weight := by
  rw [flatten]
  apply collect_congr
  intro x
  rw [row_map]
  exact cpt_step _ _ (hp x) (unit x)

-- A layer records the masses of the next prefix in topological order.
-- A pointer to the parent environment is unnecessary once each row
-- has been selected, so the induction uses lists of rational masses.
inductive Prefixes : List Rat → Prop where
  | root : Prefixes [1]
  | grow (xs : List Env) (p : Field) (row : Env → List Rat)
      (earlier : Prefixes (xs.map p)) (hp : ∀ x, 0 ≤ p x)
      (unit : ∀ x, collect .total (row x) id = 1) :
      Prefixes (xs.flatMap fun x => (row x).map fun q => q*p x)

theorem mass_map (xs : List Env) (p : Field) :
    collect .total (xs.map p) id = collect .total xs p := by
  induction xs with
  | nil => rfl
  | cons x xs ih =>
    change p x + collect .total (xs.map p) id = p x + collect .total xs p
    rw [ih]

theorem bayes_normalized {rows : List Rat} (valid : Prefixes rows) :
    collect .total rows id = 1 := by
  induction valid with
  | root => exact Rat.add_zero _
  | grow xs p row _ hp unit ih =>
    rw [extend_dag _ _ _ hp unit, ← mass_map]
    exact ih

end Inference
