import GPT.Retained

/- M16. Host scalar refinement after a public enclosure. The integer
   algorithm, the wide recomputation and the first enclosure can have
   different evaluation orders. Only the first enclosure is mandatory. -/
namespace GPT.Refinement
open GPT.Numerics GPT.Tensor

def gap (x y : Rat) := if x ≤ y then y-x else x-y

def scaled (a : Box) (l h prev next : Rat) : Box :=
  ⟨if l*256 = a.lo then l else prev, if h*256 = a.hi then h else next⟩

/-- l,h are the two nearest binary64 quotients. Test their exact
    rescaling. On mismatch one outward neighbour suffices, even when
    the quotient rounded to zero. Compare each distance only against
    that neighbour, which is representable by construction. -/
theorem scale_box {x : Rat} {a : Box} (src : Inside a x)
    (l h prev next : Rat) (lower : prev < l) (upper : h < next)
    (nearL : gap (a.lo/256) l ≤ gap (a.lo/256) prev)
    (nearH : gap (a.hi/256) h ≤ gap (a.hi/256) next) :
    Inside (scaled a l h prev next) (x/256) := by
  have left : prev ≤ a.lo/256 := by unfold gap at nearL; grind
  have right : a.hi/256 ≤ next := by unfold gap at nearH; grind
  have left' := Rat.mul_le_mul_of_nonneg_right left (by decide : (0 : Rat) ≤ 256)
  have right' := Rat.mul_le_mul_of_nonneg_right right (by decide : (0 : Rat) ≤ 256)
  rw [Rat.div_mul_cancel (by decide : (256 : Rat) ≠ 0)] at left' right'
  have eq := Rat.div_mul_cancel (a:=x) (by decide : (256 : Rat) ≠ 0)
  unfold Inside at *
  dsimp only [scaled]
  split <;> split <;> grind

def joint (a b : Box) : Box :=
  ⟨if a.lo ≤ b.lo then b.lo else a.lo, if a.hi ≤ b.hi then a.hi else b.hi⟩

def common (ρ : Rat → Rat) (limit : Rat) (a : Box) : Prop :=
  -limit ≤ a.lo ∧ a.hi ≤ limit ∧ ρ a.lo = ρ a.hi

instance (ρ : Rat → Rat) (limit : Rat) (a : Box) : Decidable (common ρ limit a) := by
  unfold common
  infer_instance

instance (a : Box) (z : Rat) : Decidable (Inside a z) := by
  unfold Inside
  infer_instance

def select (ρ : Rat → Rat) (limit : Rat) (a b : Box) (z : Rat) : Option Rat :=
  if common ρ limit a then some (ρ a.lo)
  else if (joint a b).hi < (joint a b).lo then none
  else if common ρ limit (joint a b) then some (ρ (joint a b).lo)
  else if Inside a z ∧ -limit ≤ z ∧ z ≤ limit then some (ρ z) else none

theorem selected (ρ : Rat → Rat) (mono : Monotone ρ) {a b : Box} {x z limit : Rat}
    (coarse : Inside a x) (fine : Inside b x) (exactValue : z = x)
    (domain : -limit ≤ x ∧ x ≤ limit) :
    select ρ limit a b z = some (ρ x) ∧ a.lo - ρ x ≤ x - ρ x ∧ x - ρ x ≤ a.hi - ρ x := by
  have h : Inside (joint a b) x := by
    unfold Inside joint at *
    dsimp
    split <;> split <;> grind
  have h' : ¬ (joint a b).hi < (joint a b).lo := by unfold Inside at h; grind
  constructor
  · unfold select
    split
    · rename_i ok
      rw [certify coarse ρ mono ok.2.2]
    split
    · rename_i ok
      rw [certify h ρ mono ok.2.2]
    rw [exactValue, ite_eq_left ⟨coarse,domain⟩]
  · unfold Inside at coarse
    grind

theorem disjoint (ρ : Rat → Rat) (limit : Rat) (a b : Box) (z : Rat)
    (need : ¬ common ρ limit a) (bad : (joint a b).hi < (joint a b).lo) :
    select ρ limit a b z = none := by rw [select,ite_eq_right need,ite_eq_left bad]

