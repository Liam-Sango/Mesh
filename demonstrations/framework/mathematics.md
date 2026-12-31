# Mathematics and Lean proofs

[Stage G](../README.md) · [Application contract](application.md) · [Project record](record.md)

Write the mathematical specification so a second engineer could derive
the reference without reading the Mesh backend. Start with the user's
question. A compact input only matters if it survives the work needed to
answer that question.

## Contents of `specification/mathematics.md`

| Section | Required decisions |
| --- | --- |
| Problem | Define inputs, units, dimensions, index origins, ordering, admissibility, parameters, outputs and the meaning of success or refusal. Separate physical assumptions from discretization. |
| Conventional calculation | Define the mathematical object and direct algorithm independently. Include initial and boundary conditions, updates, stopping rule and observable results. Give a small worked case with expected values. |
| Representation | Define storage, interpretation, validity and construction. State whether structure is supplied, discovered, learned or approximated. Give a witness of a nontrivial valid instance. |
| Operators | Specify each transition, intermediate shape, precondition, preservation rule and materialization point. Cover host code, conversions and reconstruction as well as specialist calls. |
| Composition | State which pipelines and iteration counts the proof covers. Include plan reuse assumptions, changes in inputs and the rule for recomputing invalid state. |
| Accuracy | Identify exact identities, approximation error, numerical error and application quality separately. Give the comparison rule before measurements. |
| Costs | Derive storage, work, output and peak intermediate bounds for both approaches. Identify structural parameters that determine whether the advantage persists. |
| Limits | Give a concrete example outside the assumptions, the observable behavior there and a case where a conventional approach may win. State what would refute the proposed advantage. |

Maintain [the complete operation inventory](operations.md) alongside
this document. Every mathematical stage requires machine-checked
coverage, including any parameter construction or analysis that affects
a requested result. Link general proofs to the concrete operations
they discharge and demonstrate the actual compositions in C.

Use stable equation and obligation IDs from the [record](record.md).
List each symbol once with its domain, unit, dependence on problem size
and any finite machine range required by the implementation.

## A common correctness statement

Use these roles or give a translation to the notation of the field.

- $x$ is a logical input in the declared domain. $r$ is stored state.
  $V(r)$ records validity and $D(r)$ gives its mathematical meaning.
  An implementation need never allocate $D(r)$.
- $F$ is a conventional mathematical step and $\widehat F$ operates
  on stored state. $O$ selects the requested observation. $\widehat O$
  reads it directly from the representation.
- $p$ denotes all parameters that affect the step, including boundary
  data. Record how these are represented on each side.

For an exact construction, prove the following as applicable to the
specified domain. Give distinct types and validity predicates at a
change of representation.

1. **Entry.** Construction from admissible $x$ produces valid $r$
   with $D(r)=x$. When factors are the source, define $x=D(r)$
   and prove the supplied factors meet the input contract. Do not assume
   an arbitrary dense input has such a factorization.
2. **Step.** From validity and the stated conditions on $p$, establish
   $V'(\widehat F_p(r))$ and
   $D'(\widehat F_p(r))=F_p(D(r))$.
3. **Pipeline.** Show that the next operation's premises follow. Prove
   the invariant through the declared sequence or by induction over the
   supported horizon, including updates and conversions. For cached
   results, state when reuse equals recomputation.
4. **Observation.** Prove $\widehat O(r)=O(D(r))$ on reachable states.
   Private representation details may differ. The relation must preserve
   the complete semantic object and every subsequent step. A narrower
   observation theorem supports only a supplementary check.

Specify partial operations explicitly. A successful representation theorem
does not imply that a plan will be admitted on a particular machine.
Describe the consequence of a failed assumption, such as rebuilding,
changing representation with an explicit cost, or returning a refusal.

## Approximation, uncertainty and learned models

Preserve the same mathematical model under the [common rule](preservation.md).
For numerical execution specify an error relation in a named norm,
metric or enclosure. Prove the applicable bound from stated premises.
For example, if a transition amplifies prior error by at most $L_k$
and introduces at most $\delta_k$, justify each term and propagate

$$
e_{k+1} \le L_k e_k + \delta_k.
$$

Include construction and observation errors and state the horizon over
which the bound is useful. Distinguish a proof over real numbers from
a guarantee about floating-point execution. Document rounding, overflow,
conditioning, precision changes and stopping decisions wherever relevant.
An empirical tolerance belongs to the [comparison protocol](measurement.md).

For random algorithms define whether the contract concerns a fixed stream,
a distribution or a statistic. Specify the source of randomness. For a
learned operator, distinguish evaluation at fixed parameters from the
quality of training a different parameterization. A theorem about the former
cannot establish the latter. Cover the required derivatives or update rules
when training is part of the task.

## Cost obligations

Choose explicit units and state what one operation costs. Count word or
bit complexity when widths grow. Distinguish independent parameters,
stored coefficients and logical entries. Account for indices, headers,
padding, factor construction, conversion buffers, outputs and simultaneous
live copies. Derive bounds in terms of structural parameters as well as
logical dimensions.

For a schedule with uniquely counted live allocations $A(t)$, modeled
peak bytes are $\max_t \sum_{a \in A(t)} \mathrm{bytes}(a)$.
Specify the schedule, aliasing and lifetimes. Two handles to the same
allocation do not duplicate its payload. Overlapping input and replacement
allocations both count. Include temporary storage inside a step. State
which conclusions depend on an assumed implementation cost.

Prove the symbolic counts or bounds supporting each proposed mathematical
claim. Derive any numerical specialization from the same assumptions.
A ratio of two upper bounds alone proves no savings factor. For a lower
bound on savings, justify a numerator lower bound and a positive denominator
with a valid upper bound. Measured performance requires separate evidence.

## Lean deliverable

Each project owns a Lean 4 package under `formal/`. Pin the toolchain in
`lean-toolchain`, use a Lake configuration, commit the dependency lock
file and identify the revisions and licenses of dependencies. Keep the
proof build independent of the application build.

- Separate definitions, representation, operators, composition and costs
  into named declarations in the project's namespace. Provide one package
  entry module importing every obligation and include it in the default
  build. Include a worked instance that discharges the premises.
- Map each mathematical claim to its exact fully qualified declaration,
  assumptions, source file and dependency chain. State what remains trusted
  or empirical, including the relation of C data to the Lean definitions.
- Check a clean `lake build` from `formal/` with the pinned environment.
  Record the command, versions, revision and outcome. Include reproducible
  `#print axioms` checks for all acceptance theorems and retain their results.
  The reviewer must inspect the imported statements and trust assumptions.
- Reject incomplete proofs, `sorry`, `admit`, `sorryAx`, unreviewed axioms
  and circular assumptions. Record the permitted foundational axioms and
  justify any additional trust, including evaluation shortcuts. Do not
  assume the result under another name or make its premises impossible.
- Check the correspondence from each definition to the reference operation,
  including dimensions, ordering, scaling and rounding. Keep that evidence
  distinct from a machine-checked proof of the C program.

If an obligation cannot be established, record the gap and return the claim
for revision. A passing example cannot replace the missing theorem.
