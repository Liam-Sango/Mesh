import Structures.Linear

namespace Structures

-- Blocks may have different interior index types. Store a response for
-- the current load and an extension operator for arbitrary boundary data.
structure Interior (ι κ : Type) where
  A : Op κ κ
  C : Op ι κ
  D : Op κ ι
  f : V κ
  z : V κ
  W : Op ι κ
  lin : Lin A
  back : Lin D
  inject : ∀ x y, A x = A y → x = y
  load : A z = f
  column : ∀ y, A (W y) = C y

variable {ι κ β : Type}

def recover (m : Interior ι κ) (y : V ι) := ax m.z (-1) (m.W y)

theorem local_balance (m : Interior ι κ) (y : V ι) :
    ax (m.A (recover m y)) 1 (m.C y) = m.f := by
  unfold recover
  rw [m.lin,m.load,m.column]
  funext i
  unfold ax
  grind

theorem local_unique (m : Interior ι κ) (y : V ι) (x : V κ)
    (h : ax (m.A x) 1 (m.C y) = m.f) : x = recover m y := by
  apply m.inject
  funext i
  have v := congrFun ((local_balance m y).trans h.symm) i
  unfold ax at v
  grind

def plusFields (s : List β) (v : β → V ι) : V ι := fun i => total s (fun j => v j i)

variable {K : β → Type}

theorem schur (s : List β) (m : (j : β) → Interior ι (K j))
    (B : Op ι ι) (g y : V ι) :
    ax (B y) (-1) (plusFields s (fun j => (m j).D ((m j).W y))) =
      ax g (-1) (plusFields s (fun j => (m j).D (m j).z)) ↔
    ax (B y) 1 (plusFields s (fun j => (m j).D (recover (m j) y))) = g := by
  have blocks : plusFields s (fun j => (m j).D (recover (m j) y)) =
      ax (plusFields s (fun j => (m j).D (m j).z)) (-1)
        (plusFields s (fun j => (m j).D ((m j).W y))) := by
    funext i
    have h : ∀ j, (m j).D (recover (m j) y) =
        ax ((m j).D (m j).z) (-1) ((m j).D ((m j).W y)) := fun j => (m j).back _ _ _
    simp only [plusFields,h]
    exact total_ax s (fun j => (m j).D (m j).z i)
      (fun j => (m j).D ((m j).W y) i) (-1)
  rw [blocks]
  constructor <;> intro h <;> funext i <;> have v := congrFun h i <;> unfold ax at * <;> grind

-- A composable elimination certificate. At a Schur level the relation
-- uses local_balance/local_unique for each child and schur at its parent.
structure Reduction (X Y : Type) (p : X → Prop) (q : Y → Prop) where
  lift : Y → X
  project : X → Y
  sound : ∀ y, q y → p (lift y)
  complete : ∀ x, p x → q (project x) ∧ lift (project x) = x

variable {X Y Z : Type} {p : X → Prop} {q : Y → Prop} {r : Z → Prop}

def nest (a : Reduction X Y p q) (b : Reduction Y Z q r) : Reduction X Z p r where
  lift z := a.lift (b.lift z)
  project x := b.project (a.project x)
  sound z h := a.sound _ (b.sound z h)
  complete x h := by
    obtain ⟨hp,eq⟩ := a.complete x h
    obtain ⟨hq,e⟩ := b.complete _ hp
    exact ⟨hq,by rw [e,eq]⟩

theorem nested_recovery (a : Reduction X Y p q) (b : Reduction Y Z q r)
    (x : X) (h : p x) : a.lift (b.lift (b.project (a.project x))) = x :=
  ((nest a b).complete x h).2

def full (s : List β) (m : (j : β) → Interior ι (K j)) (B : Op ι ι) (g : V ι)
    (x : V ι × ((j : β) → V (K j))) :=
  (∀ j, ax ((m j).A (x.2 j)) 1 ((m j).C x.1) = (m j).f) ∧
  ax (B x.1) 1 (plusFields s (fun j => (m j).D (x.2 j))) = g

def reduced (s : List β) (m : (j : β) → Interior ι (K j)) (B : Op ι ι) (g y : V ι) :=
  ax (B y) (-1) (plusFields s (fun j => (m j).D ((m j).W y))) =
      ax g (-1) (plusFields s (fun j => (m j).D (m j).z))

def condense (s : List β) (m : (j : β) → Interior ι (K j)) (B : Op ι ι) (g : V ι) :
    Reduction _ _ (full s m B g) (reduced s m B g) where
  lift y := (y,fun j => recover (m j) y)
  project x := x.1
  sound y h := ⟨fun j => local_balance (m j) y, (schur s m B g y).mp h⟩
  complete := by
    rintro ⟨y,x⟩ ⟨inside,outside⟩
    have eq : x = fun j => recover (m j) y := by
      funext j
      exact local_unique (m j) y (x j) (inside j)
    subst x
    exact ⟨(schur s m B g y).mpr outside,rfl⟩

end Structures
