import Volume.Thermal

/-! Physical observations after any ordered filter prefix. All coordinates
    and scalings are exact here. The numerical layer has its own contract. -/
namespace Volume

variable {a b c n : Nat}

def pointRead {X Y Z : Type} (r : CP X Y Z) : Field X Y Z :=
  fun i j k => compact (pick i) (pick j) (pick k) r

theorem point_value {X Y Z : Type} (r : CP X Y Z) : pointRead r = decode r := by
  funext i j k
  simp only [pointRead, observation, dense, dot_pick]

/-- S48 takes offsets at j-s. Scaling after extraction permits arbitrary
    positive spacings, including non-dyadic reciprocals. -/
def difference (second : Bool) : Taps :=
  if second then [(-1, 1), (0, -2), (1, 1)] else [(-1, 1/2), (0, 0), (1, -1/2)]

def neighbor (mode : Boundary) (v : Fin n → Rat) (j : Fin n) (s : Int) : Rat :=
  ((locate mode j s).map v).getD 0

def derivative (mode : Boundary) (second : Bool) (h : Rat)
    (v : Fin n → Rat) (j : Fin n) :=
  let plus := neighbor mode v j (-1)
  let minus := neighbor mode v j 1
  if second then (plus - 2 * v j + minus) / (h*h) else (plus - minus) / (2*h)

def scaleDiff (second : Bool) (h x : Rat) := x / (if second then h*h else h)

theorem physical_row (mode : Boundary) (second : Bool) (h : Rat)
    (v : Fin n → Rat) (j : Fin n) :
    scaleDiff second h (dot v (stencil mode (difference second) j)) =
      derivative mode second h v j := by
  have center : locate mode j 0 = some j := by
    cases mode <;> simp [locate, Int.emod_eq_of_lt (show (0 : Int) ≤ j.val by omega)
      (show (j.val : Int) < n by omega), j.isLt]
  rw [stencil_value]
  cases second <;> simp [scaleDiff, difference, derivative, neighbor, center, Rat.add_zero]
  all_goals grind

def components (mode : Boundary) (second : Bool) (hx hy hz : Rat)
    (r : Grid a b c) (i : Fin a) (j : Fin b) (k : Fin c) :=
  let part (s : Pass a b c) h := scaleDiff second h (pointRead (applyCP s r) i j k)
  (part ⟨stencil mode (difference second), pick, pick⟩ hx,
   part ⟨pick, stencil mode (difference second), pick⟩ hy,
   part ⟨pick, pick, stencil mode (difference second)⟩ hz)

theorem gradient_second (ss : List (Pass a b c)) (r : Grid a b c) (mode : Boundary)
    (second : Bool) (hx hy hz : Rat) (i : Fin a) (j : Fin b) (k : Fin c) :
    let f := conventional ss (decode r)
    components mode second hx hy hz (evolve ss r) i j k =
      (derivative mode second hx (fun l => f l j k) i,
       derivative mode second hy (fun l => f i l k) j,
       derivative mode second hz (f i j) k) := by
  simp only [components, point_value, step_correct, pipeline, applyDense, dense, dot_pick, physical_row]

theorem laplacian (ss : List (Pass a b c)) (r : Grid a b c) (mode : Boundary)
    (hx hy hz : Rat) (i : Fin a) (j : Fin b) (k : Fin c) :
    let f := conventional ss (decode r)
    let d := components mode true hx hy hz (evolve ss r) i j k
    d.1 + d.2.1 + d.2.2 =
      derivative mode true hx (fun l => f l j k) i +
      derivative mode true hy (fun l => f i l k) j +
      derivative mode true hz (f i j) k := by
  simp only [gradient_second]

def indexAt (origin h p : Rat) := (p - origin) / h
def fraction (x : Rat) := x - (x.floor : Rat)

theorem fractional_range (x : Rat) : 0 ≤ fraction x ∧ fraction x < 1 := by
  have lo := Rat.floor_le x
  have hi := Rat.lt_floor_add_one x
  rw [Rat.intCast_add, Rat.intCast_one] at hi
  unfold fraction
  grind

theorem physical_inverse (origin h : Rat) (hh : 0 < h) (x : Rat) :
    indexAt origin h (origin + x*h) = x := by
  rw [indexAt, show origin + x*h - origin = x*h by grind, Rat.mul_div_cancel (Rat.ne_of_gt hh)]

/-- Offset from index zero permits negative and far exterior sample points. -/
def linearRow (n : Nat) (mode : Boundary) (x : Rat) : Row (Fin (n+1)) :=
  stencil mode [(-x.floor, 1 - fraction x), (-(x.floor+1), fraction x)] 0

def blend (mode : Boundary) (x : Rat) (v : Fin (n+1) → Rat) :=
  let atIndex (l : Int) := neighbor mode v 0 (-l)
  (1 - fraction x) * atIndex x.floor + fraction x * atIndex (x.floor+1)

