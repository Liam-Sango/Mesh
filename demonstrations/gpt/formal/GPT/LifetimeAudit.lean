import GPT.LifetimeCache

namespace GPT.Lifetime

open GPT.NN GPT.Rewrite GPT.Decoding

/-! Compare like coordinates, even when the number of rows in earlier
    projections differs. Byte slots outside a vector are never selected. -/
namespace Alignment

def special (f : Model) (b : Nat) :=
  match f with
  | .standard => 0
  | .expanded => if b = 0 then 1 else 0
  | .combined => if b = 0 then 3 else 2

def pair (f : Model) (b : Nat) := f = .combined ∧ b = 0
instance (f : Model) (b : Nat) : Decidable (pair f b) := by unfold pair; infer_instance

def qsize (f : Model) (b : Nat) := 96*(96+40*special f b)
def shared (f : Model) (b : Nat) := 2*96*96 + 192 + if pair f b then 0 else 2*96*384
def span (f : Model) (b : Nat) :=
  192 + 2*qsize f b + shared f b + if pair f b then 1664 else 0

def base (f : Model) (b : Nat) :=
  match f with
  | .standard => 49152+110976*b
  | .expanded => if b = 0 then 49152 else 167808+110976*(b-1)
  | .combined => if b = 0 then 49152 else 111104+126336*(b-1)

theorem bounds (f : Model) (b : Nat) (hb : b < 4) :
    base f 0 = 49152 ∧ base f b + span f b = base f (b+1) ∧
    base f 4 + 192 + 1024*f.heads = f.params ∧
    special f b ≤ 3 ∧ 49152 ≤ base f b ∧ base f (b+1) ≤ base f 4 := by
  have hh : b = 0 ∨ b = 1 ∨ b = 2 ∨ b = 3 := by omega
  rcases hh with rfl|rfl|rfl|rfl <;> cases f <;> decide +kernel

/-- The table is relative to the matching Standard block. Read no
    Standard slot for a fresh projection or the two Kronecker maps. -/
def source (f : Model) (b i : Nat) : Option Nat :=
  let n := special f b
  let q := qsize f b
  if i < 192 then some i
  else if i < 192+q then
    if i < 192+96*64*n then none else some (i-96*40*n)
  else if i < 192+q+96*64*n then none
  else if i < 192+2*q+shared f b then some (i-2*96*40*n) else none

