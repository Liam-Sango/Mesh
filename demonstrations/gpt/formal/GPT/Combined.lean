import GPT.NNPrefix
import GPT.ScheduledGraph
import GPT.ScheduleCost

/-! G5-P8. A single address space for the four mixed blocks, including
the tied token table. The two interpreters rewrite the actual score and
projection nodes. Node equality includes every parameter cotangent. -/
namespace GPT.Combined
open GPT.NN GPT.NN.Node GPT.Rewrite

abbrev Param := Fin 499520

def ordered (n : Nat) (pos : 0 < n) : Axis (Fin n) where
  rows := List.finRange n
  unique := List.nodup_finRange n
  full := List.mem_finRange
  nonempty := by
    intro h
    have := List.mem_finRange (⟨0,pos⟩ : Fin n)
    simp [h] at this

def pairedAxis {α β : Type} (a : Axis α) (b : Axis β) : Axis (α × β) where
  rows := a.rows.flatMap fun i => b.rows.map fun j => (i,j)
  unique := by
    apply List.pairwise_flatMap.mpr
    constructor
    · intro i _
      apply List.pairwise_map.mpr
      refine List.Pairwise.imp ?_ b.unique
      intro u v ne e
      exact ne (congrArg Prod.snd e)
    · refine List.Pairwise.imp ?_ a.unique
      intro i j ne x hx y hy e
      obtain ⟨_,_,rfl⟩ := List.mem_map.mp hx
      obtain ⟨_,_,rfl⟩ := List.mem_map.mp hy
      exact ne (congrArg Prod.fst e)
  full := fun (i,j) =>
    List.mem_flatMap.mpr ⟨i,a.full i,List.mem_map.mpr ⟨j,b.full j,rfl⟩⟩
  nonempty := by
    obtain ⟨i,hi⟩ := List.exists_mem_of_ne_nil a.rows a.nonempty
    obtain ⟨j,hj⟩ := List.exists_mem_of_ne_nil b.rows b.nonempty
    intro e
    have h : (i,j) ∈ a.rows.flatMap (fun u => b.rows.map (fun v => (u,v))) :=
      List.mem_flatMap.mpr ⟨i,hi,List.mem_map.mpr ⟨j,hj,rfl⟩⟩
    rw [e] at h
    contradiction

def axis : Axis Param := ordered 499520 (by decide)
def shapeSpec : Spec :=
  ⟨pairedAxis (ordered 8 (by decide)) (ordered 12 (by decide)), ordered 4 (by decide),
    ordered 24 (by decide), pairedAxis (ordered 16 (by decide)) (ordered 24 (by decide)),
    ordered 256 (by decide)⟩

def wide (b : Fin 4) := if b.val = 0 then 3 else 2
def qWidth (b : Fin 4) := 64*wide b + 24*(4-wide b)
def ffSize (b : Fin 4) := if b.val = 0 then 2*416 else 96*384

/-- The expanded heads occupy the low rows, then come 24 rows per
ordinary head. The value projection never uses these offsets. -/
def ordinaryRow (b : Fin 4) (h : H) (r : R) : Fin (qWidth b) :=
  ⟨24*h.val+40*wide b+r.val, by unfold qWidth wide; split <;> omega⟩

def expandedRow (b : Fin 4) (h : Fin (wide b)) (a : Fin 4) (u : Fin 16) : Fin (qWidth b) :=
  ⟨64*h.val+16*a.val+u.val, by unfold qWidth; omega⟩

theorem q_partition (b : Fin 4) (h : Fin (wide b)) (a : Fin 4) (u : Fin 16)
    (k : H) (r : R) (hk : wide b ≤ k.val) :
    (expandedRow b h a u).val < 64*wide b ∧
    64*wide b ≤ (ordinaryRow b k r).val := by
  simp only [expandedRow,ordinaryRow]
  omega

def index (b : Fin 4) (h : Fin (wide b)) : Fin 9 :=
  ⟨(if b.val = 0 then 0 else 1+2*b.val)+h.val, by
    have := h.isLt
    unfold wide at this
    split <;> split at this <;> omega⟩

theorem index_unique (b c : Fin 4) (h : Fin (wide b)) (k : Fin (wide c)) :
    index b h = index c k ↔ b = c ∧ h.val = k.val := by
  simp only [index,Fin.ext_iff]
  have hh := h.isLt
  have hk := k.isLt
  unfold wide at hh hk
  split at hh <;> split at hk <;> split <;> omega

