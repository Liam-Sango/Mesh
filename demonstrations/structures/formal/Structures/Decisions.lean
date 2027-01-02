import Structures.Session

namespace Structures

-- M14. Inputs use kN, mm, kg and seconds. Check the denominator of
-- the isotropic shear law before inverting it. Bar response still uses E.
def shearModulus (E nu : Rat) := E / (2 * (1 + nu))
def memberMass (rho area length : Rat) := rho * (area * length)
def gravityShare (rho area length acc : Rat) :=
  (rho * area * acc / 1000000) * length / 2

theorem shear_law (E nu : Rat) (low : -1 < nu) :
    0 < 2*(1+nu) ∧ shearModulus E nu * (2*(1+nu)) = E := by
  exact ⟨by grind,division _ _ (by grind)⟩

theorem mass_change (rho area length dr da : Rat) :
    memberMass (rho+dr) (area+da) length - memberMass rho area length =
      (rho*da + dr*area + dr*da)*length := by
  unfold memberMass
  grind

theorem gravity_units (rho area length acc : Rat) :
    1000000 * (gravityShare rho area length acc + gravityShare rho area length acc) =
      memberMass rho area length * acc := by
  unfold memberMass gravityShare
  have := division (rho*area*acc) 1000000 (by decide)
  have := division (rho*area*acc/1000000*length) 2 (by decide)
  grind

-- Weight the applied loads only. Summing already lifted columns would
-- count the support correction once per case with its case weight.
theorem one_lift (a b f g support : Rat) :
    a*f + b*g - support =
      a*(f-support) + b*(g-support) + (a+b-1)*support := by grind

-- The independent cut-force oracle and the constrained two-row solve
-- agree for any positive bar stiffnesses and any signed physical loads.
theorem guided_equilibrium (k h d p q x y : Rat) (hk : 0 < k) (hh : 0 < h) :
    ((k+h)*x-h*y = p+k*d ∧ h*y-h*x = q) ↔
      (x = d + (p+q)/k ∧ y = x + q/h) := by
  have nz : k ≠ 0 := by grind
  have nh : h ≠ 0 := by grind
  constructor
  · intro eq
    have e₁ : p+q = (x-d)*k := by grind
    have e₂ : q = (y-x)*h := by grind
    rw [e₁,Rat.mul_div_cancel nz,e₂,Rat.mul_div_cancel nh]
    grind
  · intro eq
    have := division (p+q) k nz
    have := division q h nh
    grind

theorem guided_compliance (d p q x y : Rat) :
    p*d+p*x+q*y = (2*p+q)*d + (p+q)*(x-d) + q*(y-x) := by grind

def magnitude (x : Rat) := if x < 0 then -x else x

theorem magnitude_spec (x : Rat) :
    0 ≤ magnitude x ∧ (magnitude x = x ∨ magnitude x = -x) := by
  unfold magnitude
  split <;> grind

theorem stress_peak (x : Rat) (xs : List Rat) :
    let peak := magnitude (champion magnitude x xs)
    (∃ y ∈ x::xs, peak = magnitude y) ∧ ∀ y ∈ x::xs, -peak ≤ y ∧ y ≤ peak := by
  have good := best magnitude x xs
  refine ⟨⟨_,good.1,rfl⟩,?_⟩
  intro y hy
  have bound := good.2 y hy
  unfold magnitude at *
  grind

-- Assign each unique ID its ordinal in ascending ASCII order.
-- The gain is signed even when the requested observation is absolute.
structure StudyRow where
  id : Nat
  solved : Bool
  gain : Rat
  added : Rat
  cost : Rat

inductive Basis where
  | raw | mass | cost
  deriving DecidableEq

def divisor (mode : Basis) (r : StudyRow) : Rat :=
  match mode with
  | .raw => 1
  | .mass => r.added
  | .cost => r.cost

def underLimit (x : Rat) (cap : Option Rat) : Prop :=
  match cap with
  | none => True
  | some y => x ≤ y

def screen (mode : Basis) (mc cc : Option Rat) (r : StudyRow) : Bool :=
  r.solved && mc.all (fun m => decide (r.added ≤ m)) &&
    cc.all (fun c => decide (r.cost ≤ c)) && decide (0 < divisor mode r)

theorem screen_spec (mode : Basis) (mc cc : Option Rat) (r : StudyRow) :
    screen mode mc cc r = true ↔
      r.solved ∧ underLimit r.added mc ∧ underLimit r.cost cc ∧ 0 < divisor mode r := by
  cases mc <;> cases cc <;> simp [screen,underLimit,and_assoc]

def benefit (mode : Basis) (r : StudyRow) := r.gain / divisor mode r

theorem benefit_order (mode : Basis) (mc cc : Option Rat) (r s : StudyRow)
    (hr : screen mode mc cc r) (hs : screen mode mc cc s) :
    benefit mode r ≤ benefit mode s ↔ r.gain*divisor mode s ≤ s.gain*divisor mode r :=
  per_mass _ _ _ _ ((screen_spec _ _ _ _).mp hr).2.2.2 ((screen_spec _ _ _ _).mp hs).2.2.2

