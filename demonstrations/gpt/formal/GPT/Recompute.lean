import GPT.Accounting

namespace GPT.Recompute
variable {X T G : Type}

/-- X is a token block, T the local attention and FFN tape, G the
incoming hidden cotangents paired with accumulated parameter gradients.
Weights and positional coordinates stay frozen during replay. -/
structure Layer (X T G : Type) where
  fwd : X → X × T
  back : X → T → G → G

def retained : List (Layer X T G) → X → (X → G) → X × G
  | [], x, seed => (x,seed x)
  | l::t, x, seed =>
    let p := l.fwd x
    let r := retained t p.1 seed
    (r.1,l.back x p.2 r.2)

def checkpoints : List (Layer X T G) → X → X × List (Layer X T G × X)
  | [], x => (x,[])
  | l::t, x =>
    let r := checkpoints t (l.fwd x).1
    (r.1,(l,x)::r.2)

def replay : List (Layer X T G × X) → G → G
  | [], g => g
  | (l,x)::t, g => l.back x (l.fwd x).2 (replay t g)

theorem same (ls : List (Layer X T G)) (x : X) (seed : X → G) :
    let r := checkpoints ls x
    (r.1,replay r.2 (seed r.1)) = retained ls x seed := by
  induction ls generalizing x with
  | nil => rfl
  | cons l t ih =>
    simp only [checkpoints,replay,retained]
    rw [← ih]

theorem visits (ls : List (Layer X T G)) (x : X) :
    (checkpoints ls x).2.length = ls.length := by
  induction ls generalizing x with
  | nil => rfl
  | cons l t ih => simp only [checkpoints,List.length_cons,ih]

def saved (count l d t h f v q : Nat) :=
  count * (Accounting.layers d t h f q + (l+2)*d + v)

theorem payload (b : Nat) (pos : 0 < b) :
    8*saved b 4 96 256 4 384 256 136 = 27520*b ∧
    8*saved b 4 96 256 4 384 256 136 < 8*Accounting.tape b 4 96 256 4 384 256 136 := by
  rw [(Accounting.tape_words b).1]
  unfold saved Accounting.layers
  constructor <;> omega

end GPT.Recompute