def slot (j : Fin 9) (a : Fin 4) (u v : Fin 16) : Param :=
  ⟨490304+1024*j.val+256*a.val+16*u.val+v.val,by omega⟩

theorem slot_unique (j j' : Fin 9) (a a' : Fin 4) (u v u' v' : Fin 16) :
    slot j a u v = slot j' a' u' v' ↔ j=j' ∧ a=a' ∧ u=u' ∧ v=v' := by
  simp only [Fin.ext_iff,slot]
  omega

theorem q_coverage (b : Fin 4) (r : Fin (qWidth b)) :
    (∃ (h : Fin (wide b)) (a : Fin 4) (u : Fin 16), expandedRow b h a u = r) ∨
    (∃ (h : H) (i : R), wide b ≤ h.val ∧ ordinaryRow b h i = r) := by
  by_cases first : r.val < 64*wide b
  · left
    refine ⟨⟨r.val/64,by omega⟩,⟨r.val/16%4,by omega⟩,⟨r.val%16,by omega⟩,?_⟩
    simp only [Fin.ext_iff,expandedRow]
    omega
  · right
    have room := r.isLt
    unfold qWidth at room
    have bound : wide b ≤ 4 := by unfold wide; split <;> decide
    refine ⟨⟨(r.val-40*wide b)/24,by omega⟩,⟨(r.val-40*wide b)%24,by omega⟩,?_⟩
    simp only [Fin.ext_iff,ordinaryRow]
    omega

theorem index_coverage (j : Fin 9) : ∃ (b : Fin 4) (h : Fin (wide b)), index b h = j := by
  by_cases first : j.val < 3
  · exact ⟨0,⟨j.val,first⟩,Fin.ext (Nat.zero_add j.val)⟩
  · let b : Fin 4 := ⟨(j.val-1)/2,by omega⟩
    have later : b.val ≠ 0 := by unfold b; dsimp only; omega
    have e : wide b = 2 := ite_eq_right later
    refine ⟨b,⟨(j.val-1)%2,by rw [e]; omega⟩,?_⟩
    simp only [index,ite_eq_right later,Fin.ext_iff]
    unfold b
    dsimp only
    omega

theorem slot_coverage (i : Param) (hi : 490304 ≤ i.val) :
    ∃ (j : Fin 9) (a : Fin 4) (u v : Fin 16), slot j a u v = i := by
  let r := i.val-490304
  have max : r < 9216 := by unfold r; omega
  refine ⟨⟨r/1024,by omega⟩,⟨r/256%4,by omega⟩,⟨r/16%16,by omega⟩,⟨r%16,by omega⟩,?_⟩
  simp only [Fin.ext_iff,slot]
  omega

/-- Start of each allocation in the flattened parameter vector. -/
def start (b : Fin 4) := if b.val = 0 then 49152 else 111104+(b.val-1)*126336
def qBase (b : Fin 4) := start b + 192
def kBase (b : Fin 4) := qBase b + 96*qWidth b
def vBase (b : Fin 4) := kBase b + 96*qWidth b
def oBase (b : Fin 4) := vBase b + 96*96
def normBase (b : Fin 4) := oBase b + 96*96
def upBase (b : Fin 4) := normBase b + 192
def downBase (b : Fin 4) := upBase b + ffSize b
def stop (b : Fin 4) := downBase b + ffSize b

theorem layout :
    start 0 = (256+256)*96 ∧ stop 0 = start 1 ∧ stop 1 = start 2 ∧
    stop 2 = start 3 ∧ stop 3 = 490112 ∧ stop 3 + 192 = 490304 ∧
    490304 + 9*1024 = (499520 : Nat) ∧
    (List.finRange 4).map wide = [3,2,2,2] ∧
    (List.finRange 4).map qWidth = [216,176,176,176] := by decide

theorem block_room (b : Fin 4) : stop b ≤ 490112 := by
  unfold stop downBase upBase normBase oBase vBase kBase qBase start ffSize qWidth wide
  split <;> omega

def dRow (i : D) : Fin 96 := ⟨12*i.1.val+i.2.val,by omega⟩
def fRow (i : F) : Fin 384 := ⟨24*i.1.val+i.2.val,by omega⟩
def channel (h : H) (r : R) : Fin 96 := ⟨24*h.val+r.val,by omega⟩

variable (p : Axis Param)
local notation "N" => Node p.rows
local notation "X" => Graph.State N D

