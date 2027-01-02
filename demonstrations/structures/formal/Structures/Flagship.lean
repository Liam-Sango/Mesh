import Structures.Updates

namespace Structures

-- The bridge's load and probe are both b. The one-coordinate Schur
-- stiffness a is the reciprocal of the full unit-load flexibility.
def linearRead (p q d : Rat) := p + q/d
def scaledShape {ι : Type} (w : V ι) (a y : Rat) : V ι :=
  ax w (a*y-1) w

theorem reciprocal (a h t : Rat) (base : a*h = 1) (safe : a+t ≠ 0) :
    linearRead 0 h (1+t*h) = 1/(a+t) := by
  have nz : 1+t*h ≠ 0 := by
    intro z
    have e := congrArg (fun r => r*a) z
    have p : t*h*a = t := by rw [Rat.mul_assoc,Rat.mul_comm h,base,Rat.mul_one]
    grind
  have v := division h _ nz
  have y := division 1 _ safe
  have eq : h/(1+t*h)*(1+t*h) = (1/(a+t))*(1+t*h) := by
    rw [v]
    calc
      _ = (1/(a+t)*(a+t))*h := by rw [y]; grind
      _ = _ := by rw [Rat.mul_assoc]; congr 1; grind
  have e := congrArg (fun x => x / (1+t*h)) eq
  simpa only [Rat.mul_div_cancel nz,linearRead,Rat.zero_add] using e

theorem bridge {ι : Type} (s : List ι) (A : Op ι ι) (w b : V ι)
    (lin : Lin A) (solved : A w = b) (a t : Rat)
    (base : a*dot s b w = 1) (safe : a+t ≠ 0) :
    let y := linearRead 0 (dot s b w) (1+t*dot s b w)
    dot s b (scaledShape w a y) = y ∧
    edited s A b t (scaledShape w a y) = b := by
  dsimp only
  rw [reciprocal a _ t base safe]
  have h : dot s b (scaledShape w a (1/(a+t))) = 1/(a+t) := by
    unfold scaledShape
    rw [dot_ax]
    have z := congrArg (fun x => x*(1/(a+t))) base
    grind
  refine ⟨h,?_⟩
  unfold edited
  rw [h]
  unfold scaledShape
  rw [lin,solved]
  funext i
  have h1 := division 1 _ safe
  unfold ax
  grind

theorem same_as_full {ι : Type} (s : List ι) (A : Op ι ι) (w b x : V ι)
    (lin : Lin A) (solved : A w = b) (a t : Rat)
    (base : a*dot s b w = 1) (safe : a+t ≠ 0)
    (pos : PD s (edited s A b t)) (direct : edited s A b t x = b) :
    dot s b x = linearRead 0 (dot s b w) (1+t*dot s b w) := by
  have hl : Lin (edited s A b t) := by
    intro p r q
    unfold edited
    rw [lin,dot_ax]
    funext i
    unfold ax
    grind
  obtain ⟨probe,complete⟩ := bridge s A w b lin solved a t base safe
  rw [unique hl pos (direct.trans complete.symm)]
  exact probe

-- Each sign selects one add or subtract. Negative contributions
-- are recorded with their signs already attached.
def accumulate (d : Rat) : List Rat → Rat
  | [] => d
  | a::xs => accumulate (d+a) xs

theorem fold_value (xs : List Rat) (d : Rat) :
    accumulate d xs = d + xs.sum := by
  induction xs generalizing d with
  | nil => simp [accumulate,Rat.add_zero]
  | cons a l ih => rw [accumulate,ih,List.sum_cons]; grind

theorem encoded (xs : List Rat) (h : Rat) :
    accumulate 1 (xs.map fun x => h*x) = 1+xs.sum*h := by
  rw [fold_value]
  have eq := scaled xs id h
  simp only [total,id,List.map_id_fun] at eq
  rw [eq,Rat.mul_comm h]

-- The low end is -4095/512. Advancing a binary code increases
-- the physical stiffness by 2/512. No offset rounding is allowed.
def delta (i : Nat) : Rat := (2*(i:Rat)-4095)/512

theorem safe_grid (i : Nat) (a : Rat) (ha : 9 < a) :
    0 < a + delta i ∧ 0 < 18 + delta i := by
  have hn : 0 ≤ (i:Rat) := by exact Rat.natCast_nonneg
  have h := division (2*(i:Rat)-4095) 512 (by decide)
  unfold delta
  constructor <;> grind

theorem grid_unique (i j : Nat) (same : delta i = delta j) : i = j := by
  have a := division (2*(i:Rat)-4095) 512 (by decide)
  have b := division (2*(j:Rat)-4095) 512 (by decide)
  unfold delta at same
  have eq : (i:Rat) = j := by grind
  exact Rat.natCast_inj.mp eq

theorem station_counts :
    2*(512+1) = 1026 ∧ 2*512+513+2*512 = 2561 ∧
    2*1026-(65+1) = 1986 ∧ 64*6*2*4 = 3072 ∧ 2^12 = 4096 := by decide

theorem guided_fixture :
    let h : Rat := 3/8
    let q := fun t => 2 + correction t 1 h * (1/4)
    q 0 = 2 ∧ q 4 = 8/5 ∧ q (-2) = 4 := by decide +kernel

-- Least significant sign first, with magnitudes 1/512,2/512,...
def unsigned : List Bool → Nat
  | [] => 0
  | b::bs => (if b then 1 else 0)+2*unsigned bs

def picks (scale : Rat) : List Bool → List Rat
  | [] => []
  | b::bs => (if b then scale else -scale)::picks (2*scale) bs

theorem sign_bits (bs : List Bool) (a : Rat) :
    (picks a bs).sum = a*(2*(unsigned bs:Rat) + 1 - (2:Rat)^bs.length) := by
  induction bs generalizing a with
  | nil => simp only [picks,List.sum_nil,unsigned,List.length_nil,Rat.pow_zero]; grind
  | cons b bs ih =>
    simp only [picks,List.sum_cons,ih,unsigned,List.length_cons,Rat.pow_succ]
    cases b <;> simp <;> grind

theorem coded (bs : List Bool) (len : bs.length = 12) :
    (picks (1/512) bs).sum = delta (unsigned bs) := by
  rw [sign_bits,len]
  have pow : (2:Rat)^12 = 4096 := by decide
  rw [pow]
  unfold delta
  have h := division (2*(unsigned bs:Rat)-4095) 512 (by decide)
  have eq : (1:Rat)/512*512 = 1 := division 1 512 (by decide)
  grind

theorem read_bridge {ι : Type} (s : List ι) (A : Op ι ι) (w b x : V ι)
    (lin : Lin A) (solved : A w = b) (a : Rat) (ha : 9 < a)
    (base : a*dot s b w = 1) (bs : List Bool) (len : bs.length = 12)
    (pos : PD s (edited s A b (delta (unsigned bs))))
    (direct : edited s A b (delta (unsigned bs)) x = b) :
    dot s b x = linearRead 0 (dot s b w)
      (accumulate 1 ((picks (1/512) bs).map fun t => dot s b w*t)) := by
  rw [encoded,coded bs len]
  have h := (safe_grid (unsigned bs) a ha).1
  exact same_as_full s A w b x lin solved a _ base (by grind) pos direct

end Structures
