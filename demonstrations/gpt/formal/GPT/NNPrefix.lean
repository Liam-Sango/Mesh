import GPT.Rewrite
import GPT.Session

/-! Prefix independence for the actual score, attention and block definitions.
The cache interpretation retains the active keys and all values. Its entries
are nodes, so the result includes their stored scalar values. -/
namespace GPT.NN.Prefix
open GPT.Rewrite GPT.NN.Node
variable {ρ α : Type} [DecidableEq ρ] (p : Axis ρ) {m : MathOps} (hm : Signs m)
variable (shape : Spec) (rnd : Rat → Rat) {n r : Nat}
local notation "N" => Node p.rows
local notation "X" => Graph.State N D

def Through (t : Nat) (x y : Nat → α) := ∀ u, u ≤ t → x u = y u

theorem peak_on {s : List α} (ne : s ≠ []) {x y : V α} (h : ∀ i ∈ s, x i = y i) :
    peak x s = peak y s := by
  obtain ⟨⟨i, hi, ei⟩, ux⟩ := peak_max x ne
  obtain ⟨⟨j, hj, ej⟩, uy⟩ := peak_max y ne
  apply Rat.le_antisymm
  · rw [← ei, h i hi]; exact uy i hi
  · rw [← ej, ← h j hj]; exact ux j hj

/-- A masked aggregate is independent of the functions outside its list.
This covers the row maximum, partition and softmax differential as well
as the values being mixed. -/
theorem aggregate_on {s : List α} (ne : s ≠ []) {x y v w : α → N}
    (hx : ∀ i ∈ s, x i = y i) (hv : ∀ i ∈ s, v i = w i) :
    aggregate hm s ne x v = aggregate hm s ne y w := by
  have a : peak (vals x) s = peak (vals y) s :=
    peak_on ne (fun i hi => congrArg Node.x (hx i hi))
  let b := peak (vals y) s
  have hz : partition m s b (vals x) = partition m s b (vals y) := by
    apply total_eq; intro i hi
    unfold numer vals; rw [hx i hi]
  have probOn : ∀ i ∈ s, prob m s b (vals x) i = prob m s b (vals y) i := by
    intro i hi
    unfold prob; rw [hz]; unfold numer vals; rw [hx i hi]
  apply Node.extensional p.unique p.full
  · change dot s (prob m s (peak (vals x) s) (vals x)) (vals v) =
        dot s (prob m s b (vals y)) (vals w)
    rw [a]
    apply total_eq; intro i hi
    rw [probOn i hi]; unfold vals; rw [hv i hi]
  · intro d
    have posX : 0 < partition m s b (vals x) := partition_pos ne (fun _ _ => hm.exp _)
    have posY : 0 < partition m s b (vals y) := partition_pos ne (fun _ _ => hm.exp _)
    have avg : dot s (prob m s b (vals x)) (tangents x d) =
        dot s (prob m s b (vals y)) (tangents y d) := by
      apply total_eq; intro i hi
      rw [probOn i hi]; unfold tangents; rw [hx i hi]
    simp only [aggregate, a]
    congr 1
    · apply total_eq; intro i hi
      dsimp only
      rw [softmax_jet posX, softmax_jet posY, avg, probOn i hi]
      unfold tangents vals; rw [hx i hi, hv i hi]
    · apply total_eq; intro i hi
      rw [probOn i hi]; unfold tangents; rw [hv i hi]

def pre (m : MathOps) (w : Layer p) (z : D → N) :=
  normalize m shape.model w.γ₁ w.b₁ z
def project (m : MathOps) (w : Layer p) (A : H → R → D → N)
    (z : D → N) (h : H) := linear shape.model.rows (A h) (pre p shape m w z)
def ordinary (m : MathOps) (w : Layer p) (h : H) (q k : D → N) :=
  times (const p.rows (shape.scale m)) (sum shape.width.rows (fun i =>
    times (project p shape m w w.query q h i) (project p shape m w w.key k h i)))

def factors (m : MathOps) (w : Layer p) (A : Fin 4 → Fin n → D → N)
    (z : D → N) : Bundle p 4 n :=
  fun i l => squash m (linear shape.model.rows (A i) (pre p shape m w z) l)
def keys (m : MathOps) (a : Special p n r) (w : Layer p) (z : D → N) :=
  let k := factors p shape m w a.key z
  (k, localKey p a.A k)
def specialScore (m : MathOps) (route : Bool) (a : Special p n r) (w : Layer p)
    (q k : D → N) :=
  let query := factors p shape m w a.query q
  let key := keys p shape m a w k
  let v := if route then contract p (ids 4) query key.2
    else expand p (ids 4) a.A query key.1
  store p rnd (times (const p.rows (1 / ((n : Rat)*n))) v)

