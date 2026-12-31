# Preservation of the application

[Stage G](../README.md) · [Mathematics](mathematics.md) · [Measurement](measurement.md)

This rule applies to **every G1–G6 project**. A project qualifies by
performing the original job with a different representation or schedule.
Freeze the logical input, available information, physical or statistical
model, event stream, resolution, precision contract, stopping conditions,
ordered observations and permitted failures before selecting the representation.
An advantage applies only to the cases where those commitments hold.

## What is fixed

| Project | Both calculations must preserve | What may change | Required challenge |
| --- | --- | --- | --- |
| G1 Volume | Same field at the original coordinates, boundaries, operators and observations | Storage and intermediate evaluation | A field outside the admitted separation and a full output request |
| G2 Acoustics | Equations, material, domain, grid, time step, initial and boundary conditions, forcing, propagation and requested traces and fields | Spatial state and update representation | A nonrepeating excitation, an asymmetric boundary and a seam crossing |
| G3 Inference | Joint distribution, evidence, normalization, impossible evidence behavior and requested probabilities | Factorization, elimination order and local state tables | Dependencies or evidence that destroy reuse |
| G4 Structures | Geometry, material laws, discretization, constraints, loads, solution criterion and recovered responses | Organization of assembly, solve and recovery | A change outside the reusable correction space |
| G5 GPT | The same learned function on the declared input domain, tokenizer, context, logits, cache semantics and decoding behavior | Exact parameter representation and execution | A weight update or checkpoint outside the representable family and a near-tied decision |
| G6 Analytics | Original records including duplicates and nulls, updates, query semantics, types, overflow and required ordering | Grouping, maintenance and shared evaluation | An update splitting a group and a query that distinguishes its members |

For G5 derive both evaluations from one checkpoint. A structured model
may supply the checkpoint if the conventional model expands exactly those
weights. State the representable family and the cost of obtaining it.
G5 includes training. Preserve the objective, data order, random
stream, optimizer state and update semantics in the declared coordinates.
Show correspondence through updates and resume. Dense unconstrained
training can leave a structured family. A different training problem,
similar perplexity, pruning, lowered precision or a fitted replacement
cannot discharge this obligation.

## Formal rule

Let $X,R$ be conventional and stored state, $A$ the common actions,
$O$ the required observations and $J(x,r)$ a relation including validity.
Give a construction for **each** admitted input and prove entry into $J$.
Require $J(x,r)$ to imply $M(x)=D(r)$ for the **entire** fixed semantic
object in the table, even when outputs only expose part of it. Agreement
on selected marginals, for example, cannot establish the same joint law.
For every related pair and allowed action prove

$$
J(x,r) \Longrightarrow J(F(x,a),G(r,a)) \quad\text{and}\quad
J(x,r) \Longrightarrow O_X(x)=O_R(r).
$$

Include any data affecting later observations, such as history, time,
random state, caches, edits and stopping decisions. Model legal sequences
with state and explicit invalid-action results, or prove the restricted
induction separately. Supply a nontrivial witness. A device limit can
cause a reported refusal. It cannot turn an unperformed calculation into
a successful observation. When structure is absent, prove a correct
alternative with its actual cost or refuse that representation explicitly.
Never modify the task to admit it.

[Preservation.lean](formal/Preservation.lean) proves the following in
namespace `Preservation` for deterministic total transitions.

| Declaration | Meaning |
| --- | --- |
| `Contract`, `pipeline` | The two obligations preserve the relation through any finite action list. |
| `identical` | The entire trace agrees, including initial and final observations. |
| `semantics` | With the project invariant, the decoded model agrees after every finite prefix as well. |
| `distinguishable` | One different trace from related inputs refutes the proposed contract. |
| `preserved_savings` | Given separately supplied cost bounds and a met latency limit, equality and strict savings both follow. |
| `example_contract`, `example_entry` | A concrete accumulator with split state instantiates the premises. |

Run `lake build` and `lake env lean Audit.lean` in `framework/formal/`
with the pinned Lean 4.36.0 toolchain (bundled Std, Apache-2.0, no third-party
packages). Compare with [the trust report](formal/axioms.txt). Only
`propext`, `Quot.sound` and `Classical.choice` are allowed foundations.
The abstract theorem assumes the project's step and read laws. Each
standalone package must prove its own instance or an equivalent direct
theorem, without importing this directory. For probabilistic tasks use
the exact distribution as state or supply the same random tape. For
physical tasks specify which discrete model implements the equations.

A numerical contract may allow bounded roundoff or enclosures on **both**
paths for the same mathematical object. Prove the shared mathematical
semantics and separately bound numerical effects through the requested
horizon, including decisions near thresholds. Report inconclusive cases.
A changed model, coarser grid, discarded mode, approximate rank reduction,
smaller output or relaxed accuracy belongs to a different experiment.

## Evidence required before claiming an advantage

Apply the [operation requirements](operations.md) even to host work
and stages without a claimed gain. A correct observation requires both
transport of its inputs and a correct calculation of the observation.

1. Name the invariant, admissible domain, contrary input and actual
   comparator. Check the exact calculation, numerical execution and
   produced outputs independently. Preserve failures in the record.
2. Name the resource and boundary. For a strict reduction prove or
   establish $C_R \le U_R < L_X \le C_X$ in common units, or report
   measured paired ratios with predeclared uncertainty. Keep payload,
   application peak, throughput and capacity distinct.
3. Lock required workloads, comparators, protected performance measures
   and decision rules in the specification. For application acceptance
   require the upper bound on paired Mesh/conventional elapsed time to
   be at most one on each required paired workload against the practical
   [conventional baseline](measurement.md). For protected throughput require
   a lower bound of at least one. Include setup, steady state where required
   and required output. A reimplementation of the same reduction used for
   diagnostics carries no performance gate. A wide interval
   crossing one is inconclusive. A slower run fails that performance gate
   even when a storage theorem is correct. No inference about timing
   follows from the Lean cost assumptions.
4. Record separate verdicts for preservation, each advantage and each
   performance constraint. Missing, failed or inconclusive required
   checks block application acceptance even if a claim is withdrawn.
   The specification needs locked tests. Actual timings are due at
   application review. Scoped mathematical results stand separately. Proceed to
   full applications only after all six specification packages have
   completed review and the owner authorizes implementation.

For a capacity test beyond a conventional method's budget, report the
validated Mesh result alongside the measured refusal or justified
preflight estimate. Require the same semantic contract and independent
checks there. Timing ratios require two successful runs. Qualify
performance on the predeclared sizes that both methods can execute.