/-- A wider term first brackets a*b, then uses the sign of the third
    scalar. Summation uses Retained.replay_sound, products Numerics.corners. -/
theorem triple {a b x : Rat} {p q : Box} (m : Inside p (a*b))
    (l : Inside q (p.lo*x)) (h : Inside q (p.hi*x)) : Inside q (a*b*x) :=
  between _ _ _ _ m q l h

/-- The numerator has a fixed, shared denominator at a sum.
    Multiplication adds the numbers of fractional bits. -/
def unit (s : Nat) := (1/2 : Rat)^s
def val (s : Nat) (n : Int) := (n : Rat)*unit s

theorem units (s t : Nat) : unit (s+t) = unit s * unit t := by
  unfold unit
  induction t with
  | zero => simp [Rat.pow_zero]
  | succ t ih => rw [Nat.add_succ,Rat.pow_succ,ih,Rat.pow_succ _ t,Rat.mul_assoc]

theorem shifted (m : Int) (s k : Nat) : val (s+k) (m*2^k) = val s m := by
  unfold val
  rw [units, Rat.intCast_mul, Rat.intCast_pow]
  have h : (2:Rat)^k * unit k = 1 := by
    unfold unit
    induction k with
    | zero => simp [Rat.pow_zero]
    | succ k ih =>
      rw [Rat.pow_succ,Rat.pow_succ _ k]
      grind
  rw [Rat.intCast_ofNat]
  grind

theorem product (s t : Nat) (a b : Int) :
    val (s+t) (a*b) = val s a * val t b := by
  unfold val
  rw [units, Rat.intCast_mul]
  grind

def isum {n : Nat} (a : Fin n → Int) : Int :=
  match n with
  | 0 => 0
  | _+1 => a 0 + isum (tl a)

def iprod {n : Nat} (a : Fin n → Int) : Int :=
  match n with
  | 0 => 1
  | _+1 => a 0 * iprod (tl a)

theorem total {n : Nat} (s : Nat) (a : Fin n → Int) :
    val s (isum a) = sum (fun i => val s (a i)) := by
  induction n with
  | zero => simp [isum,val,sum]
  | succ n ih =>
    rw [isum,sum,show sum (tl (fun i => val s (a i))) = val s (isum (tl a)) from (ih (tl a)).symm]
    unfold val
    rw [Rat.intCast_add,Rat.add_mul]

theorem axes {n : Nat} (s : Nat) (a : Fin n → Int) :
    val (n*s) (iprod a) = prod (fun i => val s (a i)) := by
  induction n with
  | zero => simp [iprod,val,unit,prod,Rat.pow_zero]
  | succ n ih =>
    rw [iprod,prod,Nat.succ_mul,Nat.add_comm,product,ih]

theorem expanded {n d : Nat} (ws xs : Nat) (A : Fin d → Fin n → Fin n → Int)
    (q k : Fin d → Fin n → Int) :
    val (d*(ws+xs+xs)+8)
      (iprod fun a => isum fun i => isum fun j => A a i j * q a i * k a j) =
    denseScore (fun a i j => val ws (A a i j))
      (fun a i => val xs (q a i)) (fun a i => val xs (k a i)) := by
  rw [← score_eq,score]
  have scale (s : Nat) (m : Int) : val (s+8) m = 1/256 * val s m := by
    unfold val
    rw [units,show unit 8 = 1/256 by decide +kernel]
    grind
  rw [scale,axes]
  congr 1
  apply congrArg prod
  funext a
  simp only [total, product, dot, transform, mv, ← sum_scale]
  exact sum_congr (fun i => sum_congr (fun j => by grind))

theorem structured {r a b c e : Nat} (ws xs : Nat)
    (A : Fin r → Fin c → Fin a → Int) (B : Fin r → Fin e → Fin b → Int)
    (X : Fin a → Fin b → Int) (u : Fin c) (v : Fin e) :
    val (ws+ws+xs)
      (isum fun t => isum fun i => isum fun j => A t u i * B t v j * X i j) =
    denseFFN (fun t i j => val ws (A t i j)) (fun t i j => val ws (B t i j))
      (fun i j => val xs (X i j)) u v := by
  rw [← ffn_eq]
  simp only [total,product,ffn,matSum,term_eq]

