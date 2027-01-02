import Acoustics.Physical

namespace Acoustics

-- Subtract successive pressure balances, with the change in net outward
-- flux fixed by the intervening face impulses. Fluxes include dt/h.
theorem eliminate (m g y u v outgoing old change s last : Rat)
    (cur : m*(y-u) = -outgoing - g*(y+u) + s)
    (prev : m*(u-v) = -old - g*(u+v) + last)
    (impulse : outgoing - old = -change) :
    (m+g)*y = 2*m*u + (g-m)*v + change + (s-last) := by grind

variable {d : Nat} {n p : Point d}

def tapWeight : Taps d → Rat
  | [] => 0
  | (_,b)::l => b + tapWeight l

-- Each pair contributes one column. Even equal addresses are separate lanes.
def lanes (n i : Point d) (u : Point d → Rat) (a k : Rat) : Taps d → Rat
  | [] => 0
  | (δ,b)::l => (a*b)*(k*u (shift n i δ)) + lanes n i u a k l

theorem gather_links (i : Point d) (u : Point d → Rat) (a k : Rat) (l : Taps d) :
    lanes n i u a k l = a*k*(links n i u l + tapWeight l * u i) := by
  induction l with
  | nil => simp only [lanes, tapWeight, links]; grind
  | cons tap l ih =>
    cases tap
    simp only [lanes, links, tapWeight]
    rw [ih]
    grind

-- a = D/(m+g). The last lane is the already normalized source
-- increment z = (s_t - s_{t-1})/(m+g).
theorem strip_row (i : Point d) (u : Point d → Rat) (l : Taps d)
    (m g r v z y a k D : Rat)
    (coeff : a*(m+g) = D)
    (solve : (m+g)*y = (2*m-r)*u i + (g-m)*v + links n i u l + (m+g)*z) :
    (a*(2*m-r-tapWeight l))*(k*u i) + (a*(g-m))*(k*v) +
      lanes n i u a k l + D*(k*z) = D*k*y := by
  rw [gather_links, ← coeff]
  grind

theorem pressure_balance (n : Point d) (c : Point d → Material d) (x : Signal d)
    (i : Point d) (h : (c i).mass + (c i).loss ≠ 0) :
    ((c i).mass + (c i).loss) * (physicalStep n c x).now i =
    (2*(c i).mass - (c i).wall)*x.now i + ((c i).loss - (c i).mass)*x.past i +
      links n i x.now (c i).taps + increment (c i).injection x.time := by
  simp only [physicalStep]
  rw [Rat.mul_comm, Rat.div_mul_cancel h]

-- Twice the change in stored energy per unit cell volume. Summing the
-- site and face terms cancels each internal power contribution.
theorem site_energy (m g y u outgoing s : Rat)
    (h : m*(y-u) = -outgoing - g*(y+u) + s) :
    m*(y^2-u^2) = (y+u)*(s-g*(y+u)) - (y+u)*outgoing := by grind

theorem edge_energy (ρ q v w z u a y b : Rat)
    (first : ρ*(w-v) = q*(u-a)) (second : ρ*(z-w) = q*(y-b)) :
    ρ*(w*z-v*w) = (y+u)*(q*w) + (b+a)*(-q*w) := by grind

theorem edge_storage (ρ v w : Rat) :
    4*ρ*v*w = ρ*(v+w)^2 - ρ*(w-v)^2 := by grind

-- Equivalence of any deterministic analyzer on the ordered pressures,
-- including both quadratures and the undefined-denominator branch.
theorem analysis_equal {α : Type} (h : Grid n p) (c : Point d → Material d)
    (x : Signal d) (qs : List (Nat × Point d)) (read : List Rat → α) :
    read (traceAt n (c ∘ project p) (extend p x) qs) =
    read (traceAt p c x (qs.map fun q => (q.1, project p q.2))) :=
  congrArg read (physical_observe h c x qs)

theorem repeat_sum (l : List Rat) (copies : Nat) :
    ((List.replicate copies l).flatten).sum = (copies : Rat) * l.sum := by
  induction copies with
  | zero => simp
  | succ k ih =>
    rw [List.replicate_succ, List.flatten_cons, List.sum_append, ih]
    have cast : ((k+1 : Nat) : Rat) = (k : Rat) + 1 := by grind
    rw [cast]
    grind

-- Physical 3D pulse at an x-seam with nonzero z coupling. At the first
-- two instants no face velocity is needed in the pressure recurrence.
def axis (a : Fin 3) (s : Int) : Point 3 := fun b => if a = b then s else 0

def demoCell (i : Point 3) : Material 3 :=
  ⟨1, 0, 0, [(axis 0 1,1/4), (axis 0 (-1),1/4), (axis 1 1,1/4),
    (axis 1 (-1),1/4), (axis 2 1,1/4), (axis 2 (-1),1/4)],
    fun t => if i 0 = 0 ∧ i 1 = 0 ∧ i 2 = 0 ∧ t % 4 = 0 then 1 else 0,
    fun _ => (1/2,-1/2)⟩

def quiet : Signal 3 := ⟨fun _ => 0, fun _ => 0, fun _ _ => 0, 0⟩

theorem room_seam :
    (propagate (fun a => roomPeriod a * (if a = 2 then 1 else 2))
        (demoCell ∘ project roomPeriod) (extend roomPeriod quiet) 2).now (axis 0 15) = 1/4 := by
  rw [physical_run room_grid]
  decide +kernel

end Acoustics
