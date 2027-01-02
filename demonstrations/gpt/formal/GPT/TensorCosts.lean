import GPT.TensorExact

/-! Counts for explicit schedules. A multiplication and a zero-initialized
    accumulation are two scalar operations. No timing or byte ratio is inferred
    from logical slot counts. -/
namespace GPT.Tensor

def repeatCost (unit : Nat) : Nat → Nat
  | 0 => 0
  | k+1 => unit + repeatCost unit k

theorem repeated (u k : Nat) : repeatCost u k = k*u := by
  induction k with
  | zero => simp [repeatCost]
  | succ k ih => rw [repeatCost,ih,Nat.succ_mul,Nat.add_comm]

/-- Cardinality recurrence for the Cartesian tuple domain. -/
def width : Nat → Nat → Nat
  | 0, _ => 1
  | d+1, n => n * width d n

theorem cartesian_count (d n : Nat) : width d n = n^d := by
  induction d with
  | zero => simp [width]
  | succ d ih => rw [width,ih,Nat.pow_succ,Nat.mul_comm]

def directSlots (d n : Nat) := repeatCost (width d n) (width d n)
def localSlots (d n : Nat) := repeatCost (repeatCost n n) d
def cpSlots (d n : Nat) := repeatCost n d

theorem shapes (d n : Nat) :
    directSlots d n = (n^d)^2 ∧ localSlots d n = d*n*n ∧ cpSlots d n = d*n := by
  simp only [directSlots,localSlots,cpSlots,repeated,cartesian_count,Nat.pow_two,Nat.mul_assoc,
    and_self]

/-- One unit per product in each of the n rows of each tail fiber.
    Use unit 1 for forward or transpose, 2 for both cotangents. -/
def modeWork (unit : Nat) : Nat → Nat → Nat
  | 0, _ => 0
  | d+1, n => n * modeWork unit d n + width d n * n * n * unit

theorem mode_count (u d n : Nat) : modeWork u d n = u*d*n*width d n := by
  induction d with
  | zero => simp [modeWork]
  | succ d ih => rw [modeWork,ih,width]; grind

/-- A dense forward matvec and a dense transposed matvec each visit the
    entire matrix. Differentiating the dense matrix also requires pulling its
    outer product back to the factor coordinates. -/
theorem three_sweeps (d n : Nat) :
    modeWork 1 d n + modeWork 2 d n = 3*d*n*width d n ∧
    repeatCost (localSlots d n) 3 = 3*d*n*n := by
  rw [mode_count,mode_count,repeated,(shapes d n).2.1]
  constructor <;> grind

def savedSlots (d n : Nat) := repeatCost (width d n) (d+1)

theorem retained_schedule (d n : Nat) :
    savedSlots d n + savedSlots d n + localSlots d n + localSlots d n =
    2*(d+1)*n^d + 2*d*n*n := by
  unfold savedSlots
  rw [repeated,cartesian_count,(shapes d n).2.1]
  grind

theorem flagship :
    width 4 16 = 65536 ∧ directSlots 4 16 = 4294967296 ∧ localSlots 4 16 = 1024 ∧
    0 < localSlots 4 16 ∧ directSlots 4 16 = 4194304 * localSlots 4 16 ∧
    cpSlots 4 16 = 64 ∧ width 4 16 = 1024 * cpSlots 4 16 ∧
    modeWork 1 4 16 = 4194304 ∧ modeWork 2 4 16 = 8388608 ∧
    directSlots 4 16 = 1024 * modeWork 1 4 16 ∧
    modeWork 1 4 16 + modeWork 2 4 16 = 12582912 ∧
    2 * savedSlots 4 16 + 2 * localSlots 4 16 = 657408 := by
  simp only [directSlots,localSlots,cpSlots,savedSlots,repeated,mode_count,cartesian_count]
  decide

theorem exact_target (A : Factors 4 16) (k q : Bundle 4 16) :
    dense A (cp k) = cp (transform A k) ∧ score A q k = denseScore A q k ∧
    0 < localSlots 4 16 ∧ directSlots 4 16 = 4194304 * localSlots 4 16 := by
  refine ⟨dense_cp A k,score_eq A q k,?_⟩
  simp only [directSlots,localSlots,repeated,cartesian_count]
  decide

theorem scaling_grid :
    directSlots 4 2 = 256 ∧ localSlots 4 2 = 16 ∧ modeWork 1 4 2 = 128 ∧
    directSlots 4 4 = 65536 ∧ localSlots 4 4 = 64 ∧ modeWork 1 4 4 = 4096 ∧
    directSlots 4 8 = 16777216 ∧ localSlots 4 8 = 256 ∧ modeWork 1 4 8 = 131072 ∧
    width 5 16 = 1048576 ∧ directSlots 5 16 = 1099511627776 ∧ localSlots 5 16 = 1280 ∧
    cpSlots 5 16 = 80 ∧ 5 * directSlots 5 16 = 4294967296 * localSlots 5 16 := by
  simp only [directSlots,localSlots,cpSlots,repeated,mode_count,cartesian_count]
  decide

theorem cache (tokens : Nat) :
    tokens * width 4 16 = 1024 * (tokens * cpSlots 4 16) := by
  rw [show width 4 16 = 1024 * cpSlots 4 16 by decide]
  grind

/-- Read raw dot from retained key and query. The first schedule seeds a
    reduction with its first value. The second counts actual S15 arithmetic
    from multiplicative and additive identities, including the final term. -/
def shortDot (d n : Nat) := (repeatCost n d + (d-1),repeatCost (n-1) d)
def meshDot (d n : Nat) := (repeatCost (n+1) d,repeatCost n d + 1)