/-- Reading the row-major slices cannot access padding or a spare slot. -/
def projections (z : Param → N) (b : Fin 4) (key : Bool)
    (j : Fin (qWidth b)) (i : D) : N :=
  z ⟨(if key then kBase b else qBase b)+96*j.val+(dRow i).val,by
    have := block_room b
    unfold stop downBase upBase normBase oBase vBase kBase at this
    unfold kBase
    split <;> omega⟩

def layer (z : Param → N) (b : Fin 4) : Layer p :=
  have room := block_room b
  have bound := by
    unfold stop downBase upBase normBase oBase vBase kBase qBase at room
    exact room
  { γ₁ i := z ⟨start b+(dRow i).val, by omega⟩
    b₁ i := z ⟨start b+96+(dRow i).val, by omega⟩
    query h r := projections p z b false (ordinaryRow b h r)
    key h r := projections p z b true (ordinaryRow b h r)
    value h r i := z ⟨vBase b+96*(channel h r).val+(dRow i).val,by
      unfold vBase kBase qBase; omega⟩
    output i hr := z ⟨oBase b+96*(dRow i).val+(channel hr.1 hr.2).val,by
      unfold oBase vBase kBase qBase; omega⟩
    γ₂ i := z ⟨normBase b+(dRow i).val,by unfold normBase oBase vBase kBase qBase; omega⟩
    b₂ i := z ⟨normBase b+96+(dRow i).val,by unfold normBase oBase vBase kBase qBase; omega⟩
    up j i := if h : b.val = 0 then const p.rows 0 else
      z ⟨upBase b+96*(fRow j).val+(dRow i).val,by
        unfold stop downBase ffSize at room
        rw [ite_eq_right h] at room; omega⟩
    down i j := if h : b.val = 0 then const p.rows 0 else
      z ⟨downBase b+384*(dRow i).val+(fRow j).val,by
        unfold stop ffSize at room
        rw [ite_eq_right h] at room; omega⟩ }

def special (z : Param → N) (b : Fin 4) (h : Fin (wide b)) : Special p 16 2 where
  query a u := projections p z b false (expandedRow b h a u)
  key a u := projections p z b true (expandedRow b h a u)
  A := fun a u v => z (slot (index b h) a u v)
  U r i j := z ⟨upBase 0+416*r.val+8*i.val+j.val,by rw [show upBase 0 = 109440 by rfl]; omega⟩
  V r i j := z ⟨upBase 0+416*r.val+128+12*i.val+j.val,by rw [show upBase 0 = 109440 by rfl]; omega⟩
  Y r i j := z ⟨downBase 0+416*r.val+16*i.val+j.val,by rw [show downBase 0 = 110272 by rfl]; omega⟩
  Z r i j := z ⟨downBase 0+416*r.val+128+24*i.val+j.val,by rw [show downBase 0 = 110272 by rfl]; omega⟩

def tables (z : Param → N) : Net p where
  token c i := z ⟨96*c.val+(dRow i).val,by omega⟩
  position t i := if h : t < 256 then z ⟨24576+96*t+(dRow i).val,by omega⟩ else const p.rows 0
  blocks := []
  γ i := z ⟨490112+(dRow i).val,by omega⟩
  b i := z ⟨490208+(dRow i).val,by omega⟩

variable {m : MathOps} (hm : Signs m) (shape : Spec) (rnd : Rat → Rat)
variable (z : Param → Node p.rows) (b : Fin 4)

/-- The two calls receive the same block input and the same mixed Q/K
rows. The conventional route sums the full Cartesian product. -/
def scores (m : MathOps) (route : Bool) (h : H) (x y : D → N) :=
  if hh : h.val < wide b then
    Prefix.specialScore p shape rnd m route (special p z b ⟨h.val,hh⟩) (layer p z b) x y
  else Prefix.ordinary p shape m (layer p z b) h x y

theorem scores_eq : scores p shape rnd z b m true = scores p shape rnd z b m false := by
  funext h x y
  simp only [scores,Prefix.specialScore,Prefix.keys,↓reduceIte,Bool.false_eq_true,score p]

theorem scheduled_row (h : H) (hh : h.val < wide b) (x : X) (t u : Nat) :
    scores p shape rnd z b m true h (x t) (x u) =
      Scheduled.row p shape rnd m (special p z b ⟨h.val,hh⟩)
        (fun j => Prefix.pre p shape m (layer p z b) (x j)) t u := by
  rw [scores,dite_eq_left hh]
  rfl

