import Analytics.State
import Analytics.Scenarios

namespace Analytics.Costs
open Analytics.Rel Analytics.Kernels

def bytes (entries width : Nat) := entries * width
theorem payload (groups ratio width : Nat) :
    bytes (groups*ratio) width = ratio * bytes groups width := by
  unfold bytes
  rw [Nat.mul_comm groups ratio,Nat.mul_assoc]

theorem storage :
    bytes 320000000 64 = 20480000000 ∧ bytes 100000 64 = 6400000 ∧
    bytes 320000000 64 = 3200 * bytes 100000 64 ∧
    0 < bytes 100000 64 ∧ bytes 100000 72 = 7200000 ∧
    bytes 320000000 56 = 2800 * bytes 100000 64 ∧
    bytes 320000000 4 = 1280000000 ∧ bytes 10000 8 = 80000 := by decide

theorem footprint (dictionary counts refs log scratch : Nat) :
    bytes 100000 64 ≤ bytes 100000 64 + dictionary + counts + refs + log + scratch := by omega

def visits (size : Nat) : Nat → Nat
  | 0 => 0
  | n+1 => visits size n + size

theorem visits_eq (size calls : Nat) : visits size calls = size*calls := by
  induction calls with
  | zero => simp [visits]
  | succ n ih => rw [visits,ih,Nat.mul_succ]

theorem sweeps :
    visits 320000000 256 = 81920000000 ∧ visits 100000 256 = 25600000 ∧
    visits 160 256 = 40960 ∧ visits 320000000 256 = 2000000*visits 160 256 ∧
    visits 1000 256 = 256000 ∧ visits 500 256 = 128000 ∧
    visits 320000000 1000 = 320000000000 ∧ visits 3 1000 = 3000 ∧
    visits 320000000 10000 = 3200000000000 ∧ visits 2 10000 = 20000 ∧
    visits 100000 10000 = 1000000000 := by
  simp only [visits_eq]
  decide

def products {α : Type} : Bag α → Nat
  | [] => 0
  | _::l => 1 + products l

theorem dot {α : Type} (l : Bag α) : products l = l.length := by
  induction l <;> simp_all [products,Nat.add_comm]

theorem row_bound {α : Type} (p : α → Bool) (l : Bag α) :
    products (sparse p l) ≤ l.length := by
  rw [dot]
  exact List.length_filter_le _ _

def attempts (l r : List Int) := (l.flatMap fun _ => r).length
theorem cross (l r : List Int) : attempts l r = l.length*r.length := by
  induction l with
  | nil => simp [attempts]
  | cons a l ih =>
    simp only [attempts,List.flatMap_cons,List.length_append,List.length_cons] at *
    rw [ih,Nat.succ_mul,Nat.add_comm]

theorem join_bound {α β : Type} (l : List α) (r : List β) (p : α → β → Truth) :
    (directInner p l r).length ≤ l.length*r.length := by
  induction l with
  | nil => simp [directInner]
  | cons a l ih =>
    simp only [directInner,List.flatMap_cons,List.length_append,List.length_map,List.length_cons,
               Nat.succ_mul] at ih ⊢
    have := List.length_filter_le (keeps (p a)) r
    omega

theorem billion :
    visits (1000*1000) 1000 = 1000000000 ∧ visits 4 1000 = 4000 ∧
    visits 1000 1000 = 1000000 ∧ 1000000000 * 23 * 31 < 2^63 := by
  simp only [visits_eq]
  decide

def safe (x : Int) : Prop := -9223372036854775808 ≤ x ∧ x ≤ 9223372036854775807
def allowed (a b : Int) :=
  (b ≤ 0 ∨ a ≤ 9223372036854775807 - b) ∧ (0 ≤ b ∨ -9223372036854775808 - b ≤ a)

theorem checked_add (a b : Int) (h : safe a) : allowed a b ↔ safe (a+b) := by
  unfold allowed safe at *
  omega

theorem retail_terms (g : Nat) :
    let r := Retail.payload g
    r.qty ≤ 7 ∧ r.price ≤ 499 ∧ r.qty*r.price ≤ 3500 ∧ r.bps ≤ 800 := by
  simp only [Retail.payload]
  have q : g%7+1 ≤ 7 := by omega
  have p : 100+g%400 ≤ 499 := by omega
  have hp := Nat.mul_le_mul q p
  omega

/-- Conservative absolute sums for intermediates, including the negative
    intercept, weighted tariff and 1,000 scenario checksum. -/
theorem widths (n gross units : Nat) (hn : n ≤ 320000000)
    (hg : gross ≤ 3500) (hu : units ≤ 7) :
    n*gross*gross < 2^63 ∧ n*gross*10000*4 < 2^63 ∧
    n*gross*20000 < 2^63 ∧ n*20*(255+7) < 2^63 ∧
    (n*units*(1000*1001)+n*gross)*1000 < 2^63 ∧ n*units*2001*1000 < 2^63 := by
  have a := Nat.mul_le_mul hn hg
  have b := Nat.mul_le_mul a hg
  have c := Nat.mul_le_mul hn hu
  omega

theorem scenario (q c p : Int) :
    let m : Scenarios.Model := ⟨q,c⟩
    (q*(p*(p+1)) + (-c)*1, q*(2*p+1)) =
      (Scenarios.value m p,Scenarios.partialPrice m p) := by
  simp only [Scenarios.value, Scenarios.partialPrice,Prod.mk.injEq]
  grind

def year (x : Retail.Row) := decide (0 ≤ x.day ∧ x.day < 365)
def contribution (p : Int) (x : Retail.Row) := (x.qty : Int)*p*(p+1) - gross x

theorem compile_year (l : Bag Retail.Row) (p : Int) :
    applyRow (fun x => x.qty) l * (p*(p+1)) - applyRow gross l =
      applyRow (contribution p) l := by
  induction l with
  | nil => simp [applyRow]
  | cons t l ih =>
    obtain ⟨x,n⟩ := t
    simp only [applyRow,contribution] at *
    grind

theorem compiled {bs : Bag Retail.Row} {xs : List Retail.Row} (h : Represents bs xs) (p : Int) :
    let l := sparse year bs
    let q := applyRow (fun x => x.qty) l
    let c := applyRow gross l
    q * (p*(p+1)) + (-c)*1 = scan year (contribution p) xs ∧
    2*(q*(2*p+1)) = scan year (contribution (p+1)) xs - scan year (contribution (p-1)) xs := by
  simp only [← projection h,← compile_year]
  grind

end Analytics.Costs
