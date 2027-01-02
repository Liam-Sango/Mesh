import Analytics.Retail

namespace Analytics.Kernels
open Analytics.Rel
open Analytics.Retail (Row)
variable {α β : Type}

/-- One output row of a sparse integer incidence matrix. Carry the
    column's payload as a label. Zeros are absent. -/
def sparse (p : α → Bool) (bs : Bag α) :=
  bs.filter fun t => p t.1 && t.2 != 0

def applyRow (f : α → Int) : Bag α → Int
  | [] => 0
  | (a,n)::rest => n*f a + applyRow f rest

def scan (p : α → Bool) (f : α → Int) (xs : List α) :=
  ((xs.filter p).map f).sum

theorem make_row (p : α → Bool) (f : α → Int) (bs : Bag α) :
    applyRow f (sparse p bs) =
      weightedTotal (project f (select (fun x => some (p x)) bs)) := by
  induction bs with
  | nil => rfl
  | cons a l ih =>
    obtain ⟨a,n⟩ := a
    cases h : p a <;> cases n <;>
      simp [sparse,applyRow,weightedTotal,project,select,keeps,h] at ih ⊢ <;> grind

theorem projection {bs : Bag α} {xs : List α} (h : Represents bs xs)
    (p : α → Bool) (f : α → Int) :
    applyRow f (sparse p bs) = scan p f xs := by
  rw [make_row]
  have e := ((h.select (fun x => some (p x))).project f).total
  have hp : keeps (fun x => some (p x)) = p := by funext x; simp [keeps]
  simpa [hp,scan] using e

def live (k : Nat) (r : Row) : Bool :=
  decide (0 ≤ r.day ∧ r.day < 365 ∧ 25*r.region+r.category = k)
def gross (r : Row) := (r.qty : Int)*r.price
def price (p : Int) (r : Row) := gross r * (10000 - r.bps - p)

def response (line : Bag Row) (p : Int) :=
  let b := applyRow gross line
  (applyRow (price 0) line - 10000*b) * 1 + b * (10000-p)

theorem prepared (line : Bag Row) (p : Int) :
    response line p = applyRow (price p) line := by
  induction line with
  | nil => simp [response,applyRow]
  | cons t l ih =>
    obtain ⟨a,n⟩ := t
    simp only [response,applyRow,price] at ih ⊢
    grind

theorem report {bs : Bag Row} {xs : List Row} (h : Represents bs xs)
    (k : Nat) (p : Int) :
    let line := sparse (live k) bs
    response line p = scan (live k) (price p) xs ∧
    applyRow gross line = scan (live k) gross xs ∧
    applyRow (fun _ => 1) line = scan (live k) (fun _ => 1) xs ∧
    applyRow (fun x => gross x * gross x) line =
      scan (live k) (fun x => gross x * gross x) xs :=
  ⟨(prepared _ p).trans (projection h _ _),projection h _ _,projection h _ _,projection h _ _⟩

/-- Entry to the actual 320M-row report, even when p varies. -/
theorem flagship (gs whole : List Nat)
    (g : gs = List.range 100000) (w : whole = List.range 320000000)
    (k : Nat) (p : Int) :
    response (sparse (live k) (project Retail.payload (Retail.dictionary gs))) p =
    scan (live k) (price p) ((whole.map Retail.owner).map Retail.payload) :=
  (report ((Retail.exact_bag gs whole g w).project Retail.payload) k p).1

theorem adaptive [DecidableEq β] {bs : Bag α} {xs : List α}
    (h : Represents bs xs) (key : α → β) (cost : β → Int) :
    weightedTotal (project cost (coalesce (project key bs))) =
    (xs.map (fun x => cost (key x))).sum := by
  simpa [Function.comp_def] using ((h.project key).coalesce.project cost).total

def code (x : Row) := 8*x.region + x.band
def tariff (p : Int) (k : Nat) := ((k/8 : Nat) + (1 : Int))*(p+(k%8 : Nat))
theorem tariff_ok (x : Row) (h : x.band < 8) (p : Int) :
    tariff p (code x) = ((x.region : Int)+1)*(p+x.band) := by
  have a : code x / 8 = x.region := by unfold code; omega
  have b : code x % 8 = x.band := by unfold code; omega
  rw [tariff,a,b]

/-- Safe projection depends on an expression factoring through its key.
    Any distinguishing pair is a certificate against reuse. -/
theorem reject {key : α → β} {f : α → Int} {x y : α}
    (hk : key x = key y) (diff : f x ≠ f y) :
    ¬ ∃ g : β → Int, ∀ a, f a = g (key a) := by
  rintro ⟨g,h⟩
  exact diff (by rw [h x,h y,hk])

theorem reject_id :
    ¬ ∃ g : Nat → Int, ∀ i, (if i = 0 then (1 : Int) else 0) = g (Retail.owner i) :=
  reject (f:=fun i => if i=0 then 1 else 0) Retail.split_needed.1 (by decide)

/-- Direct product over matching occurrences in one key bucket. -/
def pairs (l r : List Int) :=
  (l.flatMap fun a => r.map (fun b => a*b)).sum

theorem one_side (a : Int) (r : List Int) :
    (r.map (fun b => a*b)).sum = a*r.sum := by
  induction r with
  | nil => simp
  | cons b r ih => simp [ih,Int.mul_add]

theorem factor (l r : List Int) : pairs l r = l.sum*r.sum := by
  induction l with
  | nil => simp [pairs]
  | cons a l ih =>
    simp only [pairs,List.flatMap_cons,List.sum_append,one_side,List.sum_cons] at *
    grind

