import Structures.Updates

namespace Structures

variable {ι κ ε : Type}

-- Dense entries, element-wise evaluation and a sparse row.
def addRows (es : List ε) (k : ε → ι → V ι) (i j : ι) :=
  total es (fun e => k e i j)

theorem swap (a : List ι) (b : List κ) (f : ι → V κ) :
    total a (fun i => total b (f i)) =
    total b (fun j => total a (fun i => f i j)) := by
  induction a with
  | nil =>
    induction b with
    | nil => rfl
    | cons j b ih => simp only [total,List.map_nil,List.sum_nil,List.map_cons,List.sum_cons] at *; grind
  | cons i a ih =>
    have h := total_ax b (f i) (fun j => total a (fun x => f x j)) 1
    unfold ax at h
    simp only [Rat.one_mul,total,List.map_cons,List.sum_cons] at *
    rw [ih,h]

theorem assemble (es : List ε) (s : List ι) (k : ε → ι → V ι) (u : V ι) (i : ι) :
    mat s (addRows es k) u i = total es (fun e => mat s (k e) u i) := by
  unfold mat dot addRows
  rw [swap es s (fun e j => k e i j * u j)]
  apply total_ext
  intro j _
  simp only [Rat.mul_comm _ (u j),scaled]

theorem reorder (a b : List ι) (p : a.Perm b) (f : V ι) :
    total a f = total b f := by
  induction p with
  | nil => rfl
  | cons i _ ih =>
    simp only [total,List.map_cons,List.sum_cons] at *
    rw [ih]
  | swap i j xs => simp only [total,List.map_cons,List.sum_cons]; grind
  | trans _ _ h k => exact h.trans k

theorem omit_zero (s : List ι) (keep : ι → Bool) (u r : V ι)
    (ok : ∀ i ∈ s, keep i = false → r i = 0) :
    dot (s.filter keep) r u = dot s r u := by
  induction s with
  | nil => rfl
  | cons i s ih =>
    have ht := ih (fun j hj => ok j (by simp [hj]))
    cases h : keep i with
    | true => simp only [dot,total,List.filter_cons,h,ite_true,List.map_cons,List.sum_cons] at ht ⊢; rw [ht]
    | false =>
      have z := ok i (by simp) h
      simp [dot,total,h,z,Rat.zero_add] at ht ⊢
      exact ht

def outer (k : Rat) (b : V ι) (i j : ι) := k*b i*b j

theorem truss_apply (s : List ι) (b u : V ι) (k : Rat) (i : ι) :
    mat s (outer k b) u i = (k*dot s b u)*b i := by
  unfold mat dot outer
  simp only [Rat.mul_assoc]
  rw [scaled,scaled]
  grind

theorem modify (s : List ι) (b u : V ι) (k t : Rat) (A : Op ι ι) :
    edited s (fun x => ax (A x) 1 (mat s (outer k b) x)) b t u =
      ax (A u) 1 (mat s (outer (k+t) b) u) := by
  funext i
  simp only [edited,ax,truss_apply]
  grind

theorem rank_work (s : List ι) (b u : V ι) (k : Rat) :
    dot s u (mat s (outer k b) u) = k*(dot s b u)^2 := by
  have eq : (fun i => u i * mat s (outer k b) u i) =
      (fun i => k*dot s b u*(b i*u i)) := by funext i; rw [truss_apply]; grind
  unfold dot at *
  rw [eq,scaled]
  grind

-- Free coordinates use injection T and prescribed lift g. P extracts
-- the free equations. Constrained rows of the residual are reactions.
theorem prescribed (A : Op ι ι) (T : Op κ ι) (P : Op ι κ)
    (la : Lin A) (lp : Lin P) (g f : V ι) (x : V κ) :
    P (A (ax g 1 (T x))) = P f ↔
      P (A (T x)) = ax (P f) (-1) (P (A g)) := by
  rw [la,lp]
  constructor <;> intro h <;> funext j <;> have v := congrFun h j <;> unfold ax at * <;> grind

theorem balance (q f : V ι) (i : ι) : f i + ax q (-1) f i = q i := by
  unfold ax
  grind

theorem superpose (A : Op ι ι) (lin : Lin A) (u v f g : V ι) (a : Rat)
    (h : A u = f) (k : A v = g) : A (ax u a v) = ax f a g := by rw [lin,h,k]

