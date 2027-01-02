import Structures.Certification

namespace Structures
variable {ι : Type}

-- One lattice bisection. Endpoints are tick counts times the unit step.
-- An odd number of ticks can leave one extra tick in twice the new width.
theorem root_step (a l m u step : Rat)
    (bounds : 0 ≤ l ∧ l ≤ m ∧ m ≤ u)
    (squares : l*l ≤ a ∧ a ≤ u*u)
    (middle : -step ≤ 2*m-l-u ∧ 2*m-l-u ≤ step) :
    let p := if m*m < a then m else l
    let q := if m*m < a then u else m
    l ≤ p ∧ p ≤ q ∧ q ≤ u ∧ p*p ≤ a ∧ a ≤ q*q ∧
      brackets a p q ∧ 2*(q-p) ≤ u-l+step := by
  dsimp only
  split
  · have h := root_cut a m u (by grind) (by grind)
    grind
  · have h := root_cut a l m (by grind) (by grind)
    grind

theorem ticks (lo hi : Nat) (room : lo + 1 < hi) :
    let m := lo + (hi-lo)/2
    lo < m ∧ m < hi ∧ 2*(hi-m) ≤ hi-lo+1 ∧ 2*(m-lo) ≤ hi-lo+1 := by
  dsimp only
  omega

-- Rank by elementary elimination. Swapping the same coordinates of both
-- axes is reversible. So is the shear on each side of the pivot block.
def shear (b : V ι) (xy : Rat × V ι) : Rat × V ι :=
  (xy.1, ax xy.2 xy.1 b)

theorem shear_inverse (b : V ι) (xy : Rat × V ι) :
    shear (fun i => -b i) (shear b xy) = xy := by
  apply Prod.ext
  · rfl
  · funext i
    simp only [shear,ax]
    grind

def shift (s : List ι) (b : V ι) (xy : Rat × V ι) : Rat × V ι :=
  (xy.1 + dot s b xy.2, xy.2)

theorem shift_inverse (s : List ι) (b : V ι) (xy : Rat × V ι) :
    ((shift s b xy).1 - dot s b (shift s b xy).2, (shift s b xy).2) = xy := by
  simp only [shift]
  grind

-- r is the original off-diagonal divided by the positive pivot a.
-- The first coordinate becomes independent, leaving a Schur complement.
theorem rank_split (s : List ι) (a : Rat) (r : V ι) (D : Op ι ι)
    (x : Rat) (y : V ι) :
    let tail := ax (D y) (-(a*dot s r y)) r
    let original := (a*x + a*dot s r y, ax (D y) (a*x) r)
    original = shear r (a*(shift s r (x,y)).1,tail) := by
  dsimp only [shear,shift]
  apply Prod.ext
  · dsimp only; grind
  · funext i
    simp only [ax]
    grind

theorem pivot_kernel (s : List ι) (a : Rat) (pos : 0 < a) (r : V ι) (D : Op ι ι)
    (x : Rat) (y : V ι) :
    (a*x + a*dot s r y = 0 ∧ ax (D y) (a*x) r = (fun _ => 0)) ↔
    (x = -dot s r y ∧ ax (D y) (-(a*dot s r y)) r = (fun _ => 0)) := by
  constructor
  · rintro ⟨eq,h⟩
    have hmul : a*(x+dot s r y) = 0 := by grind
    have neg : x = -dot s r y := by
      have z := congrArg (fun t => t/a) hmul
      rw [Rat.mul_comm, Rat.mul_div_cancel (show a ≠ 0 by grind)] at z
      grind
    rw [neg,Rat.mul_neg] at h
    exact ⟨neg,h⟩
  · rintro ⟨eq,h⟩
    rw [eq,Rat.mul_neg]
    exact ⟨by grind,h⟩

-- A zero residual block leaves every remaining coordinate free.
theorem rank_tail (p f : Nat) : (p+f)-f = p := by omega

-- A left-looking visit adds one multiplication per strict factor entry.
theorem s67_work (cols : List Nat) :
    (cols.map (fun k => k + 2*triangle k + k)).sum = factor_work cols + cols.sum := by
  induction cols with
  | nil => rfl
  | cons k rest ih =>
    simp only [factor_work,List.map_cons,List.sum_cons] at ih ⊢
    omega

-- Store one matrix, the response columns, then output all private
-- coordinates. The b+1 right sides include one physical load.
def interior_work (cols : List Nat) (b : Nat) :=
  factor_work cols + cols.sum + (b+1)*solveCost cols + 2*b*cols.length*(b+1)

theorem guided_work :
    2*interior_work [0] 1 + solveCost [0] + 2*2*1 = 17 ∧
    4*4 = 16 ∧ 1+2*(1+1+1) = 7 := by decide

def build_count (dirty : List Bool) := (dirty.filter id).length

theorem leaf_work :
    build_count [true,true,true,true, true,false,false,false,
      false,true,false,false, true,true,false,false] = 8 ∧
    build_count [true,true, true,false, true,false, true,false] = 5 := by decide

-- Count actual T08 local key changes from a cold start. The separate
-- link branch retires both entries and requires a fresh three-row solve.
def splitBuilds (states : List (Nat × Nat)) :=
  (states.zip (none :: states.map some)).foldl (fun total (key,old) =>
    total + (if old.map Prod.fst = some key.1 then 0 else 1) +
      (if old.map Prod.snd = some key.2 then 0 else 1)) 0

theorem link_work :
    splitBuilds [(2,2),(6,2),(6,6),(2,6),(2,2),(0,2),(0,0),(2,2)] = 10 ∧
    factor_work [2,1,0] = 11 ∧ factor_work [2,1,0] + [2,1,0].sum = 14 ∧
    solveCost [2,1,0] = 15 ∧ splitBuilds [(6,2)] = 2 := by decide

-- Two T22 study/application pairs, three additional cold studies
-- and three successful named applications (B, W and N).
theorem decision_work :
    let jobs := 2*(11+1)+3*11+3
    jobs = 60 ∧ jobs*(factor_work [1,0] + [1,0].sum) = 240 ∧
      jobs*solveCost [1,0] = 360 := by decide

theorem coupled_storage (n r : Nat) :
    n*n + n*r + n*r + r*r + n + n*r + n =
      n*n + 3*n*r + r*r + 2*n := by grind

theorem guided_comparison :
    factor_work [1,1,0] + [1,1,0].sum = 8 ∧
    solveCost [1,1,0] = 11 ∧
    (8+11) + 4096*(14+1+3) = 73747 ∧
    4096*(6+11) = 69632 := by decide

-- Decompose the descriptor construction and retain the three separate
-- comparison boundaries (one read, all fields, and preparation).
def port_setup (k : Nat) :=
  1 + (2 + 4 + 1 + 2 + 2*k + 2) + 4

theorem connected_count :
    port_setup 12 = 40 ∧
    8 + 11 + port_setup 12 + 4096*(14+1+3) = 73787 ∧
    4096*(1+6+11) = 73728 ∧
    4*(1+3)*2*(1+1) = 64 ∧
    4*3 = 12 ∧ 4*2 = 8 ∧
    4^2 + 3*4*2 + 2^2 + 2*4 = 52 := by decide

end Structures