/-- Materialize before the nonlinearity and again before the residual.
The down map uses (Y X) Zᵀ, the up map U (X Vᵀ). -/
def pair (m : MathOps) (route : Bool) (x : D → N) : (F → N) × (D → N) :=
  if b.val = 0 then
    let s := special p z 0 ⟨0,by decide⟩
    let input := fun i j => x (i,j)
    let u := if route then factored p s.U s.V input else dense p s.U s.V input
    let up := fun ij : F => store p rnd (u ij.1 ij.2)
    let act := fun i j => activation m (up (i,j))
    let d := if route then Scheduled.leftMap p s.Y s.Z act else dense p s.Y s.Z act
    (up,fun ij => store p rnd (d ij.1 ij.2))
  else
    let l := layer p z b
    let up := linear shape.model.rows l.up x
    (up,linear shape.hidden.rows l.down fun i => activation m (up i))

theorem pair_eq : pair p shape rnd z b m true = pair p shape rnd z b m false := by
  funext x
  simp only [pair,↓reduceIte,Bool.false_eq_true,map_eq p,Scheduled.left_map p]

/-- A cache entry has all 96 ordinary values. Its key is either the
24-channel key or the four projected and four transformed factors. -/
abbrev Key := Sum (R → N) (Bundle p 4 16 × Bundle p 4 16)

def kv (m : MathOps) (x : D → N) (h : H) : Key p × (R → N) :=
  let l := layer p z b
  let key := if hh : h.val < wide b then
      Sum.inr (Prefix.keys p shape m (special p z b ⟨h.val,hh⟩) l x)
    else Sum.inl (Prefix.project p shape m l l.key x h)
  (key,Prefix.project p shape m l l.value x h)

structure Point where
  cache : H → Key p × (R → N)
  visibleScores : H → List N
  projections : (F → N) × (D → N)
  output : D → N

def finish (m : MathOps) (route : Bool) (x : D → N) (att : H × R → N) :=
  let l := layer p z b
  let mid := fun i => plus (linear shape.channels l.output att i) (x i)
  let ff := pair p shape rnd z b m route (normalize m shape.model l.γ₂ l.b₂ mid)
  (ff,fun i => plus (ff.2 i) (mid i))

def point (route : Bool) (x : X) (t : Nat) : Point p :=
  let sc := scores p shape rnd z b m route
  let att := Prefix.heads p hm shape (layer p z b) sc x t
  let f := finish p shape rnd z b m route (x t) att
  ⟨kv p shape z b m (x t),fun h => (visible t).map (fun s => sc h (x t) (x s)),f.1,f.2⟩

theorem point_eq : point p hm shape rnd z b true = point p hm shape rnd z b false := by
  funext x t
  simp only [point,finish,scores_eq p shape rnd,pair_eq p shape rnd]

theorem point_prefix (route : Bool) {x y : X} {t : Nat} (h : Prefix.Through t x y) :
    Prefix.Through t (point p hm shape rnd z b route x) (point p hm shape rnd z b route y) := by
  intro u hu
  let sc := scores p shape rnd z b m route
  have row_eq : ∀ i, (visible u).map (fun v => sc i (x u) (x v)) =
      (visible u).map (fun v => sc i (y u) (y v)) := by
    intro i
    apply List.map_congr_left
    intro v hv
    rw [h u hu,h v (Nat.le_trans ((visible_iff u v).mp hv) hu)]
  have att := Prefix.heads_prefix p hm shape (layer p z b) sc h u hu
  unfold point
  dsimp only
  unfold sc at row_eq att
  rw [att,funext row_eq,h u hu]

/-- Every row returns its block tapes in layer order. This also names
each intermediate independently of the order in which C visits stores. -/
def stack (route : Bool) : List (Fin 4) → X → Nat → (D → N) × List (Point p)
  | [], x, t => (x t,[])
  | i::is, x, t =>
    let a := point p hm shape rnd z i route x
    let next := stack route is (fun j => (a j).output) t
    (next.1,a t::next.2)

theorem stack_eq (bs : List (Fin 4)) :
    stack p hm shape rnd z true bs = stack p hm shape rnd z false bs := by
  induction bs with
  | nil => rfl
  | cons i bs ih =>
    funext x t
    simp only [stack,point_eq,ih]

theorem stack_prefix (route : Bool) (bs : List (Fin 4)) {x y : X} {t : Nat}
    (h : Prefix.Through t x y) :
    Prefix.Through t (stack p hm shape rnd z route bs x) (stack p hm shape rnd z route bs y) := by
  induction bs generalizing x y with
  | nil =>
    intro u hu
    rw [stack,stack,h u hu]
  | cons i bs ih =>
    have ha := point_prefix p hm shape rnd z i route h
    have next := ih (x:=fun j => (point p hm shape rnd z i route x j).output)
      (y:=fun j => (point p hm shape rnd z i route y j).output)
      (fun v hv => congrArg Point.output (ha v hv))
    intro u hu
    simp only [stack,next u hu,ha u hu]