/-- Arithmetic envelopes apply to every prefix, including partial sums
    of opposite signs. The strict per-term bound propagates when n>0. -/
theorem sum_bound {n : Nat} (a : Fin n → Int) (b : Nat)
    (h : ∀ i, (a i).natAbs ≤ b) : (isum a).natAbs ≤ n*b := by
  induction n with
  | zero => simp [isum]
  | succ n ih =>
    rw [isum,Nat.succ_mul,Nat.add_comm (n*b)]
    exact Nat.le_trans (Int.natAbs_add_le ..)
      (Nat.add_le_add (h 0) (ih (tl a) (fun i => h i.succ)))

theorem prod_bound {n : Nat} (a : Fin n → Int) (b : Nat)
    (h : ∀ i, (a i).natAbs ≤ b) : (iprod a).natAbs ≤ b^n := by
  induction n with
  | zero => simp [iprod]
  | succ n ih =>
    rw [iprod,Int.natAbs_mul,Nat.pow_succ,Nat.mul_comm (b^n)]
    exact Nat.mul_le_mul (h 0) (ih (tl a) (fun i => h i.succ))

/-- The 24-bit and 53-bit frexp significands are shifted by e-p+s.
    A score input is at most one, a map input can reach DBL_MAX. -/
theorem encoding (ew ex : Int) (w : -148 ≤ ew ∧ ew ≤ 128)
    (x : -1073 ≤ ex ∧ ex ≤ 1024) :
    0 ≤ ew-24+172 ∧ ew-24+172+24 ≤ 300 ∧
    0 ≤ ex-53+1126 ∧ ex-53+1126+53 ≤ 2150 := by omega

theorem capacity :
    4*(172+1126+1126)+8 = (9704 : Nat) ∧ 172+172+1126 = (1470 : Nat) ∧
    256*((2^300-1)*2^1126*2^1126) < (2^32 : Nat)^80 ∧
    ((2^32)^80-1)^4 < (2^32 : Nat)^320 ∧
    768*((2^300-1)^2*(2^2150-1)) < (2^32 : Nat)^87 ∧
    9704+128 ≤ 32*320 ∧
    (2^32-1)^2+2*(2^32-1) = (2^64-1 : Nat) := by decide +kernel

/-- Splitting a word product with carry conserves the full numerator. -/
theorem carry (u v x y : Nat) (a : u < 2^32) (b : v < 2^32)
    (c : x < 2^32) (d : y < 2^32) :
    let t := u*v+x+y
    t%2^32 + 2^32*(t/2^32) = t ∧ t/2^32 < 2^32 := by
  have := Nat.mul_le_mul (show u ≤ 2^32-1 by omega) (show v ≤ 2^32-1 by omega)
  dsimp
  rw [Nat.add_comm, Nat.div_add_mod]
  omega

/-- Binary32 magnitudes in units of the original numerator. f = scale-149
    is the subnormal spacing exponent. Bounding the input by FLT_MAX will
    also bound the selected value without first truncating its carry. -/
def Bin (f y : Nat) := ∃ m k : Nat,
  y = m*2^k ∧ f ≤ k ∧ m < 2^24 ∧ (k=f ∨ 2^23 ≤ m)

def cut (f n : Nat) := max f (n.log2-23)

theorem spacing (f n : Nat) :
    let k := cut f n
    f ≤ k ∧ n / 2^k < 2^24 ∧ (k=f ∨ 2^23 ≤ n / 2^k) := by
  dsimp only [cut]
  refine ⟨by omega, ?_, ?_⟩
  · rw [Nat.div_lt_iff_lt_mul (Nat.pow_pos (by decide)),← Nat.pow_add]
    exact Nat.lt_of_lt_of_le Nat.lt_log2_self (Nat.pow_le_pow_right (by decide) (by omega))
  · by_cases hk : max f (n.log2-23) = f
    · exact Or.inl hk
    right
    rw [Nat.le_div_iff_mul_le (Nat.pow_pos (by decide)), ← Nat.pow_add,
      show 23 + max f (n.log2-23) = n.log2 by omega]
    apply Nat.log2_self_le
    intro hz
    simp [hz] at hk