omit [DecidableEq ρ] in
theorem tensor_rows (route : Bool) (a : Special p n r) (w : Layer p) (x : X) (t u : Nat) :
    tensor p rnd route shape m a (fun i => pre p shape m w (x i)) t u =
      specialScore p shape rnd m route a w (x t) (x u) := rfl

def scoreRow (m : MathOps) (route : Bool) (family : Family) (a : Special p n r)
    (w : Layer p) (h : H) (q k : D → N) :=
  if family = .expanded ∧ h = (0 : H) then specialScore p shape rnd m route a w q k
  else ordinary p shape m w h q k

def heads (w : Layer p) (sc : H → (D → N) → (D → N) → N) (x : X) (t : Nat)
    (j : H × R) :=
  aggregate hm (visible t) (visible_nonempty t)
    (fun u => sc j.1 (x t) (x u)) (fun u => project p shape m w w.value (x u) j.1 j.2)

theorem heads_prefix (w : Layer p) (sc : H → (D → N) → (D → N) → N)
    {x y : X} {t : Nat} (h : Through t x y) :
    Through t (heads p hm shape w sc x) (heads p hm shape w sc y) := by
  intro u hu
  funext j
  apply aggregate_on p hm
  · intro v hv
    rw [h u hu, h v (Nat.le_trans ((visible_iff u v).mp hv) hu)]
  · intro v hv
    rw [h v (Nat.le_trans ((visible_iff u v).mp hv) hu)]

def feed (m : MathOps) (w : Layer p) (z : D → N) :=
  linear shape.hidden.rows w.down (fun i => activation m (linear shape.model.rows w.up z i))
def finish (m : MathOps) (w : Layer p) (ff : (D → N) → D → N)
    (x : D → N) (att : H × R → N) :=
  let mid := fun i => plus (linear shape.channels w.output att i) (x i)
  let z := normalize m shape.model w.γ₂ w.b₂ mid
  fun i => plus (ff z i) (mid i)

theorem block_prefix (w : Layer p) {x y : X} {t : Nat} (h : Through t x y) :
    Through t (Graph.block hm shape w x) (Graph.block hm shape w y) := by
  intro u hu
  let sc := ordinary p shape m w
  let rest := finish p shape m w (feed p shape m w)
  change rest (x u) (heads p hm shape w sc x u) = rest (y u) (heads p hm shape w sc y u)
  rw [h u hu, heads_prefix p hm shape w sc h u hu]

