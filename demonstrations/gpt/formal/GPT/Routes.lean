import GPT.TensorGrad

/-! Optional exact head experiments. The leading binary axis varies slowest.
    Q is sufficient for the scaled score, including its second derivatives. -/
namespace GPT.Routes
open GPT.Tensor

abbrev M := Mat 2 2
abbrev V := Vec 2

def two {α : Type} (x y : α) (i : Fin 2) := if i.val = 0 then x else y
def mat2 (a b c d : Rat) : M := two (two a b) (two c d)
def pack (i j : Fin 2) : Fin 4 := ⟨2*i.val+j.val, by omega⟩
def row (k : Fin 4) : Fin 2 := ⟨k.val/2, by omega⟩
def col (k : Fin 4) : Fin 2 := ⟨k.val%2, by omega⟩

def tile (X : M) : Vec 4 := fun k => X (row k) (col k)

theorem readout (X : M) (i j : Fin 2) : tile X (pack i j) = X i j := by
  have h : row (pack i j) = i := by unfold row pack; ext; dsimp; omega
  have g : col (pack i j) = j := by unfold col pack; ext; dsimp; omega
  rw [tile, h, g]

theorem tile_covers (k : Fin 4) : pack (row k) (col k) = k := by
  unfold pack row col
  ext
  dsimp
  omega

def cart (A B : M) : Mat 4 4 :=
  fun i j => A (row i) (row j) * B (col i) (col j)

theorem cart_entry (A B : M) (i j k l : Fin 2) :
    cart A B (pack i j) (pack k l) = kron (two A B) (i,j,()) (k,l,()) := by
  have hr : ∀ i j, row (pack i j) = i := by decide +kernel
  have hc : ∀ i j, col (pack i j) = j := by decide +kernel
  simp [cart,hr,hc,kron,tl,two,Rat.mul_one]

def A := mat2 1 2 0 2
def B := mat2 1 2 (-1) (-2)
def W := cart A B
def I₂ := mat2 1 0 0 1
def U := cart (mat2 1 2 0 1) I₂
def Vback := cart (mat2 1 (-2) 0 1) I₂
def blockD := cart (mat2 1 0 0 2) B
def id4 : Mat 4 4 := fun i j => if i = j then 1 else 0

def thinL : Mat 4 2 := fun i j => A (row i) j * two (1 : Rat) (-1) (col i)
def thinR : Mat 4 2 := fun i j => I₂ (row i) j * two (1 : Rat) 2 (col i)

theorem thin_certificate : ∀ i j, mm thinL (tr thinR) i j = W i j := by decide +kernel

theorem thin_apply (x : Vec 4) : mv thinL (mv (tr thinR) x) = mv W x := by
  rw [← low_rank, show mm thinL (tr thinR) = W from funext (fun i => funext (thin_certificate i))]

theorem block_certificate :
    (∀ i j, mm Vback U i j = id4 i j) ∧
    (∀ i j, mm (mm Vback W) U i j = blockD i j) ∧
    (∀ i j, mm (mm U blockD) Vback i j = W i j) := by decide +kernel

def badV : Mat 4 4 := fun i j => if i = 0 ∧ j = 0 then 0 else Vback i j

theorem corrupted : mm badV U 0 0 ≠ id4 0 0 := by decide +kernel

def onBlock (x : Vec 4) : Vec 4 := fun i =>
  dot (fun j => blockD i (pack (row i) j)) (fun j => x (pack (row i) j))

theorem split_four (x : Vec 4) :
    sum x = sum (fun j => x (pack 0 j)) + sum (fun j => x (pack 1 j)) := by
  change x 0 + (x 1 + (x 2 + (x 3 + 0))) =
    (x 0 + (x 1 + 0)) + (x 2 + (x 3 + 0))
  grind

