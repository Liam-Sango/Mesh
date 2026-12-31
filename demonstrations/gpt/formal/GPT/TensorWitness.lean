import GPT.TensorHead

namespace GPT.Tensor
variable {d n : Nat}

/-- The leading factor is separated from the remaining axes in every
    unfolding. Any nonzero 2-by-2 minor refutes this family. -/
theorem minor (A : Factors (d+1) n) (a b c e : Fin n) (u v w x : Ix d n) :
    kron A (a,u) (b,v) * kron A (c,w) (e,x) =
    kron A (a,w) (b,x) * kron A (c,u) (e,v) := by
  simp only [kron]
  grind

def ones : Factors 4 16 := fun _ _ _ => 1
def origin : Ix 4 16 := (0,0,0,0,())
def edited (u v : Ix 4 16) := kron ones u v + if u = origin ∧ v = origin then 1 else 0

theorem admissible (u v : Ix 4 16) : kron ones u v = 1 := by
  simp [kron,ones,tl]

theorem outside : ¬ ∃ A : Factors 4 16, ∀ u v, kron A u v = edited u v := by
  rintro ⟨A,h⟩
  have p := minor A 0 0 1 0 (0,0,0,()) (0,0,0,()) (1,0,0,()) (0,0,0,())
  simp only [h] at p
  exact (by decide +kernel : ¬ (edited (0,0,0,0,()) (0,0,0,0,()) *
    edited (1,1,0,0,()) (0,0,0,0,()) =
    edited (0,1,0,0,()) (0,0,0,0,()) * edited (1,0,0,0,()) (0,0,0,0,()))) p

/-- Exact two-key fixture in reference/routes.c. -/
def two {α : Type} (x y : α) : Fin 2 → α := fun i => if i = 0 then x else y
def fixtureA : Factors 2 2 :=
  two (two (two 1 2) (two 0 2)) (two (two 1 2) (two (-1) (-2)))
def fixtureQ : Bundle 2 2 := two (two 1 (-1)) (two 1 (-2))
def fixtureK : Fin 2 → Bundle 2 2 :=
  two (two (two 1 2) (two 1 1)) (two (two 1 2) (two 2 (-2)))

theorem witness :
    pair (cp fixtureQ) (dense fixtureA (cp (fixtureK 0))) = 9 ∧
    pair (cp fixtureQ) (dense fixtureA (cp (fixtureK 1))) = -6 ∧
    modes fixtureA (cp (fixtureK 0)) (0,1,()) = -15 ∧
    gradA fixtureA fixtureQ (fixtureK 0) 256 0 0 0 = 9 := by
  rw [dense_cp,dense_cp,cp_dot,cp_dot,modes_eq,dense_cp]
  decide +kernel

end GPT.Tensor
