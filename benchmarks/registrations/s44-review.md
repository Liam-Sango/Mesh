# S44 instance-bounds accounting review

This review covers `S44.affine3.instance_bounds.v1` on the five prepared
shapes below. The comparison uses the x86-64 static builds of master
`488065c` and the development library at `4a7a61b` with the same probe.
The registration ID includes a version suffix independent of the requested
work policy. The two v2 policies produced the same successful work counts.

| Source | Shape | Earlier work | Revised work | Incremental gate count |
| --- | --- | ---: | ---: | ---: |
| fields_test | `c71e5973e73cda56` | 16,574 | 5,855 | 144 → 176 |
| fields_test | `d3fb90dafc4ab80d` | 577,171 | 7,144 | 234 → 254 |
| spatial_grid | `a89eb4dc64797103` | 383,645 | 3,627 | 160 → 173 |
| spatial_grid | `9abef06c2eea02d6` | 913,493 | 6,001 | 192 → 219 |
| spatial_grid | `8154b3533cc77586` | 3,234,245 | 10,749 | 256 → 311 |

## Why these transitions are expected

The [instance implementation](../../src/specialists/fields/field_instances.c)
retains the aggregate merge ceiling in the probe. Under v1 the implementation
still charges the aggregate. Under v2 it charges visits to each reached group,
six endpoints per successful hull and the applicable comparisons. Exact scalar
operations meter their own work. Charging the complete merge ceiling again
would duplicate work and charge for unvisited groups. See the
[field tariff](../../docs/development/field-tariffs.md#s44-affine-geometry).

For every changed trial, the reduction in total work equals the reduction in
inner work. Guaranteed accounting releases the corresponding unused reserve.
Incremental accounting reserves less work as it proceeds. The small grid
case also reduces its largest phase from 380,032 to 118,784 units. More
individual gates are reached, so the five incremental capacity witnesses
change their gate counts. No other witness field changes. The debit stream
fingerprint changes with the charge sequence.

The fresh comparison matched input and output payloads, fixture identities
and reference descriptions. V1 had zero deterministic changes. Guaranteed
had 31 and incremental had 36, including the five witnesses. These include
several different budget trials of the same call. They are counts of
field transitions, not independent speedups. Changes in accounted units
do not establish elapsed-time improvements.

## Scope and reproduction

Run `benchmarks/run.py --registrations` with the exact implementation
selector on both build directories for v1 and each v2 work policy. Use
the same caps, sources, instrumentation and compiler settings. Compare
the validated fixture records, then enumerate `resource_changes` in
[compare_pins.py](compare_pins.py) and the field digests in
[decisions.py](decisions.py). The resulting 67 keys must match
[s44-reviews.json](s44-reviews.json) exactly to reproduce this review.

To use these decisions, supply `--reviews benchmarks/registrations/s44-reviews.json`
or the equivalent Make `REVIEWS` setting. The file is opt-in. A digest binds
one policy, pin, source, shape, field and pair of values. A future unmatched
transition still needs review. These entries cannot waive a payload mismatch,
missing measurement, control failure or timing regression.