theorem constitutive (E A L δ : Rat) (nz : L ≠ 0) :
    let strain := δ/L
    let stress := E*strain
    A*stress = E*A/L*δ ∧ strain*L = δ := by
  have h := division δ L nz
  have k := division (E*A) L nz
  dsimp only
  constructor
  · calc
      _ = (E*A/L*L)*(δ/L) := by rw [k]; grind
      _ = _ := by rw [Rat.mul_assoc,Rat.mul_comm L,h]
  · exact h

-- A right-handed local triad is checked by its two inverse identities.
-- Translation and rotation blocks use the same frame.
theorem frame_recovery (T R : Op ι ι) (localK : Op ι ι)
    (inverse : ∀ x, T (R x) = x) (u : V ι) :
    T (R (localK (T u))) = localK (T u) := inverse _

theorem work_transform (s : List ι) (T R : Op ι ι) (K : Op ι ι)
    (dual : ∀ x y, dot s x (R y) = dot s (T x) y) (u : V ι) :
    dot s u (R (K (T u))) = dot s (T u) (K (T u)) := dual _ _

theorem plane_rotation (c s x y : Rat) (unit : c*c+s*s = 1) :
    let a := c*x+s*y
    let b := -s*x+c*y
    c*a-s*b = x ∧ s*a+c*b = y := by
  have h := congrArg (fun z => z*x) unit
  have k := congrArg (fun z => z*y) unit
  dsimp only at *
  constructor <;> grind

theorem assembled_work (s : List ι) (es : List ε) (b : ε → V ι) (k : V ε)
    (u : V ι) :
    dot s u (mat s (addRows es (fun e => outer (k e) (b e))) u) =
      total es (fun i => k i*(dot s (b i) u)^2) := by
  let f := fun e i => u i * mat s (outer (k e) (b e)) u i
  have eq : (fun i => u i*mat s (addRows es (fun e => outer (k e) (b e))) u i) =
      fun i => total es (fun e => f e i) := by
    funext i
    unfold f
    rw [assemble,scaled]
  change total s _ = _
  rw [eq,swap s es (fun i e => f e i)]
  apply total_ext
  intro i _
  exact rank_work s (b i) u (k i)

-- Local extensions use all translations in the member direction.
theorem project3 (c d e x y z : Rat) (norm : c*c+d*d+e*e = 1) :
    let u := c*x+d*y+e*z
    c*(x-u*c)+d*(y-u*d)+e*(z-u*e) = 0 := by
  let u := c*x+d*y+e*z
  have eq : (c*c+d*d+e*e)*u = u := by rw [norm,Rat.one_mul]
  dsimp only
  unfold u at eq
  grind

theorem dual_matrix (s : List ι) (r : List κ) (T : κ → V ι) (x : V ι) (f : V κ) :
    dot s x (mat r (fun i j => T j i) f) = dot r (mat s T x) f := by
  have eq : (fun i => x i*mat r (fun i j => T j i) f i) =
      fun i => total r (fun j => x i*(T j i*f j)) := by
    funext i
    rw [scaled]; rfl
  change total s _ = _
  rw [eq,swap s r (fun i j => x i*(T j i*f j))]
  apply total_ext
  intro j _
  rw [Rat.mul_comm (mat s T x j)]
  unfold mat dot
  rw [← scaled]
  apply total_ext
  intro i _
  grind

-- Test the full system before eliminating supports. A rigid translation
-- reads the corresponding force sum. A rotation about the origin reads
-- the sum of the lever-arm moments and all applied nodal couples.
theorem global_balance (s : List ι) (K : Op ι ι) (rigid u f r : V ι)
    (symmetric : dot s rigid (K u) = dot s u (K rigid))
    (freeMotion : K rigid = fun _ => 0) (reaction : K u = ax f 1 r) :
    dot s rigid f + dot s rigid r = 0 := by
  rw [reaction, dot_ax, Rat.one_mul, freeMotion] at symmetric
  rw [symmetric]
  clear symmetric
  induction s with
  | nil => rfl
  | cons j s ih =>
    simp only [dot,total,List.map_cons,List.sum_cons] at ih ⊢
    rw [ih]
    grind

theorem moment_work (x y z a b c fx fy fz mx my mz : Rat) :
    (b*z-c*y)*fx + (c*x-a*z)*fy + (a*y-b*x)*fz + a*mx+b*my+c*mz =
    a*(y*fz-z*fy+mx) + b*(z*fx-x*fz+my) + c*(x*fy-y*fx+mz) := by grind

end Structures