theorem first_prefix (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    {x y : X} {t : Nat} (h : Through t x y) :
    Through t (first p hm shape rnd route family a w x)
      (first p hm shape rnd route family a w y) := by
  intro u hu
  let sc := scoreRow p shape rnd m route family a w
  let ff := fun z => if family = .structured then structured p rnd route m a z
    else feed p shape m w z
  let rest := finish p shape m w ff
  change rest (x u) (heads p hm shape w sc x u) = rest (y u) (heads p hm shape w sc y u)
  rw [h u hu, heads_prefix p hm shape w sc h u hu]

/-- The expanded first head uses four projected key factors in place of
its ordinary key. Every head retains its ordinary projected values. -/
structure KV where
  key : H → Option (R → N)
  value : H → R → N

def row (m : MathOps) (wide : Bool) (w : Layer p) (x : D → N) : KV p where
  key h := if wide ∧ h = 0 then none else some (project p shape m w w.key x h)
  value := project p shape m w w.value x

def later : List (Layer p) → X → Nat → List (KV p)
  | [], _, _ => []
  | w :: ws, x, u => row p shape m false w (x u) ::
      later ws (Graph.block hm shape w x) u

theorem stack_prefix (bs : List (Layer p)) {x y : X} {t : Nat} (h : Through t x y) :
    Through t (Graph.stack hm shape bs x) (Graph.stack hm shape bs y) ∧
    Through t (later p hm shape bs x) (later p hm shape bs y) := by
  induction bs generalizing x y with
  | nil => exact ⟨h, fun _ _ => rfl⟩
  | cons w bs ih =>
    obtain ⟨hs, hr⟩ := ih (block_prefix p hm shape w h)
    refine ⟨hs, ?_⟩
    intro u hu
    rw [later, later, h u hu, hr u hu]

structure Entry (n : Nat) where
  layers : List (KV p)
  special : Option (Bundle p 4 n × Bundle p 4 n)

def entry (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (input : Nat → C) (u : Nat) : Entry p n :=
  let x := Graph.embed net input
  let y := first p hm shape rnd route family a w x
  { layers := row p shape m (decide (family = .expanded)) w (x u) ::
      later p hm shape net.blocks y u
    special := if family = .expanded then some (keys p shape m a w (x u)) else none }

/-- For either route, full logits and all active KV projections agree at
each position of a common prefix, including the transformed tensor key. -/
theorem model_prefix (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) {input input' : Nat → C} {t : Nat} (h : Through t input input') :
    Through t (model p hm shape rnd route family a w net input)
      (model p hm shape rnd route family a w net input') ∧
    Through t (entry p hm shape rnd route family a w net input)
      (entry p hm shape rnd route family a w net input') := by
  have h₀ : Through t (Graph.embed net input) (Graph.embed net input') := by
    intro u hu
    unfold Graph.embed; rw [h u hu]
  have h₁ := first_prefix p hm shape rnd route family a w h₀
  obtain ⟨hs, hr⟩ := stack_prefix p hm shape net.blocks h₁
  constructor
  · intro u hu
    simp only [model, hs u hu]
  · intro u hu
    simp only [entry, h₀ u hu, hr u hu]

theorem fin_sum (x : V (Fin n)) : total (ids n) x = GPT.Tensor.sum x := by
  induction n with
  | zero => rfl
  | succ n ih =>
    rw [ids, List.finRange_succ, total_cons, GPT.Tensor.sum, ← ih]
    simp only [total, List.map_map]
    rfl

omit [DecidableEq ρ] in
/-- The dense score cache has all n^4 coordinates. Expanding the local
transformed factors in an Entry gives exactly that key. -/
theorem key_image (a : Special p n r) (w : Layer p) (x : D → N) :
    let k := keys p shape m a w x
    GPT.Tensor.dense (fun i j => vals (a.A i j)) (GPT.Tensor.cp (fun i => vals (k.1 i))) =
      GPT.Tensor.cp (fun i => vals (k.2 i)) := by
  dsimp only
  rw [GPT.Tensor.dense_cp]
  apply congrArg GPT.Tensor.cp
  funext i j
  exact (fin_sum (fun l => (a.A i j l).x * (factors p shape m w a.key x i l).x)).symm

theorem entry_eq (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (input : Nat → C) (u : Nat) :
    entry p hm shape rnd true family a w net input u =
      entry p hm shape rnd false family a w net input u := by
  simp only [entry, first_eq]

/-- Recompute every position using the entire prompt as the byte source.
Use index zero for the first retained byte, including after eviction. -/
def cache (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (s : List C) :=
  (List.range s.length).map (entry p hm shape rnd route family a w net (Session.atByte s))

def lastRow (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (s : List C) :=
  entry p hm shape rnd route family a w net (Session.atByte s) (s.length-1)

theorem byte_prefix (s : List C) (u : Nat) :
    Through u (Session.atByte s) (Session.atByte (s.take (u+1))) := by
  intro v hv
  unfold Session.atByte
  rw [List.getElem?_take_of_lt (by omega)]

theorem cache_eq (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (s : List C) :
    cache p hm shape rnd route family a w net s =
      Session.rows (lastRow p hm shape rnd route family a w net) s := by
  apply List.map_congr_left
  intro i hi
  have h := List.mem_range.mp hi
  have e := (model_prefix p hm shape rnd route family a w net (byte_prefix s i)).2
    i (Nat.le_refl i)
  unfold lastRow
  rw [List.length_take, Nat.min_eq_left h]
  exact e

theorem cache_routes (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (s : List C) :
    cache p hm shape rnd true family a w net s =
      cache p hm shape rnd false family a w net s := by
  apply List.map_congr_left
  exact fun i _ => entry_eq p hm shape rnd family a w net (Session.atByte s) i

/-- This instantiates Session.invalidate with the actual projected rows
of each contextual layer. -/
theorem cache_update (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (k : Nat) (s : List C) (b : C) (h : s.length ≤ k) :
    Session.update (lastRow p hm shape rnd route family a w net) k s b
        (cache p hm shape rnd route family a w net s) =
      cache p hm shape rnd route family a w net (Session.append k s b) ∧
    (Session.append k s b).length ≤ k := by
  rw [cache_eq, cache_eq]
  exact Session.invalidate _ _ _ _ h

theorem prompt_logits (route : Bool) (family : Family) (a : Special p n r) (w : Layer p)
    (net : Net p) (s : List C) (u : Nat) (hu : u < s.length) :
    model p hm shape rnd route family a w net (Session.atByte s) u =
      model p hm shape rnd route family a w net (Session.atByte (s.take (u+1)))
        ((s.take (u+1)).length-1) := by
  rw [List.length_take, Nat.min_eq_left hu]
  exact (model_prefix p hm shape rnd route family a w net (byte_prefix s u)).1 u (Nat.le_refl u)

end GPT.NN.Prefix
