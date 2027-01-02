import Analytics.Costs

namespace Analytics.Fractions
open Analytics.Rel

/-- The export pair has its original scale. The query value has the
    mathematical identity of the corresponding exact quotient. -/
theorem average (s : Stats) :
    (s.avg = none ↔ s.present = 0) ∧
    (0 < s.present → s.avg = some (mkRat s.total s.present)) := by
  simp [Stats.avg,Stats.avgPair]
  intro h
  exact ⟨s.total,s.present,⟨Nat.ne_of_gt h,rfl,rfl⟩,rfl⟩

theorem cross_eq {a b : Int} {m n : Nat} (hm : 0 < m) (hn : 0 < n) :
    mkRat a m = mkRat b n ↔ a*n = b*m :=
  Rat.mkRat_eq_iff (Nat.ne_of_gt hm) (Nat.ne_of_gt hn)

theorem cross_le {a b : Int} {m n : Nat} (hm : 0 < m) (hn : 0 < n) :
    mkRat a m ≤ mkRat b n ↔ a*n ≤ b*m := by
  have hp : 0 < ((n*m : Nat) : Int) := Int.natCast_pos.mpr (Nat.mul_pos hn hm)
  rw [Rat.le_iff_sub_nonneg, Rat.sub_eq_add_neg, Rat.neg_mkRat,
    Rat.mkRat_add_mkRat _ _ (Nat.ne_of_gt hn) (Nat.ne_of_gt hm),
    ← Rat.divInt_ofNat, Rat.divInt_nonneg_iff_of_pos_right hp, Int.neg_mul]
  omega

/-- Unsigned magnitude check before multiplying by a positive denominator.
    The negative endpoint has one more admissible magnitude. -/
def fits (a : Int) (n : Nat) : Bool :=
  decide (a.natAbs ≤ (if a < 0 then 2^63 else 2^63-1) / n)

theorem fits_iff (a : Int) {n : Nat} (hn : 0 < n) :
    fits a n ↔ Costs.safe (a*n) := by
  rw [fits,decide_eq_true_eq,Nat.le_div_iff_mul_le hn]
  have hp := Int.natCast_pos.mpr hn
  have h : (a*n).natAbs = a.natAbs*n := by simp [Int.natAbs_mul]
  unfold Costs.safe
  split
  · have := Int.mul_neg_of_neg_of_pos (by assumption : a < 0) hp
    omega
  · have := Int.mul_nonneg (by omega : 0 ≤ a) (Int.natCast_nonneg n)
    omega

/-- The two flags are ≤ and =. Failure is distinct from SQL UNKNOWN. -/
def checked (a : Int) (m : Nat) (b : Int) (n : Nat) : Option (Bool × Bool) :=
  if 0 < m ∧ 0 < n ∧ fits a n ∧ fits b m then
    some (decide (a*n ≤ b*m),decide (a*n = b*m))
  else none

local instance (a : Int) : Decidable (Costs.safe a) := by
  unfold Costs.safe
  infer_instance

theorem checked_value (a b : Int) {m n : Nat} (hm : 0 < m) (hn : 0 < n) :
    checked a m b n =
      if Costs.safe (a*n) ∧ Costs.safe (b*m) then
        some (decide (mkRat a m ≤ mkRat b n),decide (mkRat a m = mkRat b n))
      else none := by
  simp [checked,hm,hn,fits_iff a hn,fits_iff b hm,cross_le hm hn,cross_eq hm hn]

theorem checked_avg {s t : Stats} {a b : Int} {m n : Nat}
    (hs : s.avgPair = some (a,m)) (ht : t.avgPair = some (b,n)) :
    checked a m b n =
      if Costs.safe (a*n) ∧ Costs.safe (b*m) then
        some (decide (mkRat a m ≤ mkRat b n),decide (s.avg = t.avg))
      else none := by
  rw [checked_value a b (avg_denominator s hs).2.2 (avg_denominator t ht).2.2]
  simp [Stats.avg,hs,ht]

def rational : Order Rat where
  le a b := decide (a ≤ b)
  trans := by simp only [decide_eq_true_eq]; exact fun _ _ _ => Rat.le_trans
  total := by simp only [Bool.or_eq_true,decide_eq_true_eq]; exact fun _ _ => Rat.le_total
  anti := by simp only [decide_eq_true_eq]; exact fun _ _ => Rat.le_antisymm

/-- A nullable rational primary key with an independent, complete
    secondary key. The secondary order also resolves two NULLs. -/
