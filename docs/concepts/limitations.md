# When a structured calculation stops helping

| Situation | What to check | Practical response |
| --- | --- | --- |
| Only dense data is available | Can the host produce the proposed factors accurately? | Include decomposition cost and independently bound approximation error. |
| The consumer needs all entries | How many bytes must leave the library? | Return an aggregate, region or sample only if it answers the same question. |
| Ranks, supports or elimination tables grow | Inspect the largest intermediate, including conversions. | Reorder a mathematically valid calculation or choose a different representation. |
| Exact arithmetic grows wide | Count bits as well as coefficients. | Keep a symbolic count or reconsider the required guarantee with the caller. |
| A problem is small or runs once | Compare setup cost to a direct loop. | Use the simpler method if planning costs dominate. |
| A route exists but fails | Check shape, domain, guards, search limits and policy. | Diagnose the refusal before increasing resources. |
| Repeated intervals widen | Check the final observation and whether it crosses zero. | Improve input bounds or compute exactly when supported. |

## Recognize a conservative refusal

A tridiagonal matrix with two rows, zero diagonal and ones off the diagonal
is invertible. The [banded solver](../specialists/S22.md) still encounters
a zero first pivot because it uses elimination without row exchanges.
Increasing the work budget cannot change that pivot. An interval pivot
that merely includes zero can sometimes be resolved by a tighter input
enclosure or an exact rational model.

Mesh searches a finite registry subject to limits. It makes no promise of a globally optimal execution plan. A refusal does not establish mathematical impossibility. A successful plan does not establish a speed advantage.

[Measure a workload](../performance/methodology.md) · [Troubleshoot](../troubleshooting.md)
