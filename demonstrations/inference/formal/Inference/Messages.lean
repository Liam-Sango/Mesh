import Inference.Decomposition

namespace Inference

def run (m : Mode) (d : Domains) (f : Model) : Plan → Field
  | .input j => f j
  | .join a b => fun x => run m d f a x * run m d f b x
  | .hide l p => aggregate m d l (run m d f p)

-- Every internal node denotes the dense message of its side on all
-- separator assignments. Reroot to obtain either direction or a bag.
theorem subtree (m : Mode) (d : Domains) {s : Scopes} {f : Model}
    (hf : respects s f) (hp : Positive f) (p : Plan) (h : separated s p) :
    run m d f p = aggregate m d (hidden p) (product f (slots p)) := by
  induction p with
  | input i =>
    funext x
    simp only [run, hidden, slots, aggregate, product, Rat.mul_one]
  | hide l p ih =>
    simp only [hidden,slots,run,ih h,series]
  | join a b ia ib =>
    obtain ⟨ha,hb,ab,ba⟩ := h
    have split := split_regions m d (hidden a) (hidden b) _ _
      (product_pos f hp (slots a)) (product_pos f hp (slots b))
      (region_local hf _ _ ab) (region_local hf _ _ ba)
    have prod : product f (slots a ++ slots b) =
        fun x => product f (slots a) x * product f (slots b) x :=
      funext (product_append _ _ _)
    funext x
    simp only [run,hidden,slots,ia ha,ib hb,prod,split]

theorem pipeline (m : Mode) (d : Domains) {s : Scopes} {f : Model}
    (hf : respects s f) (hp : Positive f) {ids axes : List Nat} {p : Plan}
    (cert : Valid s ids axes p) (x : Env) :
    run m d f p x = collect m (worlds d axes x) (product f ids) := by
  rw [subtree m d hf hp _ cert.localTest, ownership f cert.owners,
    any_order _ _ cert.variables, enumerate _ _ _ _ (product_pos f hp ids)]

theorem condition (m : Mode) (d : Domains) (cut residual : List Nat) (f : Field)
    (h : ∀ x, 0 ≤ f x) (x : Env) :
    aggregate m d cut (aggregate m d residual f) x =
      collect m (worlds d (cut ++ residual) x) f := by
  rw [← series, enumerate _ _ _ _ h]

theorem recover_bag (d : Domains) {s : Scopes} {f : Model}
    (hf : respects s f) (hp : Positive f) {ids axes : List Nat}
    {a b : Plan} (ha : Valid s ids axes a) (hb : Valid s ids axes b) :
    run .total d f a = run .total d f b := by
  funext x
  rw [pipeline _ _ hf hp ha, pipeline _ _ hf hp hb]

end Inference