theorem dot_counts (d n : Nat) :
    shortDot d n = (d*n + (d-1),d*(n-1)) ∧ meshDot d n = (d*n+d,d*n+1) := by
  simp [shortDot,meshDot,repeated,Nat.mul_add]

theorem flagship_dot :
    shortDot 4 16 = (67,60) ∧ meshDot 4 16 = (68,65) ∧
    65536 > 963 * (meshDot 4 16).1 ∧ 65536 < 964 * (meshDot 4 16).1 ∧
    localSlots 4 16 + (meshDot 4 16).1 = 1092 := by decide

/-- A query/key pair uses cached z. Recompute dots, scan both ways,
    multiply the two sides into the scaled cotangent, accumulate dq and dz.
    A key's two matrix adjoints execute once after these uses. -/
def pullPair (d n : Nat) := (repeatCost (n+1+1+2+2*n) d, repeatCost (n+2*n) d)
def pullKeys (d n users keys : Nat) :=
  repeatCost (pullPair d n).1 users + repeatCost (2 * localSlots d n) keys

theorem reverse_counts (d n uses keys : Nat) :
    pullPair d n = (3*d*n+4*d,3*d*n) ∧
    pullKeys d n uses keys = uses*(3*d*n+4*d) + keys*(2*d*n*n) := by
  simp only [pullKeys,pullPair,repeated,(shapes d n).2.1]
  constructor
  · apply Prod.ext <;> dsimp only <;> grind
  · grind

/-- A rank-r train with at least two equal-sized modes. The first and
    last cores have one free boundary bond. Interior cores have two. -/
theorem chain_slots (h r localWidth : Nat) :
    2*(r*localWidth) + repeatCost (r*localWidth*r) h =
    (2*r + h*r*r)*localWidth := by rw [repeated]; grind

/-- Generic visits for a zero-initialized matrix product. -/
def gemm (rows innerDim cols : Nat) := repeatCost (repeatCost innerDim cols) rows
theorem gemm_count (m n k : Nat) : gemm m n k = m*n*k := by
  simp only [gemm,repeated]
  grind

def upWork (a b c e : Nat) := gemm a b e + gemm c a e
def downWork (a b c e : Nat) := gemm c a b + gemm c b e
def upReverse (a b c e : Nat) := gemm a b e + 2 * upWork a b c e
def downReverse (a b c e : Nat) := gemm c a b + 2 * downWork a b c e
def rowWork (a b c e r : Nat) :=
  let applyCost := repeatCost (gemm c a 1 + gemm e b 1) (r*a)
  let visits := repeatCost (r*a) (c*e)
  (applyCost + 2*visits, applyCost + visits)

theorem ffn_count (a b c e r : Nat) :
    upWork a b c e = a*e*(b+c) ∧ downWork a b c e = c*b*(a+e) ∧
    upReverse a b c e = a*e*(3*b+2*c) ∧ downReverse a b c e = c*b*(3*a+2*e) ∧
    rowWork a b c e r = (r*a*(c*a+e*b+2*c*e), r*a*(c*a+e*b+c*e)) := by
  simp only [rowWork,upReverse,downReverse,upWork,downWork,repeated,gemm_count]
  refine ⟨by grind,by grind,by grind,by grind,?_⟩
  apply Prod.ext <;> dsimp only <;> grind

def ffnSlots (a b c e r : Nat) := repeatCost (c*a+e*b) r
def rowSlots (a b c e r : Nat) := repeatCost (a+b) a + repeatCost (c+e) (r*a)
def meshBoth (r : Nat) := (rowWork 8 12 16 24 r).1 + (rowWork 16 24 8 12 r).1
def hostBoth (r : Nat) := repeatCost (upWork 8 12 16 24 + downWork 16 24 8 12) r
def denseBoth := gemm (16*24) (8*12) 1 + gemm (8*12) (16*24) 1

theorem ffn_sizes (r : Nat) :
    ffnSlots 8 12 16 24 r = 416*r ∧ ffnSlots 16 24 8 12 r = 416*r ∧
    rowSlots 8 12 16 24 r = 160 + 320*r ∧ rowSlots 16 24 8 12 r = 640 + 320*r ∧
    8*24 = 192 ∧ 2*192 = 384 ∧
    rowWork 8 12 16 24 r = (9472*r,6400*r) ∧
    rowWork 16 24 8 12 r = (9728*r,8192*r) ∧
    upReverse 8 12 16 24 = 13056 ∧ downReverse 16 24 8 12 = 13824 := by
  simp only [ffnSlots,rowSlots,repeated,(ffn_count _ _ _ _ _).2.2.2.2,Prod.mk.injEq]
  refine ⟨by grind,by grind,by grind,by grind,trivial,trivial,⟨by grind,by grind⟩,
    ⟨by grind,by grind⟩,by decide,by decide⟩

theorem crossover (r : Nat) :
    denseBoth = 73728 ∧ hostBoth r = 10752*r ∧ meshBoth r = 19200*r ∧
    (hostBoth r < denseBoth ↔ r ≤ 6) ∧ (meshBoth r < denseBoth ↔ r ≤ 3) ∧
    (ffnSlots 8 12 16 24 r < 36864 ↔ r ≤ 88) ∧
    (meshBoth r + (6400+8192)*r < 2*denseBoth ↔ r ≤ 4) := by
  have m : meshBoth r = 19200*r := by
    rw [meshBoth,(ffn_sizes r).2.2.2.2.2.2.1,(ffn_sizes r).2.2.2.2.2.2.2.1]
    dsimp only
    omega
  have h : hostBoth r = 10752*r := by
    rw [hostBoth,repeated,Nat.mul_comm]
    rfl
  have v : denseBoth = 73728 := by simp only [denseBoth,gemm_count]
  rw [m,h,v,(ffn_sizes r).1]
  omega

end GPT.Tensor