def ranked {β : Type} (first : Bool) (tie : Order β) : Order (Option Rat × β) :=
  let o := nullable first rational
  { le := fun a b => o.le a.1 b.1 && (a.1 != b.1 || tie.le a.2 b.2)
    trans := by
      intro a b c
      have h := o.trans a.1 b.1 c.1
      have g := o.anti a.1 b.1
      have t := tie.trans a.2 b.2 c.2
      simp only [Bool.and_eq_true,Bool.or_eq_true,bne_iff_ne]
      grind
    total := by
      intro a b
      have h := o.total a.1 b.1
      have t := tie.total a.2 b.2
      simp only [Bool.and_eq_true,Bool.or_eq_true,bne_iff_ne] at *
      grind
    anti := by
      intro a b
      have h := o.anti a.1 b.1
      have t := tie.anti a.2 b.2
      simp only [Bool.and_eq_true,Bool.or_eq_true,bne_iff_ne,Prod.ext_iff]
      grind }

theorem tie_rule {β : Type} (first : Bool) (tie : Order β)
    {a b : Option Rat} (h : a = b) (i j : β) :
    (ranked first tie).le (a,i) (b,j) = tie.le i j := by
  have self := (nullable first rational).total b b
  simp at self
  simp [ranked,h,self]

theorem sql (a b : Option Rat) :
    (eqSQL a b = some true ↔ ∃ q, a = some q ∧ b = some q) ∧
    (eqSQL a b = none ↔ a = none ∨ b = none) :=
  ⟨match_iff a b, by cases a <;> cases b <;> simp [eqSQL]⟩

/-- On two present averages the checked comparison feeds both the
    primary ordering and join predicate. NULLs need no products. -/
theorem compare_avg {s t : Stats} {a b : Int} {m n : Nat}
    (hs : s.avgPair = some (a,m)) (ht : t.avgPair = some (b,n)) (first : Bool)
    (left : Costs.safe (a*n)) (right : Costs.safe (b*m)) :
    (checked a m b n).map (fun c => (c.1,some c.2)) =
      some ((nullable first rational).le s.avg t.avg,eqSQL s.avg t.avg) := by
  rw [checked_avg hs ht]
  simp [left,right,Stats.avg,hs,ht,nullable,rational,eqSQL]

variable {α κ : Type} [DecidableEq κ]

def means (k : α → κ) (f : α → Option Int) (bs : Bag α) :=
  project (fun g => g.2.avg) (groups k f bs)

theorem consumers {bs : Bag α} {xs : List α} (h : Represents bs xs)
    (k : α → κ) (f : α → Option Int) (first : Bool) (tie : Order κ) (n : Nat)
    {cs : Bag (Option Rat)} {ys : List (Option Rat)} (g : Represents cs ys) :
    let directMeans := (directGroups k f xs).map (fun r => r.2.avg)
    let values := means k f bs
    let row := fun r : κ × Stats => (r.2.avg,r.1)
    Represents (distinct values) (unique directMeans) ∧
    countDistinct id values = (unique (directMeans.filterMap id)).length ∧
    Represents (inner eqSQL values cs) (directInner eqSQL directMeans ys) ∧
    expand (top (nullable first rational) n (distinct values)) =
      ((unique directMeans).mergeSort (nullable first rational).le).take n ∧
    expand (top (ranked first tie) n (project row (groups k f bs))) =
      (((directGroups k f xs).map row).mergeSort (ranked first tie).le).take n := by
  have hg := h.groups k f
  have hv := hg.project (fun r => r.2.avg)
  exact ⟨hv.distinct,hv.countDistinct id,hv.inner g eqSQL,hv.distinct.top _ _,
    (hg.project _).top _ _⟩

def exampleRows : List (Int × Option Int) :=
  [(1,some 1),(2,some 1),(2,some 1),(3,none),(4,none)]

theorem witness :
    let bs := means Prod.fst Prod.snd (pack exampleRows)
    mass (distinct bs) = 2 ∧ countDistinct id bs = 1 ∧
    mass (inner eqSQL bs bs) = 4 ∧
    eqSQL (direct some [1]).avg (direct some [1,1]).avg = some true ∧
    (ranked false signedOrder).le (some (mkRat 2 2),1) (some (mkRat 1 1),2) ∧
    (ranked true signedOrder).le (none,3) (some (mkRat (-1) 2),2) ∧
    checked (-9223372036854775808) 1 0 1 = some (true,false) ∧
    checked 9223372036854775807 1 0 2 = none ∧ checked 0 0 1 1 = none := by
  decide

end Analytics.Fractions
