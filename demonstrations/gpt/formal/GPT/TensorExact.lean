import GPT.TensorWitness

/-! The polynomial coefficient is unique. This also lets a differentiation of
    the ordinary matrix expansion verify the factor-coordinate reverse pass. -/
namespace GPT.Tensor
variable {d n : Nat}

theorem Polynomial.bounded {p : Rat → Rat} (h : Polynomial p) :
    ∃ M : Rat, 0 ≤ M ∧ ∀ t, 0 ≤ t → t ≤ 1 → -M ≤ p t ∧ p t ≤ M := by
  induction h with
  | const c =>
    by_cases h : 0 ≤ c
    · exact ⟨c,h,fun _ _ _ => by grind⟩
    · exact ⟨-c,by grind,fun _ _ _ => by grind⟩
  | var => exact ⟨1,by decide,fun _ _ _ => by grind⟩
  | add _ _ ih jh =>
    obtain ⟨a,ha,pa⟩ := ih
    obtain ⟨b,hb,pb⟩ := jh
    exact ⟨a+b,by grind,fun t u v => by have := pa t u v; have := pb t u v; grind⟩
  | @mul f g _ _ ih jh =>
    obtain ⟨a,ha,pa⟩ := ih
    obtain ⟨b,hb,pb⟩ := jh
    refine ⟨a*b,Rat.mul_nonneg ha hb,?_⟩
    intro t u v
    obtain ⟨l,r⟩ := pa t u v
    obtain ⟨s,m⟩ := pb t u v
    have h₁ := Rat.mul_le_mul_of_nonneg_left s ha
    have h₂ := Rat.mul_le_mul_of_nonneg_left m ha
    by_cases h : 0 ≤ g t
    · have h₃ := Rat.mul_le_mul_of_nonneg_right l h
      have h₄ := Rat.mul_le_mul_of_nonneg_right r h
      grind
    · have z : 0 ≤ -g t := by grind
      have h₃ := Rat.mul_le_mul_of_nonneg_right l z
      have h₄ := Rat.mul_le_mul_of_nonneg_right r z
      grind

theorem HasD.le {f : Rat → Rat} {x v w : Rat} (h : HasD f x v) (k : HasD f x w) : v ≤ w := by
  obtain ⟨p,hp,ep⟩ := h
  obtain ⟨q,hq,eq⟩ := k
  obtain ⟨a,ha,pa⟩ := hp.bounded
  obtain ⟨b,hb,pb⟩ := hq.bounded
  apply Classical.byContradiction
  intro bad
  let c := a+b+(v-w)+1
  have pos : 0 < c := by unfold c; grind
  let t := (v-w)/c
  have small : t < 1 := (Rat.div_lt_iff pos).mpr (by unfold c; grind)
  have large : 0 < t := (Rat.lt_div_iff pos).mpr (by grind)
  have bound : q t - p t < c := by
    have := pa t (by grind) (by grind)
    have := pb t (by grind) (by grind)
    unfold c
    grind
  have h₁ := Rat.mul_lt_mul_of_pos_left bound large
  have h₂ : t*c = v-w := Rat.div_mul_cancel (by grind)
  have h₃ := Rat.mul_lt_mul_of_pos_left (show t * (q t - p t) < v-w by grind) large
  have eqn := (ep t).symm.trans (eq t)
  grind

theorem HasD.unique {f : Rat → Rat} {x v w : Rat} (h : HasD f x v) (k : HasD f x w) :
    v = w := by have := h.le k; have := k.le h; grind

def variation (A dA : Factors d n) (u v : Ix d n) :=
  dot (omitOne (fun i => A i (axis u i) (axis v i)))
    (fun i => dA i (axis u i) (axis v i))

theorem entry_grad (A dA : Factors d n) (u v : Ix d n) :
    HasD (fun t => kron (moveA A dA t) u v) (kron A u v) (variation A dA u v) := by
  simp only [kron_prod,variation]
  exact HasD.product (fun _ => HasD.line ..)

def directSlope (A dA : Factors d n) (X dX G : Grid d n) :=
  cube fun u => G u * cube fun v => variation A dA u v * X v + kron A u v * dX v