theorem diagonal_blocks (x : Vec 4) : onBlock x = mv blockD x := by
  have off : ∀ i k j, row i ≠ k → blockD i (pack k j) = 0 := by decide +kernel
  funext i
  unfold onBlock mv dot
  rw [split_four]
  have h : row i = 0 ∨ row i = 1 := by omega
  rcases h with h | h
  · have z : row i ≠ 1 := by omega
    simp only [h,off i 1 _ z,Rat.zero_mul,sum_zero,Rat.add_zero]
  · have z : row i ≠ 0 := by omega
    simp only [h,off i 0 _ z,Rat.zero_mul,sum_zero,Rat.zero_add]

theorem mv_comp {m n k : Nat} (X : Mat m n) (Y : Mat n k) (x : Vec k) :
    mv X (mv Y x) = mv (mm X Y) x := (low_rank X (tr Y) x).symm

theorem block_apply (x : Vec 4) : mv U (onBlock (mv Vback x)) = mv W x := by
  rw [diagonal_blocks, mv_comp, mv_comp,
    show mm (mm U blockD) Vback = W from funext (fun i => funext (block_certificate.2.2 i))]

/- The scalar DAG reuses the first local contraction at both products.
   The only denominator is the fixed nonzero sqrt(4). -/
def denseRaw (a b : M) (u v x y : V) : Rat :=
  pair (cp (two u v)) (dense (two a b) (cp (two x y)))

def gap (a b : M) (u v x y₀ y₁ : V) : Rat :=
  (denseRaw a b u v x y₁ - denseRaw a b u v x y₀) / 2

def dag (a b : M) (u v x y₀ y₁ : V) : Rat :=
  let alpha := inner (outer u x) a
  (alpha * inner (outer v y₁) b - alpha * inner (outer v y₀) b) / 2

theorem local_forms (a b : M) (u v x y : V) :
    denseRaw a b u v x y = inner (outer u x) a * inner (outer v y) b := by
  unfold denseRaw
  rw [dense_cp, cp_dot, outer_dual, outer_dual]
  simp [prod,tl,two,transform,Rat.mul_one]

theorem shared_dag (a b : M) (u v x y₀ y₁ : V) :
    gap a b u v x y₀ y₁ = dag a b u v x y₀ y₁ := by
  simp only [gap,local_forms,dag]

def diff (v y₀ y₁ : V) : M :=
  outer v (fun j => y₁ j - y₀ j)

theorem diff_form (v y₀ y₁ : V) (b : M) :
    inner (diff v y₀ y₁) b = inner (outer v y₁) b - inner (outer v y₀) b := by
  simp only [diff,outer,inner,dot,sum,tl]
  grind

def bil (p q a b : M) : Rat := (1/2 : Rat) * (inner p a * inner q b)

theorem shared_product (a b : M) (u v x y₀ y₁ : V) :
    gap a b u v x y₀ y₁ = bil (outer u x) (diff v y₀ y₁) a b := by
  rw [shared_dag,bil,diff_form]
  unfold dag
  simp only [Rat.div_def]
  grind

/-- Linear forms in row-major matrix slots along simultaneous directions. -/
theorem form_slope (p a c : M) :
    HasD (fun t => inner p (lineM a c t)) (inner p a) (inner p c) := by
  unfold inner dot
  apply HasD.total
  intro i
  apply HasD.total
  intro j
  exact HasD.scale (p i j) (HasD.line (a i j) (c i j))

def tangent (p q a b c d : M) :=
  (1/2 : Rat) * (inner p c * inner q b + inner p a * inner q d)

def ga (p q b : M) : M := fun i j => ((1/2 : Rat) * inner q b) * p i j
def gb (p q a : M) : M := fun i j => ((1/2 : Rat) * inner p a) * q i j

theorem forward (p q a b c d : M) :
    HasD (fun t => bil p q (lineM a c t) (lineM b d t))
      (bil p q a b) (tangent p q a b c d) :=
  HasD.scale (1/2 : Rat) ((form_slope p a c).mul (form_slope q b d))

theorem reverse_pair (p q a b c d : M) :
    inner (ga p q b) c + inner (gb p q a) d = tangent p q a b c d := by
  unfold ga gb tangent
  rw [inner_scale,inner_scale]
  grind