def params (w : V Param) := fun i => Node.param p.rows p.unique w i (p.full i)
def forward (route : Bool) (w : V Param) (x : Nat → C) :=
  let a := params p w
  stack p hm shape rnd a route (ids 4) (Graph.embed (tables p a) x)

theorem forward_eq : forward p hm shape rnd true = forward p hm shape rnd false := by
  funext w x
  simp only [forward,stack_eq]

def logits (route : Bool) (w : V Param) (x : Nat → C) (t : Nat) :=
  let net := tables p (params p w)
  let y := (forward p hm shape rnd route w x t).1
  linear shape.model.rows net.token (normalize m shape.model net.γ net.b y)

theorem logits_eq : logits p hm shape rnd true = logits p hm shape rnd false := by
  funext w x t
  simp only [logits,forward_eq]

theorem prefix_tape (route : Bool) (w : V Param) {x y : Nat → C} {t : Nat}
    (h : Prefix.Through t x y) :
    Prefix.Through t (forward p hm shape rnd route w x) (forward p hm shape rnd route w y) := by
  apply stack_prefix
  intro u hu
  unfold Graph.embed
  rw [h u hu]

theorem causal (route : Bool) (w : V Param) {x y : Nat → C} {t : Nat}
    (h : Prefix.Through t x y) :
    Prefix.Through t (logits p hm shape rnd route w x) (logits p hm shape rnd route w y) := by
  intro u hu
  simp only [logits,prefix_tape p hm shape rnd route w h u hu]

/-- Connect the nested node sums to the scalar Cartesian calculation.
This step uses the complete 65,536-coordinate key image. -/
theorem contraction (q k : Bundle p 4 16) :
    (contract p (ids 4) q k).x =
      Tensor.pair (Tensor.cp (fun i => vals (q i))) (Tensor.cp (fun i => vals (k i))) := by
  rw [Tensor.cp_dot]
  rw [show ids 4 = [0,1,2,3] by decide]
  simp only [contract,Node.sum,times,const,Prefix.fin_sum,Tensor.prod,Tensor.tl]
  rfl

theorem dense_score (h : H) (hh : h.val < wide b) (x y : D → N) :
    let s := special p z b ⟨h.val,hh⟩
    let q := Prefix.factors p shape m (layer p z b) s.query x
    let k := Prefix.factors p shape m (layer p z b) s.key y
    (scores p shape rnd z b m true h x y).x =
      rnd (Tensor.denseScore (fun i j => vals (s.A i j)) (fun i => vals (q i))
        (fun i => vals (k i))) := by
  let s := special p z b ⟨h.val,hh⟩
  have image := Prefix.key_image p (m:=m) shape s (layer p z b) y
  dsimp only [Prefix.keys] at image
  simp only [scores,dite_eq_left hh,Prefix.specialScore,Prefix.keys,↓reduceIte,
    store,Node.unary,times,const,contraction,Tensor.denseScore]
  unfold s at image
  rw [image]
  rw [show ((16 : Nat) : Rat) * ((16 : Nat) : Rat) = 256 by decide +kernel]

