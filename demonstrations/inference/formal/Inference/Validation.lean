import Inference.Reports

namespace Inference

-- Validation supplies a numbering in which every parent precedes its
-- child. Any directed path then strictly increases the number.
inductive Path (edge : Nat → Nat → Prop) : Nat → Nat → Prop where
  | one {i j} (h : edge i j) : Path edge i j
  | next {i j k} (p : Path edge i j) (h : edge j k) : Path edge i k

theorem acyclic {edge : Nat → Nat → Prop} (order : Nat → Nat)
    (valid : ∀ i j, edge i j → order i < order j) (i : Nat) :
    ¬ Path edge i i := by
  have inc : ∀ a b, Path edge a b → order a < order b := by
    intro a b h
    induction h with
    | one e => exact valid _ _ e
    | next _ e ih => exact Nat.lt_trans ih (valid _ _ e)
  exact fun h => Nat.lt_irrefl _ (inc _ _ h)

-- Each child index names exactly one factor. Peel sinks in reverse
-- topological order. No remaining mechanism may depend on this sink.
inductive Mechanisms (d : Domains) (s : Scopes) (f : Model) : List Nat → Prop where
  | nil : Mechanisms d s f []
  | cons (i : Nat) (rest : List Nat) (tail : Mechanisms d s f rest)
      (distinct : i ∉ rest) (unused : avoids s [i] rest)
      (row : ∀ x, collect .total (List.range (d i)) (fun v => f i (put x i v)) = 1) :
      Mechanisms d s f (i::rest)

theorem dag_mass (d : Domains) (s : Scopes) (f : Model) (axes : List Nat)
    (valid : Mechanisms d s f axes) (hf : respects s f) (hp : Positive f) (x : Env) :
    collect .total (worlds d axes x) (product f axes) = 1 := by
  rw [← enumerate _ _ _ _ (product_pos f hp axes)]
  induction valid with
  | nil => rfl
  | cons i rest _ _ unused row ih =>
    have step : aggregate .total d [i] (product f (i::rest)) = product f rest := by
      funext y
      rw [product, outside _ _ _ _ _ (region_local hf _ _ unused) (product_pos _ hp _)]
      simp only [aggregate]
      rw [row y, Rat.one_mul]
    rw [any_order _ _ (List.perm_append_singleton i rest).symm,series,step]
    exact ih

-- Populate the reordered table using the original projected coordinates.
-- Any legal representative of a destination slot gives the same source row.
theorem repack (d : Domains) {src dst : List Nat} (perm : src.Perm dst)
    (x y : Env) (hx : inRange d x dst) (hy : inRange d y dst)
    (same : offset d x dst = offset d y dst) :
    offset d x src = offset d y src := by
  have atSrc : sameOn src x y :=
    fun i hi => index_unique d x y dst hx hy same i (perm.mem_iff.mp hi)
  clear perm
  induction src with
  | nil => rfl
  | cons i rest ih =>
    rw [offset,offset,atSrc i (by simp),ih (fun j hj => atSrc _ (by simp [hj]))]

-- A staged change is complete before any dirty slot is read. Missing
-- references choose keep. A committed replacement discards all old keys.
def stage (next : Option Job) := match next with
  | none => Action.keep
  | some job => Action.reload job

theorem transaction (j : Job) (n : Option Job) :
    nextJob j (stage n) = n.getD j ∧ step (fresh j) (stage n) = fresh (n.getD j) := by
  cases n <;> exact ⟨rfl,rfl⟩

theorem reconnect (a b : Job) (m : Mode) (p : Plan)
    (valid : Valid a.s a.ids a.axes p) (x : Env) :
    step (step (fresh a) (stage (some b))) (stage (some a)) m p x =
      collect m (worlds a.d a.axes x) (product a.f a.ids) :=
  pipeline _ _ a.localRows a.nonnegative valid x

theorem batch_covers (a b c : Model) (left right : List Nat)
    (l : Covers a b left) (r : Covers b c right) : Covers a c (left ++ right) := by
  intro i outside
  simp at outside
  exact (l _ outside.1).trans (r _ outside.2)

end Inference