theorem gap_gradient (u v x y₀ y₁ : V) (a b c d : M) :
    let p := outer u x
    let q := diff v y₀ y₁
    HasD (fun t => gap (lineM a c t) (lineM b d t) u v x y₀ y₁)
      (gap a b u v x y₀ y₁) (inner (ga p q b) c + inner (gb p q a) d) := by
  simp only [shared_product,reverse_pair]
  exact forward ..

/-- The Hessian-vector product is the direction derivative of each input
    adjoint, with no division by a local contraction or a parameter. -/
theorem hvp (p q a b c d : M) (i j : Fin 2) :
    HasD (fun t => ga p q (lineM b d t) i j) (ga p q b i j) (ga p q d i j) ∧
    HasD (fun t => gb p q (lineM a c t) i j) (gb p q a i j) (gb p q c i j) := by
  constructor
  · simpa only [ga,Rat.mul_zero,Rat.add_zero] using
      (HasD.scale (1/2 : Rat) (form_slope q b d)).mul (HasD.const (p i j))
  · simpa only [gb,Rat.mul_zero,Rat.add_zero] using
      (HasD.scale (1/2 : Rat) (form_slope p a c)).mul (HasD.const (q i j))

/- F02 and plan signatures. The number of modes, their order and arities,
   the domain, and the one-term query/operator are fixed by these types. -/
abbrev Key := Bundle 2 2
abbrev Op := Factors 2 2
abbrev Field := Grid 2 2

variable {r : Nat}

def totalField (x : Fin r → Field) : Field := fun i => sum fun t => x t i

def keyImage (w : Op) (k : Fin r → Key) : Field :=
  totalField fun t => cp (transform w (k t))

theorem image_sum (w : Op) (k : Fin r → Key) :
    keyImage w k = dense w (totalField fun t => cp (k t)) := by
  funext i
  simp only [keyImage,totalField,← dense_cp,dense,← sum_scale,cube_sum]

def localDot (u : V) (a : M) (x : V) :=
  sum fun i => sum fun j => u i * a i j * x j

theorem local_apply (u : V) (a : M) (x : V) :
    localDot u a x = dot u (mv a x) := by
  simp only [localDot, dot, mv, ← sum_scale, Rat.mul_assoc]

def direct (q : Key) (w : Op) (k : Fin r → Key) : Rat :=
  sum fun t => prod fun i => localDot (q i) (w i) (k t i)

theorem fusion (q : Key) (w : Op) (k : Fin r → Key) :
    direct q w k = pair (cp q) (keyImage w k) := by
  unfold pair keyImage totalField
  simp only [← sum_scale,cube_sum]
  apply sum_congr
  intro t
  change _ = pair (cp q) (cp (transform w (k t)))
  rw [cp_dot]
  simp only [local_apply,transform]

abbrev Observation := Rat × Option Field

def fresh (observe : Bool) (q : Key) (w : Op) (k : Fin r → Key) : Observation :=
  let y := dense w (totalField fun t => cp (k t))
  (pair (cp q) y, if observe then some y else none)

/-- The plan stores a route, never a numerical score. Other admission
    guards are supplied separately by the platform. -/
def run (signature : Nat) (admitted observe : Bool) (q : Key) (w : Op)
    (k : Fin r → Key) : Option Observation :=
  if signature = r ∧ admitted = true then
    some (if observe then (pair (cp q) (keyImage w k), some (keyImage w k))
          else (direct q w k, none))
  else none

theorem compatible (s : Nat) (h : s = r) (observe : Bool) (q : Key) (w : Op)
    (k : Fin r → Key) :
    run s true observe q w k = some (fresh observe q w k) := by
  cases observe <;> simp [run,fresh,h,fusion,image_sum]

theorem stale_rebuild (q : Key) (w : Op) (k : Fin 2 → Key) :
    run 1 true false q w k = none ∧
    run 2 true false q w k = some (fresh false q w k) ∧
    run 2 true true q w k = some (fresh true q w k) :=
  ⟨by simp [run], compatible 2 rfl _ _ _ _, compatible 2 rfl _ _ _ _⟩

/-- With two sites the interior bond is the Cartesian product of index
    sets. Four physical row/column pairs per operator site, two coordinates
    per vector site. Boundary ranks are both one. -/