def precedes (mode : Basis) (a b : StudyRow) :=
  decide (benefit mode a > benefit mode b ∨
    benefit mode a = benefit mode b ∧ a.id ≤ b.id)

-- Selection compares exact quotients on eligible rows only. Insertion
-- from the right mirrors the C sweep of the recorded declaration order.
def insertRow (mode : Basis) (a : StudyRow) : List StudyRow → List StudyRow
  | [] => [a]
  | b::bs => if precedes mode a b then a::b::bs else b::insertRow mode a bs

theorem insert_permutation (mode : Basis) (a : StudyRow) (xs : List StudyRow) :
    (insertRow mode a xs).Perm (a::xs) := by
  induction xs with
  | nil => exact .refl _
  | cons b bs ih =>
    rw [insertRow]
    split
    · exact .refl _
    · exact (ih.cons b).trans (.swap a b bs)

theorem insert_ordered (mode : Basis) (a : StudyRow) (xs : List StudyRow)
    (ok : xs.Pairwise (fun r s => precedes mode r s)) :
    (insertRow mode a xs).Pairwise (fun r s => precedes mode r s) := by
  induction xs with
  | nil => simp [insertRow]
  | cons b bs ih =>
    obtain ⟨front,rest⟩ := List.pairwise_cons.mp ok
    rw [insertRow]
    split
    · refine List.pairwise_cons.mpr ⟨?_,ok⟩
      intro y hy
      simp only [precedes,decide_eq_true_eq] at *
      rcases List.mem_cons.mp hy with rfl | mem
      · assumption
      · specialize front y mem
        grind
    · refine List.pairwise_cons.mpr ⟨?_,ih rest⟩
      intro y hy
      rcases List.mem_cons.mp ((insert_permutation mode a bs).mem_iff.mp hy) with rfl | mem
      · simp only [precedes,decide_eq_true_eq] at *
        grind
      · exact front y mem

def ranking (mode : Basis) (mc cc : Option Rat) (data : List StudyRow) :=
  (data.filter (screen mode mc cc)).foldr (insertRow mode) []

theorem ranking_spec (mode : Basis) (mc cc : Option Rat) (data : List StudyRow) :
    let rows := ranking mode mc cc data
    rows.Perm (data.filter (screen mode mc cc)) ∧
    rows.Pairwise (fun r s => benefit mode r > benefit mode s ∨
      benefit mode r = benefit mode s ∧ r.id ≤ s.id) := by
  have eq : (fun r s => precedes mode r s = true) =
      (fun r s => benefit mode r > benefit mode s ∨
        benefit mode r = benefit mode s ∧ r.id ≤ s.id) := by simp [precedes]
  dsimp only [ranking]
  rw [← eq]
  induction data.filter (screen mode mc cc) with
  | nil => exact ⟨.nil,.nil⟩
  | cons r rs ih =>
    exact ⟨(insert_permutation mode r _).trans (ih.1.cons r),insert_ordered mode r _ ih.2⟩

-- Canonical records (including IDs and versions) are exact bytes, not
-- hashes. A save can advance the cursor without changing any of these.
abbrev RecordBytes := List UInt8

structure StudyKey where
  revision : Nat
  model : RecordBytes
  observationRevision : Nat
  loads : List (RecordBytes × Rat)
  probe : RecordBytes
  stations : List Rat
  candidates : List (RecordBytes × RecordBytes × Rat)
  massCap : Option Rat
  costCap : Option Rat
  deriving DecidableEq

inductive Objective where
  | compliance | translation | stress
  deriving DecidableEq

structure RankKey where
  study : StudyKey
  objective : Objective
  mode : Basis
  deriving DecidableEq

-- A study contains observations for each objective. Refuse a stale
-- study before using its rows. Some [] means a current but empty list.
def rankStudy (saved : StudyKey) (request : RankKey)
    (data : Objective → List StudyRow) : Option (List StudyRow) :=
  if saved = request.study then
    some (ranking request.mode saved.massCap saved.costCap (data request.objective))
  else none

theorem stale_study (saved : StudyKey) (request : RankKey)
    (data : Objective → List StudyRow) :
    rankStudy saved request data = none ↔ saved ≠ request.study := by
  simp [rankStudy]

def applyFirst (saved current : RankKey) : List StudyRow → Option Nat
  | [] => none
  | r::_ => if saved = current ∧ 0 < r.gain then some r.id else none

theorem accept_spec (saved current : RankKey) (r : StudyRow) (rs : List StudyRow) :
    applyFirst saved current (r::rs) = some r.id ↔ saved = current ∧ 0 < r.gain := by
  simp [applyFirst]

theorem stale_ranking (saved current : RankKey) (rows : List StudyRow) (bad : saved ≠ current) :
    applyFirst saved current rows = none := by cases rows <;> simp [applyFirst,bad]