theorem dense_map {a b' c e r : Nat} (A : Fin r → Matrix p c a)
    (B : Fin r → Matrix p e b') (x : Matrix p a b') (i : Fin c) (j : Fin e) :
    (dense p A B x i j).x =
      Tensor.denseFFN (fun h u => vals (A h u)) (fun h v => vals (B h v))
        (fun k => vals (x k)) i j := by
  simp only [dense,Node.sum,times,Prefix.fin_sum]
  rfl

/-- Store the causal rows by their prefix. Below capacity only the last
row is new. At capacity the shifted prefix is computed from position zero. -/
def cache (route : Bool) (w : V Param) (s : List C) :=
  (List.range s.length).map fun t => (forward p hm shape rnd route w (Session.atByte s) t).2

def lastRow (route : Bool) (w : V Param) (s : List C) :=
  (forward p hm shape rnd route w (Session.atByte s) (s.length-1)).2

theorem cache_rows (route : Bool) (w : V Param) (s : List C) :
    cache p hm shape rnd route w s = Session.rows (lastRow p hm shape rnd route w) s := by
  apply List.map_congr_left
  intro i hi
  unfold lastRow
  rw [List.length_take,Nat.min_eq_left (List.mem_range.mp hi)]
  exact congrArg Prod.snd (prefix_tape p hm shape rnd route w
    (Prefix.byte_prefix s i) i (Nat.le_refl i))

theorem append (w : V Param) (s : List C) (c : C) (h : s.length ≤ 256) :
    Session.update (lastRow p hm shape rnd true w) 256 s c (cache p hm shape rnd true w s) =
      cache p hm shape rnd false w (Session.append 256 s c) ∧
    (Session.append 256 s c).length ≤ 256 := by
  rw [cache_rows, cache_rows]
  have e : lastRow p hm shape rnd true w = lastRow p hm shape rnd false w := by
    funext s
    simp only [lastRow,forward_eq]
  rw [e]
  exact Session.invalidate _ _ _ _ h

/-- A batch comprises equally long windows. The common lifecycle also
handles epoch boundaries and a frozen suffix via these same logits. -/
def batch (route : Bool) (s : Session.State Param) (data : List C) (len count : Nat) :=
  batchMean (List.range count) fun j =>
    let text := Session.segment data (s.cursor+j*len) len
    let y := logits p hm shape rnd route s.w (Session.atByte text)
    batchMean (List.range len) fun t => nll hm shape.vocab (y t) (Session.atByte text (t+1))

theorem gradient (s : Session.State Param) (data : List C) (len count : Nat) (d : V Param) :
    let a := batch p hm shape rnd true s data len count
    let b' := batch p hm shape rnd false s data len count
    a.x = b'.x ∧ a.back 1 = b'.back 1 ∧ b'.push d = dot p.rows (a.back 1) d ∧
    Session.optimize p (m:=m) rnd s a (count*len) =
      Session.optimize p (m:=m) rnd s b' (count*len) := by
  have e : batch p hm shape rnd true = batch p hm shape rnd false := by
    funext s data len count
    simp only [batch,logits_eq]
  rw [e]
  exact ⟨rfl,rfl,(Rat.one_mul _).symm.trans (Node.paired _ _ _),rfl⟩

/-- M02. Use the address as the draw index, including zero-radius
affine slots. `rnd` is the shared parameter store. -/
def initBlock (seed : Nat) (b : Fin 4) (i : Nat) :=
  let sample := fun radius => rnd (Session.initial radius seed i)
  if i < qBase b then if i < start b + 96 then 1 else 0
  else if i < vBase b then sample (7/40)
  else if i < oBase b then sample (1/25)
  else if i < normBase b then sample (1/50)
  else if i < upBase b then if i < normBase b + 96 then 1 else 0
  else if i < downBase b then sample (if b.val = 0 then 6/25 else 1/25)
  else sample (if b.val = 0 then 9/50 else 1/50)

def initial (seed : Nat) (i : Param) :=
  let k := i.val
  if k < 490304 then
    if k < start 0 then rnd (Session.initial (1/25) seed k)
    else if k < start 1 then initBlock rnd seed 0 k
    else if k < start 2 then initBlock rnd seed 1 k
    else if k < start 3 then initBlock rnd seed 2 k
    else if k < stop 3 then initBlock rnd seed 3 k
    else if k < 490208 then 1 else 0
  else
    let x := rnd (Session.initial (1/8) seed k)
    if (k-490304)/16%16 = (k-490304)%16 then rnd (1+x) else x

def startState (seed : Nat) : Session.State Param :=
  ⟨initial rnd seed,fun _ => 0,fun _ => 0,0,0,seed,[]⟩

theorem initial_factor (seed : Nat) (j : Fin 9) (a : Fin 4) (u v : Fin 16) :
    let i := slot j a u v
    let x := rnd (Session.initial (1/8) seed i.val)
    (startState rnd seed).w i = if u = v then rnd (1+x) else x := by
  have h : ¬ (slot j a u v).val < 490304 := by simp only [slot]; omega
  have d : ((slot j a u v).val - 490304)/16%16 = u.val := by simp only [slot]; omega
  have c : ((slot j a u v).val - 490304)%16 = v.val := by simp only [slot]; omega
  simp only [startState,initial,ite_eq_right h,d,c,Fin.ext_iff]

/-- A witness for *every* seed and every one of the nine operators.
Rounding must preserve the indicated representable endpoints. -/
theorem positive_diagonal (seed : Nat) (j : Fin 9) (a : Fin 4) (u : Fin 16)
    (mono : ∀ x y, x ≤ y → rnd x ≤ rnd y)
    (lo : rnd (-(1/8)) = -(1/8)) (hi : rnd (7/8) = 7/8) :
    0 < (startState rnd seed).w (slot j a u u) := by
  have h := (Session.init_bound (1/8) (by decide +kernel) seed (slot j a u u).val).1
  have hx := mono _ _ h
  rw [lo] at hx
  have h' := mono (7/8) (1 + rnd (Session.initial (1/8) seed (slot j a u u).val)) (by grind)
  rw [hi] at h'
  simp only [initial_factor,↓reduceIte]
  grind

/-- A concrete command stream includes validation, top-k generation,
training with a cursor, and typed refusals. -/
def step (route : Bool) (data : List C) (s : Session.State Param) :=
  Session.stepWith p (m:=m) shape rnd (batch p hm shape rnd route)
    (fun state text => vals (logits p hm shape rnd route state.w
      (Session.atByte text) (text.length-1))) data s

def run (route : Bool) (data : List C) (s : Session.State Param) :
    List Session.Action → Session.State Param × List Session.Answer
  | [] => (s,[])
  | a::as =>
    let (next,out) := step p hm shape rnd route data s a
    let (last,ys) := run route data next as
    (last,out::ys)

theorem trajectory (data : List C) (s : Session.State Param) (acts : List Session.Action) :
    run p hm shape rnd true data s acts = run p hm shape rnd false data s acts := by
  have hb : batch p hm shape rnd true = batch p hm shape rnd false := by
    funext s data len count
    simp only [batch,logits_eq]
  have hs : step p hm shape rnd true = step p hm shape rnd false := by
    funext data s
    simp only [step,hb,logits_eq]
  induction acts generalizing s with
  | nil => rfl
  | cons a as ih => simp only [run,hs,ih]

namespace Cost
open GPT.Accounting GPT.Tensor GPT.ScheduleCost

/-- P counts all active slots, keeping both matrices of every FFN.
Densifying here replaces exactly the nine attention operators. -/
def body :=
  common 256 256 96 + block 96 (qWidth 0) (2*ffnSlots 8 12 16 24 2) +
    repeatCost (block 96 (qWidth 1) (2*96*384)) 3

def localCoefficients := repeatCost (localSlots 4 16) 9
def directCoefficients := repeatCost (directSlots 4 16) 9

theorem sizes :
    body = 490304 ∧ localCoefficients = 9216 ∧ directCoefficients = 38654705664 ∧
    body + localCoefficients = 499520 ∧ body + directCoefficients = 38655195968 ∧
    0 < localCoefficients ∧ directCoefficients = 4194304 * localCoefficients ∧
    77384*(body+localCoefficients) < body+directCoefficients ∧
    body+directCoefficients < 77385*(body+localCoefficients) ∧
    4*directCoefficients = 144*1024^3 ∧ 4*localCoefficients = 36*1024 := by
  simp only [body,localCoefficients,directCoefficients,repeated,flagship.2.1,
    flagship.2.2.1,(ffn_sizes 2).1]
  decide

def stores (n : Nat) := 9*edges n + n*(384+96)
def scoreSlot (n : Nat) (j : Fin 9) (t s : Nat) := j.val*edges n + offset t s
def mapSlot (n t : Nat) (k : Fin 480) := 9*edges n + 480*t + k.val

theorem row_range (n t s : Nat) (j : Fin 9) (hu : s ≤ t) (ht : t < n) :
    j.val*edges n ≤ scoreSlot n j t s ∧ scoreSlot n j t s < (j.val+1)*edges n ∧
      scoreSlot n j t s < 9*edges n := by
  have h := (packed s t hu).2.1
  have mono : edges (t+1) ≤ edges n := by
    have : (t+1)*(t+1+1) ≤ n*(n+1) := Nat.mul_le_mul ht (Nat.succ_le_succ ht)
    have := triangle (t+1)
    have := triangle n
    omega
  have := Nat.mul_le_mul_right (edges n) j.isLt
  rw [Nat.succ_mul] at this
  rw [scoreSlot, Nat.succ_mul]
  omega

theorem unique_score (n t s u v : Nat) (i j : Fin 9) (hs : s ≤ t) (ht : t < n)
    (hv : v ≤ u) (hu : u < n) (eq : scoreSlot n i t s = scoreSlot n j u v) :
    i = j ∧ t = u ∧ s = v := by
  have a := row_range n t s i hs ht
  have b := row_range n u v j hv hu
  have same : i = j := by
    by_cases less : i.val < j.val
    · have : (i.val+1)*edges n ≤ j.val*edges n := Nat.mul_le_mul_right (edges n) less; omega
    by_cases more : j.val < i.val
    · have : (j.val+1)*edges n ≤ i.val*edges n := Nat.mul_le_mul_right (edges n) more; omega
    omega
  subst j
  unfold scoreSlot at eq
  exact ⟨rfl,unique s t v u hs hv (Nat.add_left_cancel eq)⟩

theorem map_range (n t u : Nat) (i j : Fin 480) (ht : t < n) :
    9*edges n ≤ mapSlot n t i ∧ mapSlot n t i < stores n ∧
    (mapSlot n t i = mapSlot n u j ↔ t=u ∧ i=j) := by
  simp only [mapSlot,stores,Fin.ext_iff]
  omega

/-- Shared projection and mixing multiplications in one forward pass.
Normalization, nonlinearities and scalar scales have separate costs. -/
def sharedForward (n : Nat) :=
  work (edges n) n
    (Accounting.attention 96 (qWidth 0) + 3*Accounting.attention 96 (qWidth 1) +
      3*denseBoth + gemm 256 96 1) (7*24+16*24)

def changedForward (n : Nat) :=
  9*work (edges n) n (localSlots 4 16) (meshDot 4 16).1 + hostBoth 2*n

def changedPair (n : Nat) := 9*scheduled n + (hostBoth 2+retainedBack 2)*n

/-- Bounded-memory oracle. Materialize one query per token and one key
per causal edge. Keep an independent nominal transform for reverse. -/
def streamedForward (n : Nat) :=
  9*work (edges n) n (localSlots 4 16 + 3*width 4 16)
    (localSlots 4 16 + 4*width 4 16) + directMaps 2*n

def streamedPair (n : Nat) :=
  streamedForward n + 9*pullKeys 4 16 (edges n) n + freshBack 2*n

theorem products (n : Nat) :
    sharedForward n = 462336*n + 552*edges n ∧
    changedForward n = 30720*n + 612*edges n ∧
    changedPair n = 92160*n + 1908*edges n ∧
    streamedForward n = 9*((1024+3*65536)*n+(1024+4*65536)*edges n) + 221184*n ∧
    streamedPair n = streamedForward n + 9*(208*edges n+2048*n) + 53760*n := by
  simp only [sharedForward,changedForward,changedPair,streamedPair,streamedForward,work,
    repeated,(crossover 2).1,(crossover 2).2.1,gemm_count,flagship.1,
    flagship.2.2.1,flagship_dot.2.1,(ScheduleCost.attention n).2.1,
    (maps 2).2.1,(maps 2).1,(conventional n 2).2.2.1,(reverse_counts ..).2,
    Accounting.attention,show qWidth 0 = 216 by rfl,show qWidth 1 = 176 by rfl]
  omega

theorem context :
    9*edges 256 = 296064 ∧ stores 256 = 418944 ∧ 4*stores 256 = 1675776 ∧
    sharedForward 256 = 136516608 ∧ changedForward 256 = 27996672 ∧
    changedPair 256 = 86358528 ∧ streamedForward 256 = 78426537984 ∧
    streamedPair 256 = 78506600448 ∧
    9*widePair 256 + directPair 256 2 = 20450224128 := by
  have a := products 256
  rw [a.2.2.2.2,a.2.2.2.1,a.1,a.2.1,a.2.2.1,stores,limits.1,
    conventional_full.2.1,conventional_full.2.2.2.1]
  decide

def rowWords := 96+2*216+3*64+96+4*256+3*96+2*384+2*2*192
def adjointWords := 2*96+2*216+3*64+96
def boundaryWords := (4+2)*96+256

/-- The simultaneously live arrays inside one compact engine with
one or four Row pools. Add Engine, Mesh handles/payloads, and callers. -/
def arrays (n pools : Nat) :=
  8*(n*(boundaryWords+pools*rowWords+adjointWords)+stores n+9*4*edges n)
    + 24*9*64*(n+1)

theorem live (n : Nat) :
    rowWords = 3664 ∧ adjointWords = 912 ∧ boundaryWords = 832 ∧
    arrays n 4 = arrays n 1 + 87936*n ∧
    arrays 256 4 = 49965568 ∧ arrays 256 1 = 27453952 ∧
    2*width 4 16*16 = 2097152 ∧ 24*(9*1024+2*832) = (261120 : Nat) := by
  simp only [arrays,stores,rowWords,adjointWords,boundaryWords,limits.1,flagship.1,true_and,and_true]
  omega

end Cost
end GPT.Combined