def cells (width rank : Nat) := 1*width*rank + rank*width*1

theorem growth :
    let op := 2*2
    let image := op*2
    op ≤ 4 ∧ ¬ image ≤ 4 ∧ image ≤ 8 ∧
    cells 4 op = 32 ∧ cells 2 image = 32 ∧
    2*(1*op*2) = 16 ∧ cells 2 image > 4 := by decide

def u : V := two 1 (-1)
def v : V := two 1 (-2)
def x : V := two 1 2
def y₀ : V := two 1 1
def y₁ : V := two 2 (-2)
def C := mat2 1 1 (-1) 1
def D := mat2 2 (-1) 1 1
def edited := mat2 0 2 0 2

theorem scores :
    denseRaw A B u v x y₀ = 9 ∧ denseRaw A B u v x y₁ = -6 ∧
    gap A B u v x y₀ y₁ = -15/2 ∧ gap edited B u v x y₀ y₁ = 0 := by
  simp only [gap,local_forms]
  decide +kernel

theorem sensitivities :
    let p := outer u x
    let q := diff v y₀ y₁
    tangent p q A B C D = -21/2 ∧ tangent p q edited B C D = -15 ∧
    ga p q B 0 0 = -15/2 ∧ gb p q edited 0 0 = 0 ∧
    ga p q D 0 0 = 9/2 ∧ gb p q C 0 0 = 1 := by decide +kernel

def tied (w : Mat 4 4) (k : Vec 4) :=
  dot (tile (outer u v)) (mv (tr w) (mv w k)) / 2

def residual : Mat 4 4 := fun i j => W i j + id4 i j

theorem tied_scores :
    tied W (tile (outer x y₀)) = 117 ∧ tied W (tile (outer x y₁)) = -78 ∧
    tied residual (fun i => tile (outer x y₀) i + tile (outer x y₁) i) = 68 := by
  decide +kernel


/-- Evaluate the entire 4-vector after a materialization boundary.
    Consecutive labels and the same packed order are required. -/
theorem unpack_sum (f : Vec 4) :
    sum f = sum (fun i => sum (fun j => f (pack i j))) := by
  rw [split_four]
  change _ = _ + (_ + (0 : Rat))
  rw [Rat.add_zero]
  rfl

theorem packed_apply (a b X : M) (i j : Fin 2) :
    mv (cart a b) (tile X) (pack i j) =
    dense (two a b) (fun z => X z.1 z.2.1) (i,j,()) := by
  unfold mv dot
  rw [unpack_sum]
  simp only [cart_entry,readout,dense,cube]

theorem packed_score (a b : M) (l h f g : V) :
    dot (tile (outer l h)) (mv (cart a b) (tile (outer f g))) = denseRaw a b l h f g := by
  have cp2 (l h : V) : cp (two l h) = (fun z => outer l h z.1 z.2.1) := by
    funext z
    simp [cp,outer,two,tl,Rat.mul_one]
  rw [denseRaw,cp2,cp2]
  unfold dot pair
  rw [unpack_sum]
  simp only [packed_apply,readout,cube]

theorem vector_scores (l h f g : V) :
    let q := tile (outer l h)
    let k := tile (outer f g)
    dot q (mv thinL (mv (tr thinR) k)) = denseRaw A B l h f g ∧
    dot q (mv U (onBlock (mv Vback k))) = denseRaw A B l h f g := by
  simp only [thin_apply,block_apply,W,packed_score,and_self]

/- Arithmetic model for the measured shapes. Count a product and an
    accumulator update separately, including the update from zero. No
    assumption of a unit-cost machine implementation of Q. -/
def mac (n : Nat) := 2*n
def denseScoreWork (n : Nat) := mac (n*n + n)
def cpScoreWork (d n : Nat) := mac (d*n*n) + (mac (d*n) + d + 1)
def directCPWork (d n : Nat) := 3*d*n*n + d + 1
def ttScoreWork (d n : Nat) := mac (d*n*n) + 3*d*n
def directTTWork (d n : Nat) := 4*d*n*n
def thinWork (n rank : Nat) := mac (2*n*rank + n)
def blockWork (n packed : Nat) := mac (2*n*n + packed + n)
def blockSlots (n packed : Nat) := 2*n*n + 2*packed + n + 2