theorem blend_row (mode : Boundary) (x : Rat) (v : Fin (n+1) → Rat) :
    blend mode x v = dot v (linearRow n mode x) := by
  rw [linearRow, stencil_value]
  simp [blend, neighbor, Rat.add_zero]

theorem aligned (mode : Boundary) (origin h : Rat) (hh : 0 < h)
    (i : Fin (n+1)) (v : Fin (n+1) → Rat) :
    blend mode (indexAt origin h (origin + (i.val : Rat)*h)) v = v i := by
  have hit : locate mode (0 : Fin (n+1)) (-(i.val : Int)) = some i := by
    have hi : (i.val : Int) < n + 1 := by omega
    cases mode <;> simp [locate, hi, Int.emod_eq_of_lt (by omega) hi]
  rw [physical_inverse _ _ hh, ← Rat.intCast_natCast]
  simp [blend, fraction, Rat.floor_intCast, neighbor, hit] <;> grind

def interpolate (mode : Boundary) (x y z : Rat)
    (f : Field (Fin (a+1)) (Fin (b+1)) (Fin (c+1))) :=
  blend mode x fun i => blend mode y fun j => blend mode z (f i j)

theorem trilinear (ss : List (Pass (a+1) (b+1) (c+1))) (r : Grid (a+1) (b+1) (c+1))
    (mode : Boundary) (x y z : Rat) :
    interpolate mode x y z (pointRead (evolve ss r)) =
      dense (linearRow a mode x) (linearRow b mode y) (linearRow c mode z)
        (conventional ss (decode r)) := by
  simp only [point_value, pipeline, interpolate, blend_row, dense]

/-- Each target axis has its own source and destination geometry. -/
structure Axis where
  origin : Rat
  spacing : Rat
  start : Rat
  stride : Rat

def sampleAt (d : Axis) (i : Nat) :=
  indexAt d.origin d.spacing (d.start + (i : Rat) * d.stride)

theorem resample (ss : List (Pass (a+1) (b+1) (c+1))) (r : Grid (a+1) (b+1) (c+1))
    (mode : Boundary) (x y z : Axis) (u v w : Nat) :
    let pts := coordinates u v w
    let values := pts.map fun p => interpolate mode (sampleAt x p.1.val)
      (sampleAt y p.2.1.val) (sampleAt z p.2.2.val) (pointRead (evolve ss r))
    values = pts.map (fun p => dense (linearRow a mode (sampleAt x p.1.val))
      (linearRow b mode (sampleAt y p.2.1.val)) (linearRow c mode (sampleAt z p.2.2.val))
      (conventional ss (decode r))) ∧ values.length = u*v*w := by
  exact ⟨by simp only [trilinear], by simp [coordinates, List.length_flatMap, repeat_sum, Nat.mul_assoc]⟩

theorem line_integral (ss : List (Pass a b c)) (r : Grid a b c) (i : Fin a) (j : Fin b)
    (ks : List (Fin c)) (hz : Rat) :
    hz * plane i j (project ks (evolve ss r)) =
      (ks.map fun k => hz * conventional ss (decode r) i j k).sum := by
  rw [project_correct, depth, ← dot_sum, ← dot_scale, dot_sum]

theorem box_integral (ss : List (Pass a b c)) (r : Grid a b c)
    (xs : List (Fin a)) (ys : List (Fin b)) (zs : List (Fin c)) (hx hy hz : Rat) :
    hx*hy*hz * compact (unitWeights xs) (unitWeights ys) (unitWeights zs) (evolve ss r) =
      (xs.map fun i => (ys.map fun j => (zs.map fun k =>
        hx*hy*hz * conventional ss (decode r) i j k).sum).sum).sum := by
  simpa only [energy, Rat.one_mul] using box_energy ss r xs ys zs 1 hx hy hz

def elapsed (steps : Nat) (h diffusivity : Rat) :=
  steps * h * h / (4 * diffusivity)

theorem clock_change (steps : Nat) (h diffusivity : Rat) (hd : 0 < diffusivity) :
    elapsed steps h (2*diffusivity) * 2 = elapsed steps h diffusivity := by
  have hn := Rat.ne_of_gt hd
  have nc : 4 * (2 * diffusivity) ≠ 0 := by simp [Rat.mul_eq_zero, hn]
  have nd : 4 * diffusivity ≠ 0 := by simp [Rat.mul_eq_zero, hn]
  have hc : elapsed steps h (2*diffusivity) * (4 * (2 * diffusivity)) = steps * h * h :=
    Rat.div_mul_cancel nc
  have hf : elapsed steps h diffusivity * (4 * diffusivity) = steps * h * h :=
    Rat.div_mul_cancel nd
  grind

end Volume