theorem region (f : Model) (b i : Nat) :
    (i < 192 → source f b i = some i) ∧
    (i < 96*64*special f b →
      source f b (192+i) = none ∧ source f b (192+qsize f b+i) = none) ∧
    (i < 96*24*(4-special f b) →
      source f b (192+96*64*special f b+i) = some (192+96*24*special f b+i) ∧
      source f b (192+qsize f b+96*64*special f b+i) =
        some (192+96*96+96*24*special f b+i)) ∧
    (i < shared f b →
      source f b (192+2*qsize f b+i) = some (192+2*96*96+i)) ∧
    (pair f b → i < 1664 → source f b (192+2*qsize f b+shared f b+i) = none) := by
  have hn : special f b ≤ 3 := by cases f <;> simp [special] <;> split <;> decide
  have hs : 18624 ≤ shared f b := by unfold shared; split <;> decide
  refine ⟨?_,?_,?_,?_,?_⟩ <;> intro h
  · simp [source,h]
  · unfold source qsize
    constructor <;> dsimp only <;> (repeat' first | rfl | omega | split)
  · unfold source qsize
    constructor <;> dsimp only <;> (repeat' first | omega | split | apply congrArg some)
  · unfold source qsize
    dsimp only
    repeat' first | omega | split | apply congrArg some
  · intro hi
    unfold source qsize
    dsimp only
    repeat' first | rfl | omega | split

def blockAt (f : Model) (i : Nat) :=
  if i < base f 1 then 0 else if i < base f 2 then 1 else if i < base f 3 then 2 else 3

def address (f : Model) (i : Nat) : Option Nat :=
  if i < 49152 then some i
  else if i < base f 4 then
    let b := blockAt f i
    (source f b (i-base f b)).map (base .standard b + ·)
  else if i < base f 4 + 192 then some (base .standard 4 + (i-base f 4))
  else none

theorem dispatch (f : Model) (b i : Nat) (hb : b < 4) (hi : i < span f b) :
    address f (base f b+i) = (source f b i).map (base .standard b + ·) := by
  obtain ⟨_,e,_,_,lo,hi'⟩ := bounds f b hb
  have id : blockAt f (base f b+i) = b := by
    unfold blockAt
    have hh : b = 0 ∨ b = 1 ∨ b = 2 ∨ b = 3 := by omega
    rcases hh with rfl|rfl|rfl|rfl <;> cases f <;> simp [base] at e ⊢ <;> grind
  simp [address,show ¬base f b+i < 49152 by omega,
    show base f b+i < base f 4 by omega,id]

theorem ends (f : Model) (i : Nat) :
    (i < 49152 → address f i = some i) ∧
    (i < 192 → address f (base f 4+i) = some (base .standard 4+i)) ∧
    address f (base f 4+192+i) = none := by
  have h : 49152 ≤ base f 4 := by cases f <;> decide
  simp [address,show ¬base f 4+i < 49152 by omega,show ¬base f 4+192+i < 49152 by omega]
  grind

def aligned (f : Model) (standard : V Nat) (own : V (Fin f.params)) (i : Fin f.params) :=
  match address f i.val with
  | none => own i
  | some j => standard j

theorem safe (f : Model) (i j : Nat) (ok : address f i = some j) :
    j < Model.standard.params := by
  have bound : blockAt f i < 4 := by unfold blockAt; repeat' first | decide | split
  have legal (b k l : Nat) (h : source f b k = some l) : l < 110976 := by
    have upper : shared f b ≤ 92352 := by unfold shared; split <;> decide
    simp only [source,qsize] at h
    grind
  simp only [address] at ok
  change j < 493248
  split at ok
  · cases ok; omega
  · split at ok
    · obtain ⟨k,h,rfl⟩ := Option.map_eq_some_iff.mp ok
      have := legal _ _ _ h
      simp only [base]
      omega
    · split at ok
      · cases ok; rw [show base .standard 4 = 493056 by rfl]; omega
      · contradiction

end Alignment


namespace Control

variable {ρ ι : Type}

def reset (choose : ρ → Bool) (initial trained : V ρ) :=
  fun i => if choose i then initial i else trained i

theorem restore_only (choose : ρ → Bool) (initial trained : V ρ) (i : ρ) :
    (choose i → reset choose initial trained i = initial i) ∧
    (choose i = false → reset choose initial trained i = trained i) ∧
    reset choose trained (reset choose initial trained) i = trained i := by
  cases h : choose i <;> simp [reset,h]

def axisMask {n : Nat} (base head axis : Nat) (i : Fin n) :=
  let lo := base+head*1024+axis*256
  decide (lo ≤ i.val ∧ i.val < lo+256)

theorem mixed_slots (j k : Fin 9) (a b : Fin 4) (u v : Fin 16) :
    factor .combined (Combined.slot j a u v) = true ∧
    (axisMask 490304 k.val b.val (Combined.slot j a u v) ↔ j=k ∧ a=b) := by
  simp [factor,Model.params,Model.heads,axisMask,Combined.slot,
    Fin.ext_iff]
  constructor
  · exact decide_eq_true (by omega)
  · constructor
    · intro h
      have := of_decide_eq_true h
      omega
    · intro h
      exact decide_eq_true (by omega)

theorem expanded_slots (a b : Fin 4) (u v : Fin 16) :
    factor .expanded (wideSlot a u v) = true ∧
    (axisMask 500928 0 b.val (wideSlot a u v) ↔ a=b) := by
  simp [factor,Model.params,Model.heads,axisMask,wideSlot,Fin.ext_iff]
  omega

theorem zero_product {n : Nat} (x : Tensor.Vec n) (a : Fin n) (h : x a = 0) :
    Tensor.prod x = 0 := by
  induction n with
  | zero => exact Fin.elim0 a
  | succ n ih =>
    rw [Tensor.prod]
    cases a using Fin.cases with
    | zero => rw [h,Rat.zero_mul]
    | succ a => rw [ih (Tensor.tl x) a h,Rat.mul_zero]

theorem zero_axis (a : Fin 4) (A : Tensor.Factors 4 16) (z : ∀ u v, A a u v = 0)
    (q k : Tensor.Bundle 4 16) (i j : Tensor.Ix 4 16) :
    Tensor.kron A i j = 0 ∧ Tensor.denseScore A q k = 0 := by
  rw [Tensor.kron_prod,← (Tensor.exact_target A k q).2.1]
  refine ⟨zero_product _ a (z _ _),?_⟩
  unfold Tensor.score
  rw [zero_product _ a,Rat.mul_zero]
  simp [Tensor.transform,Tensor.mv,Tensor.dot,z,Tensor.sum_zero]

/-- Zero the selected 24-channel head contribution before projection.
    All attention probabilities in this layer have already been computed. -/
def mute (head : H) (v : V (H × R)) : V (H × R) :=
  fun i => if i.1 = head then 0 else v i

theorem mute_delta (s : List (H × R)) (O : D → V (H × R)) (head : H)
    (v : V (H × R)) (d : D) :
    mat s O v d - mat s O (mute head v) d =
      total s (fun i => if i.1 = head then O d i * v i else 0) := by
  unfold mat dot
  rw [← total_sub]
  apply total_eq
  intro i _
  by_cases h : i.1 = head <;> simp [mute,h,Rat.sub_self] <;> grind

theorem masked_moments (m : MathOps) (p : Axis ρ) (lock : ρ → Bool) (s : Frame ρ)
    (g : V ρ) (i : ρ) (f : lock i) (u : s.u i = 0) (v : s.v i = 0) :
    (trainStep m p.rows s.step s.w (mask lock g) s.u s.v i).2 = (0,0) := by
  simp [trainStep,adam,ema,Rat.zero_add,u,v,(frozen p id lock (m:=m) s g i f).2]

def drift (s : List ι) (x y : V ι) := total s (fun i => (x i-y i).abs)

theorem compare (s : List ι) (x y : V ι) :
    0 ≤ drift s x y ∧ (drift s x y = 0 ↔ ∀ i ∈ s, x i = y i) := by
  refine ⟨total_nonneg (fun _ _ => Rat.abs_nonneg),?_⟩
  constructor
  · intro h i mem
    have le := total_ge (f:=fun k => (x k-y k).abs) mem (fun _ _ => Rat.abs_nonneg)
    unfold drift at h
    rw [h] at le
    have z := Rat.abs_eq_zero_iff.mp (Rat.le_antisymm le Rat.abs_nonneg)
    grind
  · intro eq
    have all : drift s x y = total s (fun _ => 0) := by
      apply total_eq
      intro i hi
      rw [eq i hi,Rat.sub_self,Rat.abs_zero]
    simp [all,total_const]

theorem paired (s : List ι) (x y : V ι) (ne : s ≠ []) :
    mean s x - mean s y = mean s (fun i => x i - y i) ∧
    (mean s x - mean s y ≤ 1/50 ↔ total s (fun i => x i-y i) ≤ (1/50)*s.length) := by
  have eq : mean s x - mean s y = mean s (fun i => x i-y i) := by
    simp only [mean,total_sub]
    grind
  rw [eq,mean]
  have le := Rat.lt_div_iff (a:=1/50) (b:=total s (fun i => x i-y i)) (width_pos ne)
  exact ⟨rfl, by grind⟩

def adjacent : List Byte → Nat
  | [] | [_] => 0
  | x::y::s => (if x=y then 1 else 0) + adjacent (y::s)

theorem repeats (s : List Byte) :
    adjacent s = ((s.zip s.tail).filter (fun p => p.1 == p.2)).length ∧
    adjacent s ≤ s.length-1 := by
  induction s with
  | nil => simp [adjacent]
  | cons x s ih =>
    cases s with
    | nil => simp [adjacent]
    | cons y s =>
      simp only [List.tail_cons,List.length_cons] at ih
      by_cases h : x = y <;> simp [adjacent,h,ih.1] <;> omega

end Control


theorem activity {ι : Type} (s : List ι) (g : V ι) :
    norm2 s g = total s (fun i => g i * g i) ∧
    (0 < norm2 s g ↔ ∃ i ∈ s, g i ≠ 0) := by
  refine ⟨rfl,?_⟩
  constructor
  · intro pos
    apply Classical.byContradiction
    intro none
    have h : norm2 s g = total s (fun _ => 0) := by
      apply total_eq
      intro i hi
      have e : g i = 0 := by grind
      rw [e,Rat.mul_zero]
    rw [h,total_const,Rat.mul_zero] at pos
    exact (Rat.lt_irrefl pos)
  · rintro ⟨i,hi,ne⟩
    have bound := total_ge (f:=fun j => g j * g j) hi (fun _ _ => square_nonneg _)
    have pos : 0 < g i * g i := by
      rcases (Rat.le_total : 0 ≤ g i ∨ g i ≤ 0) with ge|le
      · exact Rat.mul_pos (by grind) (by grind)
      · have hn : 0 < -g i := by grind
        have h := Rat.mul_pos hn hn
        grind
    unfold norm2 dot; grind


namespace Cost
open GPT.Accounting

/-- Add work once per successful phase. Each live list contains one
    entry for each distinct allocation alive at that sample. -/
abbrev Sample := Nat × List Nat
def tally (acc : Nat × Nat) (x : Sample) :=
  (acc.1+x.1,max acc.2 x.2.sum)

theorem boundary (xs : List Sample) (start peak limit : Nat) :
    let r := xs.foldl tally (start,peak)
    r.1 = start + (xs.map Prod.fst).sum ∧
    (r.2 ≤ limit ↔ peak ≤ limit ∧ ∀ x ∈ xs, x.2.sum ≤ limit) := by
  induction xs generalizing start peak with
  | nil => simp
  | cons x xs ih =>
    rw [List.foldl_cons]
    obtain ⟨a,b⟩ := ih (start+x.1) (max peak x.2.sum)
    simp only [tally,a,b,List.map_cons,List.sum_cons,List.forall_mem_cons,Nat.max_le]
    grind

def serial (q : Window) (num : Nat) :=
  (Tensor.repeatCost q.size num,Tensor.repeatCost (q.count*edges q.len) num)

theorem horizon {ρ : Type} {p : Axis ρ} {m : MathOps} (hm : Signs m) (vocab : Axis C)
    (graph : Graph p) (rnd : Rat → Rat) (lock : ρ → Bool) (h : Header)
    (ok : h.Good) (s : Frame ρ) (v : Valid h s) (as : List Action) :
    let y := run (command hm vocab graph rnd lock h) s as
    let n := (y.2.map updates).sum
    let cost := serial h.batch n
    y.1.step*h.batch.size = s.step*h.batch.size + cost.1 ∧
    2*cost.2 = n*h.batch.count*(h.batch.len*(h.batch.len+1)) ∧
    Tensor.directSlots 4 16 = 4194304*Tensor.localSlots 4 16 ∧
    Tensor.localSlots 4 16 = 1024 := by
  obtain ⟨_,steps,eq,_⟩ := history hm vocab graph rnd lock h ok s v as
  dsimp only [serial]
  rw [steps,eq,Nat.add_mul,Tensor.repeated,Tensor.repeated]
  refine ⟨rfl,?_,Tensor.flagship.2.2.2.2.1,Tensor.flagship.2.2.1⟩
  rw [← triangle,← Nat.mul_assoc _ h.batch.count, Nat.mul_left_comm 2]

theorem shakespeare :
    let q := Window.mk 256 4
    q.Good 1003854 ∧ q.perPass 1003854 = 980 ∧ 1003853 % q.size = 333 ∧
    q.Aligned 1003854 8192 8 360448 ∧ 8192*q.count = 32768 ∧
    serial q 8192 = (8388608,1077936128) ∧
    9*(serial q 8192).2 = 9701425152 ∧ 480*(serial q 8192).1 = 4026531840 ∧
    11*(serial q 8192).1 = 92274688 ∧
    q.advance 1068 0 0 = (1,0) ∧ q.advance 1003854 0 0 = (0,1024) := by
  simp only [serial,Tensor.repeated,ScheduleCost.limits.1]
  decide +kernel

theorem witness :
    let q := Window.mk 4 4
    q.Good 35 ∧ q.perPass 35 = 2 ∧ q.Aligned 35 4 2 0 ∧
    ¬q.Aligned 35 0 0 19 ∧ serial q 4 = (64,160) ∧
    2*(serial q 4).2 + 4*edges 4 = 360 ∧
    serial ⟨256,4⟩ 1 = (1024,131584) := by
  simp only [serial,Tensor.repeated,ScheduleCost.limits.1]
  decide +kernel

def imageBytes (count prompt : Nat) :=
  (96+prompt+(4+8+8)*count+32,24+prompt+4*count+32)

theorem files (count prompt : Nat) :
    (imageBytes count prompt).1 = (imageBytes count prompt).2 + 72 + 16*count ∧
    imageBytes 501952 3 = (10039171,2007867) ∧
    imageBytes 499520 3 = (9990531,1998139) := by
  refine ⟨?_,by decide⟩
  unfold imageBytes
  dsimp only
  omega

end Cost

end GPT.Lifetime
