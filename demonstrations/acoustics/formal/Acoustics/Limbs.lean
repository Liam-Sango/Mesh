import Acoustics.Banks

namespace Acoustics

-- R12 to R10. Canonical text is sign plus most-significant-first
-- decimal digits. MeshIntegerInput uses the opposite limb order.
def radix : Nat := 2^32
def unpack : List Nat → Nat
  | [] => 0
  | x::xs => x + radix * unpack xs

-- The second projection is the carry beyond the allocated bank.
def mulAdd (f c : Nat) : List Nat → List Nat × Nat
  | [] => ([], c)
  | x::xs =>
    let a := f*x+c
    let r := mulAdd f (a/radix) xs
    (a%radix :: r.1, r.2)

theorem carry_exact (f c : Nat) (xs : List Nat) :
    unpack (mulAdd f c xs).1 + radix^xs.length * (mulAdd f c xs).2 =
      f*unpack xs + c ∧
    (mulAdd f c xs).1.length = xs.length ∧
    ∀ x ∈ (mulAdd f c xs).1, x < radix := by
  induction xs generalizing c with
  | nil => simp [mulAdd, unpack]
  | cons x xs ih =>
    obtain ⟨h,hl,hr⟩ := ih ((f*x+c)/radix)
    have split := Nat.mod_add_div (f*x+c) radix
    simp only [mulAdd, unpack, List.length_cons, Nat.pow_succ, hl, List.forall_mem_cons]
    refine ⟨?_, trivial, Nat.mod_lt _ (by decide), hr⟩
    grind

theorem carry_fits (f c : Nat) (xs : List Nat)
    (fits : f*unpack xs + c < radix^xs.length) :
    (mulAdd f c xs).2 = 0 ∧ unpack (mulAdd f c xs).1 = f*unpack xs + c := by
  have h := (carry_exact f c xs).1
  have z : (mulAdd f c xs).2 = 0 := by
    apply Classical.byContradiction
    intro nz
    have := Nat.le_mul_of_pos_right (radix^xs.length) (Nat.pos_of_ne_zero nz)
    omega
  rw [z, Nat.mul_zero, Nat.add_zero] at h
  exact ⟨z,h⟩

def decimal (n : Nat) (ds : List Nat) : Nat := ds.foldl (fun a d => 10*a+d) n

def fromDecimal (xs : List Nat) : List Nat → Option (List Nat)
  | [] => some xs
  | d::ds =>
    let r := mulAdd 10 d xs
    if r.2 = 0 then fromDecimal r.1 ds else none

theorem decimal_prefix (n : Nat) (ds : List Nat) : n ≤ decimal n ds := by
  induction ds generalizing n with
  | nil => exact Nat.le_refl _
  | cons d ds ih => exact Nat.le_trans (by omega : n ≤ 10*n+d) (ih _)

theorem decimal_exact (xs ds : List Nat) (fits : decimal (unpack xs) ds < radix^xs.length) :
    ∃ ys, fromDecimal xs ds = some ys ∧ unpack ys = decimal (unpack xs) ds ∧
      ys.length = xs.length := by
  induction ds generalizing xs with
  | nil => exact ⟨xs,rfl,rfl,rfl⟩
  | cons d ds ih =>
    change decimal (10*unpack xs+d) ds < _ at fits
    obtain ⟨hz,hv⟩ := carry_fits 10 d xs (Nat.lt_of_le_of_lt (decimal_prefix _ _) fits)
    have hl := (carry_exact 10 d xs).2.1
    obtain ⟨ys,h,hy,l⟩ := ih (mulAdd 10 d xs).1 (by rw [hv,hl]; exact fits)
    rw [hv] at hy
    exact ⟨ys,by rw [fromDecimal,ite_eq_left hz]; exact h,hy,l.trans hl⟩

theorem trim_high (xs : List Nat) (n : Nat) :
    unpack (xs ++ List.replicate n 0) = unpack xs := by
  induction xs with
  | nil =>
    simp only [List.nil_append]
    induction n with
    | zero => rfl
    | succ n ih => simp [List.replicate_succ, unpack, ih]
  | cons x xs ih => simp only [List.cons_append, unpack, ih]

-- Separate sign is unchanged through import and rescale. The resulting
-- signed values are exactly the current and history operands of rotate.
theorem signed_reimport (s : Int) (ds : List Nat) (width D : Nat) (hd : 0 < D)
    (fits : D * decimal 0 ds < radix^width) :
    ∃ ys, fromDecimal (List.replicate width 0) ds = some ys ∧
      s*(unpack ys : Int) = s*(decimal 0 ds : Int) ∧
      (mulAdd D 0 ys).2 = 0 ∧
      s*(unpack (mulAdd D 0 ys).1 : Int) = D*(s*(decimal 0 ds : Int)) := by
  have zero : unpack (List.replicate width 0) = 0 := trim_high [] width
  obtain ⟨ys,h,hy,hl⟩ := decimal_exact (List.replicate width 0) ds (by
    rw [zero,List.length_replicate]
    exact Nat.lt_of_le_of_lt (Nat.le_mul_of_pos_left _ hd) fits)
  rw [zero] at hy
  obtain ⟨hz,hv⟩ := carry_fits D 0 ys (by rw [hl,List.length_replicate,hy,Nat.add_zero]; exact fits)
  refine ⟨ys,h,by rw [hy],hz,?_⟩
  rw [hv,hy,Nat.add_zero,Int.natCast_mul]
  grind

-- T28 first-order normalization. The two formulas use lambda=1/1280,
-- m=1/128000, rho=5/4, q=lambda*V/m and source=m*drive.
theorem plane_impulse (k v u w : Rat) :
    16*k*(100*(v+(1/1280)/(5/4)*(u-w))) = 16*(k*(100*v)) + k*u - k*w := by grind

theorem plane_balance (k u e n w s drive : Rat) :
    16*k*(u+((1/128000)*drive-(1/1280)*(e+n-w-s))/(1/128000)) =
      16*(k*u) + 16*k*drive - 16*k*(100*e) - 16*k*(100*n) +
      16*k*(100*w) + 16*k*(100*s) := by grind

-- R14 uses signed balanced digits. Subtract the low digit before exact
-- division, including on a negative carry. A nonzero final carry fails.
theorem balanced_split (a : Int) :
    let d := (a + 2^31) % 2^32 - 2^31
    (-(2^31) ≤ d) ∧ d < 2^31 ∧ d + 2^32*((a-d)/2^32) = a := by
  intro d
  unfold d
  omega

theorem wide_cost :
    64^32 = (2^192 : Nat) ∧ 16*64^32 < radix^7 ∧
    16^32 = (2^128 : Nat) ∧ 64^32 < (10^58 : Nat) ∧
    32*512^2 = (8388608 : Nat) ∧ 32*32^2 = (32768 : Nat) ∧
    32*32*32*9 = (294912 : Nat) ∧ 32768*59 = (1933312 : Nat) := by decide

end Acoustics
