import GPT.TensorRank

namespace GPT.Tensor
variable {d n : Nat}

def selector (v : Ix d n) : Bundle d n := fun i => basis (axis v i)

theorem column (A : Factors d n) (u v : Ix d n) :
    dense A (cp (selector v)) u = kron A u v := by
  rw [dense_cp, cp_prod, kron_prod]
  apply congrArg prod
  funext i
  exact basis_read _ _

theorem row (A : Factors d n) (u v : Ix d n) :
    dense (tFactors A) (cp (selector u)) v = kron A u v := by
  rw [column, kron_transpose]

theorem difference (A B : Factors d n) (u v : Ix d n) :
    dense A (cp (selector v)) u - dense B (cp (selector v)) u =
      kron A u v - kron B u v := by
  rw [column, column]

/-- Four binary32 coefficients with the least possible increment above
    one. The unreduced numerator is odd and lies in [2^92,2^93). -/
theorem expansion_bits :
    let k := (2^23 + 1 : Nat)^4
    k % 2 = 1 ∧ 2^92 ≤ k ∧ k < 2^93 := by decide

end GPT.Tensor