theorem prepared_counts :
    denseScoreWork 4 = 40 ∧ cpScoreWork 2 2 = 27 ∧ directCPWork 2 2 = 27 ∧
    ttScoreWork 2 2 = 28 ∧ directTTWork 2 2 = 32 ∧
    thinWork 4 2 = denseScoreWork 4 ∧ blockWork 4 (2*2*2) = 88 ∧
    blockSlots 4 8 = 54 ∧ cells 4 1 = 8 ∧ cells 2 1 = 4 := by decide

/-- One input node per slot. Each form includes four constants, four
    products, three additions. Two final products, subtraction and division. -/
def formNodes (n : Nat) := n + n + (n-1)
def dagNodes := 8 + 3*formNodes 4 + 5
def binary := 3*(4+3)+4
def forwardBound := binary + 3*binary + 3
def reverseBound := binary + 4*binary + 8 + 3
def hvpBound := forwardBound + 12*binary + 8 + 3 + 7

theorem derivative_counts :
    dagNodes = 46 ∧ binary = 25 ∧ forwardBound = 103 ∧ reverseBound = 136 ∧
    hvpBound = 421 ∧ 4*dagNodes = 184 ∧ 16*(2+3+4+5+4) = 288 := by decide

/- The integer inputs to the exact fixture can be expressed in bounded
   projection coordinates. The factors are rescaled with the inputs. -/
def small (z : V) : V := fun i => (1/4 : Rat) * z i
def larger (w : M) : M := fun i j => 16 * w i j

theorem change_units (l f : V) (w : M) :
    inner (outer (small l) (small f)) (larger w) = inner (outer l f) w := by
  apply sum_congr
  intro i
  apply sum_congr
  intro j
  simp only [outer,small,larger]
  have h : (1/4 : Rat) * (1/4 : Rat) * 16 = 1 := by decide +kernel
  calc
    _ = ((1/4 : Rat)*(1/4 : Rat)*16) * (l i * f j * w i j) := by grind
    _ = _ := by rw [h,Rat.one_mul]

theorem bounded_score (l h f g : V) (a b : M) :
    denseRaw (larger a) (larger b) (small l) (small h) (small f) (small g) =
    denseRaw a b l h f g := by
  rw [local_forms,local_forms,change_units,change_units]

def amplified (w : Mat 4 4) : Mat 4 4 := fun i j => 16 * w i j

theorem bounded_apply (w : Mat 4 4) (l h : V) :
    mv (amplified w) (tile (outer (small l) (small h))) = mv w (tile (outer l h)) := by
  funext i
  unfold mv dot
  apply sum_congr
  intro j
  simp only [outer,small,amplified,tile]
  have e : (1/4 : Rat) * (1/4 : Rat) * 16 = 1 := by decide +kernel
  calc
    _ = ((1/4 : Rat)*(1/4 : Rat)*16) * (w i j * (l (row j) * h (col j))) := by grind
    _ = _ := by rw [e,Rat.one_mul]

theorem bounded_tied (w : Mat 4 4) (l h f g : V) :
    dot (tile (outer (small l) (small h)))
        (mv (tr (amplified w)) (mv (amplified w) (tile (outer (small f) (small g))))) =
    dot (tile (outer l h)) (mv (tr w) (mv w (tile (outer f g)))) := by
  rw [transpose, transpose (tr w)]
  change dot (mv (amplified w) (tile (outer (small l) (small h)))) _ =
    dot (mv w (tile (outer l h))) _
  rw [bounded_apply,bounded_apply]

theorem bounded_fixture :
    ∀ z ∈ [u,v,x,y₀,y₁], ∀ i, -1 < small z i ∧ small z i < 1 := by
  intro z hz
  simp only [List.mem_cons,List.not_mem_nil,or_false] at hz
  rcases hz with rfl | rfl | rfl | rfl | rfl <;> decide +kernel

end GPT.Routes