def join (ks : List α) (l r : α → List Int) :=
  (ks.map fun k => pairs (l k) (r k)).sum
def endpoint (ks : List α) (l r : α → Int) :=
  (ks.map fun k => l k*r k).sum

theorem composition (ks : List α) (l r : α → List Int) :
    join ks l r = endpoint ks (fun k => (l k).sum) (fun k => (r k).sum) := by
  simp only [join,endpoint,factor]

theorem occurrences (xs : List α) :
    (xs.map (fun _ => (1 : Int))).sum = (xs.length : Int) := by
  induction xs <;> simp_all <;> omega

/-- A two-column CSR row. Column 0 multiplies one, column 1 the
    remaining payable points. Omit each zero independently. -/
def coefficients (a b : Int) : List (Nat × Int) :=
  (if a = 0 then [] else [(0,a)]) ++ (if b = 0 then [] else [(1,b)])

def discount (line : Bag Row) (p : Int) :=
  let h := applyRow gross line
  let entries := coefficients (applyRow (price 0) line - 10000*h) h
  (entries.map fun t => t.2 * (if t.1 = 0 then 1 else 10000-p)).sum

theorem sparse_prepared (line : Bag Row) (p : Int) :
    discount line p = response line p := by
  simp only [discount,response]
  generalize applyRow (price 0) line - 10000 * applyRow gross line = a
  generalize applyRow gross line = b
  by_cases ha : a = 0 <;> by_cases hb : b = 0 <;> simp [coefficients,ha,hb]

/-- All four measures share presence in M04. The two exact moment
    ratios use the returned count, never an internal zero denominator. -/
def emit (dense : Bool) (k : Nat) (n h b v : Int) :
    Option (Nat × Int × Option (Int × Int × Int)) :=
  if n = 0 then (if dense then some (k,0,none) else none)
  else some (k,n,some (h,b,v))

def annual (dense : Bool) (p : Int) (bs : Bag Row) (k : Nat) :=
  let line := sparse (live k) bs
  emit dense k (applyRow (fun _ => 1) line) (applyRow gross line)
    (applyRow (fun x => gross x * gross x) line) (discount line p)

def directAnnual (dense : Bool) (p : Int) (xs : List Row) (k : Nat) :=
  let ys := xs.filter (live k)
  if ys.isEmpty then (if dense then some (k,(0 : Int),none) else none)
  else some (k,(ys.length : Int),some ((ys.map gross).sum,
    (ys.map (fun x => gross x * gross x)).sum,(ys.map (price p)).sum))

theorem annual_rows {bs : Bag Row} {xs : List Row} (h : Represents bs xs)
    (ks : List Nat) (dense : Bool) (p : Int) :
    ks.filterMap (annual dense p bs) = ks.filterMap (directAnnual dense p xs) := by
  have eq : annual dense p bs = directAnnual dense p xs := by
    funext k
    simp only [annual,directAnnual,sparse_prepared,(report h k p).1,projection h,
      scan,occurrences,emit]
    cases xs.filter (live k) <;> simp <;> omega
  rw [eq]

theorem tariff_join {bs : Bag Row} {xs : List Row} (h : Represents bs xs)
    (ks : List Nat) (fee : Nat → Int) :
    endpoint ks (fun k => response (sparse (live k) bs) 0) fee =
      join ks (fun k => (xs.filter (live k)).map (price 0)) (fun k => [fee k]) := by
  rw [composition]
  simp only [endpoint, (report h _ 0).1, scan, List.sum_singleton]

/-- The independent three-axis witness. A and B share the middle key.
    Evaluate the joined table explicitly or eliminate the two ends. -/
def both (f : Bool → Int) := f false + f true
def enumerate (a b : Bool → Bool → Int) :=
  both fun x => both fun y => both fun z => a x y * b y z
def omitEnds (a b : Bool → Bool → Int) :=
  both fun y => both (fun x => a x y) * both (b y)

theorem eliminate (a b : Bool → Bool → Int) :
    enumerate a b = omitEnds a b := by
  unfold enumerate omitEnds both
  grind

theorem rank_one (x y z : Bool → Int) :
    enumerate (fun i j => x i*y j) (fun _ k => z k) = both x*both y*both z := by
  unfold enumerate both
  grind

inductive Diagram where
  | leaf (v : Int)
  | test (level : Nat) (a b : Diagram)

def eval (x : Nat → Bool) : Diagram → Int
  | .leaf v => v
  | .test i a b => if x i then eval x b else eval x a

def coords (x y z : Bool) (i : Nat) := if i=0 then x else if i=1 then y else z
def branch (i : Nat) (f : Bool → Int) : Diagram :=
  .test i (.leaf (f false)) (.leaf (f true))
def shop (a : Bool → Bool → Int) : Diagram := .test 0 (branch 1 (a false)) (branch 1 (a true))

theorem diagrams (a : Bool → Bool → Int) (b : Bool → Int) (x y z : Bool) :
    eval (coords x y z) (shop a) * eval (coords x y z) (branch 2 b) = a x y * b z := by
  cases x <;> cases y <;> cases z <;> rfl

theorem cohorts :
    let h := fun (u : Int) => enumerate (fun x y => (if x then 3 else u)*(if y then 2 else 1))
      (fun _ z => if z then 4 else 1)
    h 2 = 75 ∧ h 0 = 45 := by decide

end Analytics.Kernels