theorem neighbours {f q k : Nat} (hk : f ≤ k) (h : q < 2^24)
    (normal : k=f ∨ 2^23 ≤ q) :
    Bin f (q*2^k) ∧ Bin f ((q+1)*2^k) ∧
    ∀ y, Bin f y → y ≤ q*2^k ∨ (q+1)*2^k ≤ y := by
  refine ⟨⟨q,k,rfl,hk,h,normal⟩, ?_, ?_⟩
  · by_cases hi : q+1 < 2^24
    · exact ⟨q+1,k,rfl,hk,hi,by omega⟩
    refine ⟨2^23,k+1,?_,by omega,by decide,by omega⟩
    rw [show q+1=2^24 by omega,← Nat.pow_add,← Nat.pow_add]
    congr 1
    omega
  · rintro _ ⟨m,j,rfl,hj,hm,_⟩
    by_cases higher : k ≤ j
    · obtain ⟨v,hv⟩ := Nat.pow_dvd_pow 2 higher
      rw [hv,Nat.mul_comm (2^k) v,← Nat.mul_assoc]
      by_cases hq : m*v ≤ q
      · exact Or.inl (Nat.mul_le_mul_right _ hq)
      · exact Or.inr (Nat.mul_le_mul_right _ (by omega))
    left
    calc
      _ ≤ 2^24*2^j := Nat.mul_le_mul_right _ (by omega)
      _ ≤ 2^23*2^k := by
        rw [← Nat.pow_add,← Nat.pow_add]
        exact Nat.pow_le_pow_right (by decide) (by omega)
      _ ≤ _ := Nat.mul_le_mul_right _ (by omega)

def pick (q r d : Nat) := if d ≤ 2*r ∧ (d < 2*r ∨ q%2=1) then q+1 else q

/-- The most significant discarded bit and the OR of all lower bits
    are enough for the round-to-nearest, ties-to-even comparison. -/
theorem guard_sticky (q b tail h : Nat) (guardBit : b ≤ 1) (low : tail < h) :
    pick q (b*h+tail) (2*h) =
      if b=1 ∧ (tail≠0 ∨ q%2=1) then q+1 else q := by
  unfold pick
  have : b=0 ∨ b=1 := by omega
  rcases this with rfl | rfl <;> simp only [Nat.zero_mul,Nat.one_mul,true_and] <;>
    split <;> split <;> omega

def distance (x y : Nat) := x-y+(y-x)
def rounded (f n : Nat) :=
  let d := 2^cut f n
  pick (n/d) (n%d) d * d

theorem nearest (f n : Nat) :
    Bin f (rounded f n) ∧
    (∀ y, Bin f y → distance n (rounded f n) ≤ distance n y) ∧
    (let d := 2^cut f n
     2*(n%d)=d → pick (n/d) (n%d) d % 2 = 0) := by
  obtain ⟨hk,h,normal⟩ := spacing f n
  obtain ⟨lo,hi,bracket⟩ := neighbours hk h normal
  have pos : 0 < 2^cut f n := Nat.pow_pos (by decide)
  have r := Nat.mod_lt n pos
  have eq := Nat.div_add_mod' n (2^cut f n)
  refine ⟨?_, ?_, ?_⟩
  · unfold rounded pick
    dsimp only
    split <;> assumption
  · intro y hy
    have bound := bracket y hy
    rw [Nat.succ_mul] at bound
    unfold distance rounded pick
    dsimp only
    split
    · rw [Nat.succ_mul]; omega
    · omega
  · dsimp only [pick]
    split <;> omega

def signed (n : Int) (m : Nat) : Int := if n < 0 then -(m : Int) else m

theorem signed_nearest (f : Nat) (n z : Int) (valid : Bin f z.natAbs) :
    (n-signed n (rounded f n.natAbs)).natAbs ≤ (n-z).natAbs := by
  have h := (nearest f n.natAbs).2.1 _ valid
  unfold distance at h
  unfold signed
  split <;> omega

theorem finite {f n limit : Nat} (representable : Bin f limit) (inRange : n ≤ limit) :
    rounded f n ≤ limit := by
  have h := (nearest f n).2.1 limit representable
  unfold distance at h
  omega