theorem direct_grad (A dA : Factors d n) (X dX G : Grid d n) :
    HasD (fun t => pair G (dense (moveA A dA t) (lineV X dX t)))
      (pair G (dense A X)) (directSlope A dA X dX G) := by
  unfold pair dense directSlope
  exact HasD.cartesian (fun u => HasD.scale (G u) (HasD.cartesian (fun v =>
    (entry_grad A dA u v).mul (HasD.line (X v) (dX v)))))

theorem gradients_equal (A dA : Factors d n) (X dX G : Grid d n) :
    directSlope A dA X dX G = factorPair (backA A X G) dA + pair (backX A G) dX :=
  (direct_grad A dA X dX G).unique (dense_grad A dA X dX G)

/-- Leading axis first. This second ordering checks the directional probes. -/
def frontModes {d n : Nat} (A : Factors d n) (X : Grid d n) : Grid d n :=
  match d with
  | 0 => X
  | _+1 => pack fun j => frontModes (tl A) (slice (sweep (A 0) X) j)

theorem front_eq (A : Factors d n) (X : Grid d n) : frontModes A X = dense A X := by
  induction d with
  | zero => exact modes_eq A X
  | succ d ih =>
    funext u
    rw [frontModes]
    change frontModes (tl A) (slice (sweep (A 0) X) u.1) u.2 = _
    rw [ih]
    simp only [dense,cube,slice,sweep,← sum_scale,cube_sum,kron]
    exact sum_congr (fun _ => cube_congr (fun _ => by grind))


def oneDirection (i : Fin d) (H : Mat n n) : Factors d n :=
  fun j => if i = j then H else fun _ _ => 0

def replaceAxis (A : Factors d n) (i : Fin d) (H : Mat n n) : Factors d n :=
  fun j => if i = j then H else A j

theorem replace_prod (x y : Vec d) (i : Fin d) :
    prod (fun j => if i = j then y j else x j) = omitOne x i * y i := by
  induction d with
  | zero => exact Fin.elim0 i
  | succ d ih =>
    cases i using Fin.cases with
    | zero =>
      have h : tl (fun j => if 0 = j then y j else x j) = tl x := by
        funext j; simp [tl,Ne.symm (Fin.succ_ne_zero j)]
      rw [prod,h,ite_eq_left rfl,Rat.mul_comm]
      rfl
    | succ i =>
      have h : tl (fun j => if i.succ = j then y j else x j) =
          (fun j => if i = j then tl y j else tl x j) := by
        funext j; simp [tl]
      rw [prod,h,ite_eq_right (Fin.succ_ne_zero i),ih,← Rat.mul_assoc]
      rfl

theorem single_variation (A : Factors d n) (H : Mat n n) (i : Fin d) (u v : Ix d n) :
    variation A (oneDirection i H) u v = kron (replaceAxis A i H) u v := by
  let x := fun j => A j (axis u j) (axis v j)
  let y := fun j => H (axis u j) (axis v j)
  have h : kron (replaceAxis A i H) u v = prod (fun j => if i = j then y j else x j) := by
    rw [kron_prod]
    apply congrArg prod
    funext j
    by_cases b : i = j <;> simp [replaceAxis,b,x,y]
  rw [h,replace_prod,← sum_pick i (fun j => omitOne x j * y j)]
  apply sum_congr
  intro j
  by_cases b : i = j <;> simp [oneDirection,b,x,y]

theorem cube_zero (n d : Nat) : cube (d := d) (n := n) (fun _ => 0) = 0 := by
  induction d with
  | zero => rfl
  | succ d ih => simp only [cube,ih,sum_zero]

theorem direction_probe (A : Factors d n) (X G : Grid d n) (i : Fin d) (H : Mat n n) :
    inner H (backA A X G i) = pair G (frontModes (replaceAxis A i H) X) := by
  have h := gradients_equal A (oneDirection i H) X (fun _ => 0) G
  have e : factorPair (backA A X G) (oneDirection i H) = inner H (backA A X G i) := by
    rw [← sum_pick i (fun j => inner H (backA A X G j))]
    apply sum_congr
    intro j
    by_cases b : i = j
    · simp only [oneDirection,b,ite_true]; exact inner_symm ..
    · simp [oneDirection,b,inner,dot,sum_zero]
  rw [front_eq]
  rw [e] at h
  simpa only [directSlope,pair,dense,single_variation,Rat.mul_zero,Rat.add_zero,cube_zero]
    using h.symm

end GPT.Tensor
