import Inference.Composition

namespace Inference

-- Signed observation channels use ordinary addition, never maximum.
-- Unlike probabilities, a score or a weighted score may be negative.
def amount (h : Model) : List Nat → Field
  | [] => fun _ => 0
  | j::js => fun x => h j x + amount h js x

def weighted (f h : Model) (ids : List Nat) : Field :=
  fun x => product f ids x * amount h ids x

theorem amount_append (h : Model) (l r : List Nat) (x : Env) :
    amount h (l ++ r) x = amount h l x + amount h r x := by
  induction l with
  | nil => exact (Rat.zero_add _).symm
  | cons i l ih => simp only [List.cons_append,amount,ih,Rat.add_assoc]

theorem amount_perm (h : Model) {l r : List Nat} (perm : l.Perm r) :
    amount h l = amount h r := by
  induction perm with
  | nil => rfl
  | cons i _ ih => funext x; simp only [amount,ih]
  | swap i j l => funext x; simp only [amount]; grind
  | trans _ _ h k => exact h.trans k

theorem score_local {s : Scopes} {h : Model} (hs : respects s h)
    (axes ids : List Nat) (legal : avoids s axes ids) :
    independent axes (amount h ids) := by
  intro i hi x v
  induction ids with
  | nil => rfl
  | cons j js ih =>
    have hj : h j (put x i v) = h j x := by
      apply hs
      intro k hk
      have ne : i ≠ k := fun e => legal i hi j (by simp) (e.symm ▸ hk)
      simp [put,ne]
    have tail : avoids s axes js := fun k h m hm => legal k h m (by simp [hm])
    simp only [amount, hj, ih tail]

theorem weighted_local {s : Scopes} {f h : Model} (hf : respects s f) (hh : respects s h)
    (axes ids : List Nat) (legal : avoids s axes ids) :
    independent axes (weighted f h ids) := by
  intro i hi x v
  unfold weighted
  rw [region_local hf _ _ legal i hi, score_local hh _ _ legal i hi]

theorem signed_scale (xs : List Nat) (f : Nat → Rat) (c : Rat) :
    collect .total xs (fun i => f i * c) = collect .total xs f * c := by
  induction xs with
  | nil => exact (Rat.zero_mul _).symm
  | cons i xs ih =>
    change f i * c + collect .total xs _ = (f i + collect .total xs f) * c
    rw [ih,Rat.add_mul]

theorem signed_outside (d : Domains) (is : List Nat) (g f : Field)
    (h : independent is g) (x : Env) :
    aggregate .total d is (fun z => f z * g z) x = aggregate .total d is f x * g x := by
  induction is generalizing x with
  | nil => rfl
  | cons i is ih =>
    have hi := h i (by simp)
    have ht : independent is g := fun j hj => h j (by simp [hj])
    simp only [aggregate, ih ht, hi, signed_scale]

theorem signed_split (d : Domains) (l r : List Nat) (f g : Field)
    (hl : independent l g) (hr : independent r f) (x : Env) :
    aggregate .total d (l ++ r) (fun z => f z * g z) x =
      aggregate .total d l f x * aggregate .total d r g x := by
  have cut : aggregate .total d r (fun z => f z * g z) =
      fun z => f z * aggregate .total d r g z := by
    funext z
    rw [show (fun z => f z * g z) = (fun z => g z * f z) by funext w; exact Rat.mul_comm _ _,
        signed_outside d r f g hr, Rat.mul_comm]
  rw [series,cut]
  exact signed_outside _ _ _ _ (independent_after .total d l r _ hl) _

theorem linear (d : Domains) (l : List Nat) (f g : Field) (x : Env) :
    aggregate .total d l (fun z => f z + g z) x =
      aggregate .total d l f x + aggregate .total d l g x := by
  induction l generalizing x with
  | nil => rfl
  | cons i l ih =>
    simp only [aggregate,ih]
    exact collect_mix .total _ _ _