theorem max_finite (s : Nat) :
    Bin (s-149) ((2^24-1)*2^(104+s)) :=
  ⟨2^24-1,104+s,rfl,by omega,by decide,Or.inr (by decide)⟩

/-- If e = u-v is the frexp exponent, the decoded input is m*2^u / 2^(v+p).
    This includes positive exponents larger than the significand width. -/
theorem encoded (m : Int) (s u v p k : Nat) (shift : s+u = v+p+k) :
    val s (m*2^k) = val (v+p) (m*2^u) := by
  rw [← shifted (m*2^k) s u,shift,show m*2^k*2^u=m*2^u*2^k by grind,shifted]

theorem borrow (u v c : Int) (x : 0 ≤ u ∧ u < 2^32) (y : 0 ≤ v ∧ v < 2^32)
    (z : 0 ≤ c ∧ c ≤ 1) :
    let t := u-v-c
    let b := if t<0 then 1 else 0
    0 ≤ t+b*2^32 ∧ t+b*2^32 < 2^32 ∧ t+b*2^32-b*2^32 = t := by
  dsimp only
  split <;> omega

/-- The wide score starts at 1/256 and successively multiplies
    four outward sum intervals. The newest axis is listed first. -/
inductive Chain : List (List Rat) → Box → Prop where
  | start : Chain [] ⟨1/256,1/256⟩
  | times {xs terms} {acc dot out : Box} :
    Chain xs acc → GPT.Retained.ReplayCell terms dot →
    Inside out (acc.lo*dot.lo) → Inside out (acc.lo*dot.hi) →
    Inside out (acc.hi*dot.lo) → Inside out (acc.hi*dot.hi) → Chain (terms::xs) out

theorem wide_score {xs : List (List Rat)} {out : Box} (p : Chain xs out) :
    Inside out (xs.foldr (fun terms acc => acc*terms.sum) (1/256)) := by
  induction p with
  | start => exact ⟨Rat.le_refl,Rat.le_refl⟩
  | times prev scalar ll lh hl hh ih =>
    exact corners ih (GPT.Retained.replay_sound scalar) _ ll lh hl hh

/-- Physical source operations on a successful scalar. m triples,
    d outer interval products (0 or 4). The map evaluates two endpoint
    products even when the initial product happens to be exact. -/
def widerWork (m d : Nat) :=
  (3*m+4*d, 2*m, (if d=0 then 4 else 6)*m+2*d)
def exactWork (m d : Nat) := (2*m+(d-1),m,3*m+2)

theorem costs :
    widerWork (4*16*16) 4 = (3088,2048,6152) ∧
    widerWork (2*8*12) 0 = (576,384,768) ∧
    widerWork (2*16*24) 0 = (2304,1536,3072) ∧
    exactWork (4*16*16) 4 = (2051,1024,3074) ∧
    exactWork (2*8*12) 0 = (384,192,578) ∧
    exactWork (2*16*24) 0 = (1536,768,2306) ∧
    7*(320+2)*4 = (9016 : Nat) ∧ 3*4*8 = (96 : Nat) := by decide

theorem word_work (i j : Nat) (ok : i+j ≤ 320) : i*j ≤ 320*320 :=
  Nat.mul_le_mul (by omega) (by omega)

/-- Actual denominators for the adversarial witness. Just above an
    even tie, the least positive binary64 increment changes the answer. -/
theorem examples :
    rounded (9704-149) (2^9704 + 2^(9704-24)) = 2^9704 ∧
    rounded (9704-149) (2^9704 + 3*2^(9704-24)) = 2^9704 + 2^(9704-22) ∧
    rounded (9704-149) (2^9704 + 2^(9704-24) + 2^(9704-1074)) =
      2^9704 + 2^(9704-23) ∧
    rounded (1470-149) (2^(1470-150)) = 0 ∧
    rounded (1470-149) (3*2^(1470-150)) = 2^(1470-148) ∧
    rounded (1470-149) (2^(1470-126)-2^(1470-150)) = 2^(1470-126) := by decide +kernel

end GPT.Refinement