-- Count one ID comparison per visited row. Explicit selection looks
-- only in the screened order and imposes no sign test on the gain.
def namedScan (id : Nat) : List StudyRow → Option StudyRow × Nat
  | [] => (none,0)
  | r::rs => if r.id = id then (some r,1) else
      let rest := namedScan id rs
      (rest.1,rest.2+1)

theorem named_scan (id : Nat) (rows : List StudyRow) :
    (namedScan id rows).1 = rows.find? (fun r => decide (r.id = id)) ∧
    (namedScan id rows).2 ≤ rows.length := by
  induction rows with
  | nil => simp [namedScan]
  | cons r rs ih =>
    by_cases h : r.id = id
    · simp [namedScan,h]
    · simp [namedScan,h,ih.1,ih.2]

def applyNamed (saved current : RankKey) (rows : List StudyRow) (id : Nat) :=
  if saved = current then (namedScan id rows).1 else none

theorem named_match (saved current : RankKey) (rows : List StudyRow) (id : Nat)
    (r : StudyRow) (used : applyNamed saved current rows id = some r) :
    saved = current ∧ r ∈ rows ∧ r.id = id := by
  unfold applyNamed at used
  split at used
  · rename_i same
    rw [(named_scan _ _).1] at used
    have matchesId := List.find?_some used
    exact ⟨same,List.mem_of_find?_eq_some used,of_decide_eq_true matchesId⟩
  · contradiction

-- The named branch succeeds exactly for eligible IDs in the current
-- study. Unique IDs in the physical recipe identify the edit to apply.
theorem named_eligible (source : StudyKey) (saved current : RankKey)
    (data : Objective → List StudyRow) (rows : List StudyRow) (id : Nat)
    (made : rankStudy source saved data = some rows) :
    (applyNamed saved current rows id).isSome ↔
      source = current.study ∧ saved = current ∧
      ∃ r ∈ data current.objective, r.id = id ∧
        screen current.mode current.study.massCap current.study.costCap r := by
  by_cases same : saved = current
  · subst saved
    unfold rankStudy at made
    split at made
    · rename_i valid
      subst source
      have perm := (ranking_spec current.mode current.study.massCap current.study.costCap
        (data current.objective)).1
      rw [Option.some.inj made] at perm
      simp [applyNamed,(named_scan id rows).1,perm.mem_iff]
      grind
    · contradiction
  · simp [applyNamed,same]

-- A difference in *any* study field (for instance loads or massCap)
-- invalidates both acceptance modes even at an unchanged model revision.
theorem changed_selection {α : Type} (field : StudyKey → α) (saved current : RankKey)
    (data : Objective → List StudyRow) (rows : List StudyRow)
    (different : field saved.study ≠ field current.study) :
    rankStudy saved.study current data = none ∧ applyFirst saved current rows = none ∧
      ∀ id, applyNamed saved current rows id = none := by
  have h : saved.study ≠ current.study := fun e => different (congrArg field e)
  have bad : saved ≠ current := fun e => h (congrArg RankKey.study e)
  exact ⟨(stale_study _ _ _).mpr h,stale_ranking _ _ _ bad,by simp [applyNamed,bad]⟩

-- Successful application selects a positive, eligible maximum of the
-- *current* observations. The ranking theorem also fixes the ID tie order.
theorem current_winner (source : StudyKey) (saved current : RankKey)
    (data : Objective → List StudyRow) (r : StudyRow) (rs : List StudyRow)
    (made : rankStudy source saved data = some (r::rs))
    (used : applyFirst saved current (r::rs) = some r.id) :
    source = current.study ∧ saved = current ∧ 0 < r.gain ∧
    let eligibleRows := (data current.objective).filter
      (screen current.mode current.study.massCap current.study.costCap)
    r ∈ eligibleRows ∧ ∀ s ∈ eligibleRows, benefit current.mode s ≤ benefit current.mode r := by
  obtain ⟨same,positive⟩ := (accept_spec _ _ _ _).mp used
  subst saved
  unfold rankStudy at made
  split at made
  · rename_i same
    subst source
    have ok := ranking_spec current.mode current.study.massCap current.study.costCap
      (data current.objective)
    dsimp only at ok
    rw [Option.some.inj made] at ok
    refine ⟨rfl,rfl,positive,ok.1.mem_iff.mp (by simp),?_⟩
    intro s h
    rcases List.mem_cons.mp (ok.1.mem_iff.mpr h) with e | mem
    · rw [e]
      grind
    · have better := (List.pairwise_cons.mp ok.2).1 s mem
      grind
  · contradiction

-- Resume from ordered canonical jobs and recompute, including the
-- observations used for the ranking. No prior factor enters this law.
theorem resume_ranking {D X Y : Type} (data : List (Job D X Y))
    (read : D → X → StudyRow) (mode : Basis) (mc cc : Option Rat) :
    ranking mode mc cc (data.map (fun j => read j.model (restore j))) =
      ranking mode mc cc (data.map (fun j => read j.model j.direct)) := by
  simp [recover_all]

end Structures