theorem signed_enumerate (d : Domains) (l : List Nat) (f : Field) (x : Env) :
    aggregate .total d l f x = collect .total (worlds d l x) f := by
  induction l generalizing x with
  | nil => exact (Rat.add_zero _).symm
  | cons i l ih => simp only [aggregate,worlds,flatten,ih]

-- Second coordinate of S54. The first coordinate is S52's mass.
def channel (d : Domains) (f h : Model) : Plan → Field
  | .input i => fun x => f i x * h i x
  | .join a b => fun x => channel d f h a x * run .total d f b x +
      run .total d f a x * channel d f h b x
  | .hide l p => aggregate .total d l (channel d f h p)

theorem channel_tree (d : Domains) {s : Scopes} {f h : Model}
    (hf : respects s f) (hp : Positive f) (hh : respects s h)
    (p : Plan) (sep : separated s p) :
    channel d f h p = aggregate .total d (hidden p) (weighted f h (slots p)) := by
  induction p with
  | input i =>
    funext x
    simp only [channel,hidden,slots,aggregate,weighted,amount,product,Rat.add_zero,Rat.mul_one]
  | hide l p ih => simp only [channel,hidden,slots,ih sep,series]
  | join a b ha hb =>
    obtain ⟨sa,sb,ab,ba⟩ := sep
    have pair : weighted f h (slots a ++ slots b) =
        fun x => weighted f h (slots a) x * product f (slots b) x +
          product f (slots a) x * weighted f h (slots b) x := by
      funext x
      simp only [weighted,product_append,amount_append]
      grind
    funext x
    simp only [channel,hidden,slots,ha sa,hb sb,subtree .total d hf hp a sa,
      subtree .total d hf hp b sb,pair]
    rw [linear, signed_split d _ _ _ _ (region_local hf _ _ ab) (weighted_local hf hh _ _ ba),
      signed_split d _ _ _ _ (weighted_local hf hh _ _ ab) (region_local hf _ _ ba)]

theorem signed_result (j : Job) (h : Model) (hh : respects j.s h)
    {axes : List Nat} {p : Plan} (cert : Valid j.s j.ids axes p) (x : Env) :
    channel j.d j.f h p x = collect .total (worlds j.d axes x)
      (fun y => product j.f j.ids y * amount h j.ids y) := by
  rw [channel_tree _ j.localRows j.nonnegative hh _ cert.localTest,
    any_order _ _ cert.variables, signed_enumerate]
  apply collect_congr
  intro y
  unfold weighted
  rw [ownership j.f cert.owners,amount_perm h cert.owners]

theorem score_mean (j : Job) (h : Model) (hh : respects j.s h)
    {p : Plan} (cert : Valid j.s j.ids j.axes p) (x : Env) :
    normal (run .total j.d j.f p x) (channel j.d j.f h p x) =
      normal (collect .total (worlds j.d j.axes x) (product j.f j.ids))
        (collect .total (worlds j.d j.axes x) (weighted j.f h j.ids)) := by
  rw [pipeline _ _ j.localRows j.nonnegative cert, signed_result _ _ hh cert]
  rfl

-- The score route prepares a complete job after any change. A hit is
-- permitted only on that same input. Each element is a requested score
-- at a committed boundary, including queries after a restore.
structure ScoreRead where
  job : Job
  score : Model
  localScore : respects job.s score
  plan : Plan
  valid : Valid job.s job.ids job.axes plan
  base : Env

def readMean (r : ScoreRead) :=
  normal (run .total r.job.d r.job.f r.plan r.base)
    (channel r.job.d r.job.f r.score r.plan r.base)

def denseMean (r : ScoreRead) :=
  let xs := worlds r.job.d r.job.axes r.base
  normal (collect .total xs (product r.job.f r.job.ids))
    (collect .total xs (weighted r.job.f r.score r.job.ids))

theorem score_sequence (reads : List ScoreRead) :
    reads.map readMean = reads.map denseMean := by
  apply List.map_congr_left
  intro r _
  exact score_mean _ _ r.localScore r.valid r.base

end Inference
