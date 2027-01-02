# Operation inventory and comparative costs

Each row has status **passed** for its named proof and C case. Production
delivery tests remain planned. Read across with the corresponding M rows
in [proofs](proofs.md), R rows in [specialists](specialists.md), and T
rows in [verification](verification.md). The [product](product.md) fixes
the observations. The two schedules are defined in [mathematics](mathematics.md),
[relations](relations.md) and [scenarios](scenarios.md). Prefix local
IDs with AN-. E1–E5 identify complete stdout captures in [record](record.md).

## Functional coverage

| O | F or expansion | M and execution | C observation and adverse case |
| --- | --- | --- | --- |
| 01 | F01,02 | M01,14–15 R0 E1 | `parse`, `format`, `activity`. Quoted negative money, missing fields, excessive precision and range. |
| 02 | F03,05,16,23 | M01–02,13 R0 E1 | `mutations` saves slots, reloads, checks every ID, refuses truncation and an illegal second delete. |
| 03 | F04–05,10,D | M02–03,10 R0 E1 | `intern`, `invariant`, `distinct_keys`, `mutations`. Compare directory counts, ID zero, one null key, both null placements, 512 unique payloads. |
| 04 | F06–07 | M03 R0 E1 | `main`, `selected`, `report`. Nine Boolean pairs, nullable price calculations, active window and signed products. |
| 05 | F08–09 | M03 R0,R1 E1 | `report` compares all three groups to raw matches. Known zero, all-null, empty, extrema and 4/7 average. |
| 06 | F10 | M03 R0 E1 | `report` counts three distinct known amounts. `distinct_keys` retains one NULL and two known keys before and after edits. |
| 07 | F11 | M03,09 R0 E2 | `semantics` compares every tuple frequency for inner 9, left 11, semi 4, anti 2 with unmatched nulls. |
| 08 | F08,11,13 | M03 R0,R1 E1 | `report` tests filter → join → weighted product → HAVING → ordered −12,10. `activity` checks each of seven totals. |
| 09 | F05,13,20 | M03,14 R0 E1 | `tied_limit`, `distinct_keys`, `report`. Tie −3,−3,3, empty and excess limits, ordered CSV and JSON bytes. |
| 10 | F04–05,22 | M04–05 R0 E5 | `build`, `scan` compare decoded rows, recover IDs, verify mass, physical sizes and all initial observations. |
| 11 | F06–09,14 | M06 R1,R2 E5 | `calculate` and `queries`. All moments, 128,000 net values, pinned comparison on final query. |
| 12 | F06–07,14,B | M06 R1 E1 | `taxes` rebuilds on three cutoffs and checks 17 rates each against raw input lines. Empty and missing amounts produce NULL, known zero gives zero. |
| 13 | F16–17,A | M07 R0,R1 E1,E5 | `edit`, `move`, `correct`. Split, merge, rebuild minimum, 5,000,000 bucket checks, final full membership and S21 rebuild. |
| 14 | F14,18,23 | M13 R0,R2 E1,E5 | `fetch` rejects stale basis 10, rebuilds −4 and reloads −18. A separate same-age restore invalidates 3 before returning 5. `cached_tax` tests NULL, counts 2 and 1 for known zero, then NULL on reload. Incompatible shape returns stale, new plan gives 42. |
| 15 | F14–15,B | M08 R1,R6,R7 E3,E5 | `pricing`, `scenarios`. Each of 1,000 values and slopes on both datasets with independent direct calculations. |
| 16 | F14–15,B | M08 R8 E3 | `grid` checks 768,−96,3936,768 in order, preserving a repeated price. |
| 17 | F07,15,E | M11 R0,R6,R7 E3,E5 | `pricing`, `decisions`, `scenarios`. Both derivative oracles, four unsupported sensitivity requests without output, target 264 → tick 5, nonintegral, flat and truncating policies refused. |
| 18 | F11,C | M09 R3 E2,E5 | `billion` compares every endpoint with a billion-pair nested loop. Retail `main` checks four joined sums. |
| 19 | F06,11,C | M09 R4,R5 E4 | `cohort` compares three public routes to all eight assignments, 75 then 45. |
| 20 | F08,14,D | M10 R0,R1 E5,E1 | `queries` checks every band tariff against all groups. `mutations` rejects using a group count for a single ID. |
| 21 | F12 | M12 R9,R1 E3 | `statistics` and `fractional`. Empty partition, merged mean and covariance, fractional off-diagonals. |
| 22 | F08,B | M08 R10 E3 | `rollups` checks all four subset totals against direct membership. |
| 23 | F19,21–23 | M15–16 R0–R10 E1–E5 | `plus` refuses both overflow directions. `limit` leaves the caller's value intact at a one-byte cap. Check route and usage captures. |
| 24 | F02,06,08–13,20,23 | M03,12,14–15 R1→R0 E1 | `fractions` feeds S21 group totals and host counts to `compare`. The eight AVG keys give six distinct values, five known, eight self-join pairs and both ordered tie cases. Reject invalid denominators and overflow on either product. |
| 25 | F08–09,14,22,B | M06 R1→R2→R0 E5 | `sparse_year` builds T8 at G=100. `queries`, `emit` and `check_rows` check all 500 bins and both output streams at each of 256 settings. Nine live zero intercepts stay visible. |

F19–24 also require engineering tests T6–T9. Terminal options, streaming
I/O, production snapshots, deployment, benchmark engines and embedding
are engineering work. They introduce no extra query operator.

## Schedule ledger

N,G are active occurrences and complete groups. Use P for the number
of retained partial keys, K for output bins, J for matched pairs, U
for unique projected values, S for settings, D for corrections and L
for emitted rows. Counts below concern a specified scalar or iteration,
excluding separate validation. Unit work uses bounded words. For
unbounded b-bit exact intermediates price an addition or comparison by
O(b), and a product by the implementation's multiplication cost, bounded
by O(b²) with schoolbook arithmetic. Exact division may also cost O(b²).
Budget actual limb counts. Predicates and hash probes are separate from
numeric products. The simple C fixture uses linear dictionary searches.
Expected constant-probe figures require an indexed application, collision
checks and bounded load. Report worst-case linear probes too.

| O | Conventional | Grouped or prepared | Extra storage, output and loss |
| --- | --- | --- | --- |
| 01–03 | Read every input byte, store N rows or stream a scan. Lookup one slot. | Same parsing plus up to NG equality tests in the reference, expected N indexed probes in the application. One reference and one count update per insertion. | G rows + G counts + one reference per slot unless generated. Slot export and reload both visit every slot. A staged restore overlaps the old store. |
| 04–06 | N predicate and expression visits and up to N aggregate updates per measure. | G predicate visits plus one weight product and addition per qualifying run per additive measure. Extrema inspect positive support. DISTINCT inserts into a U-key set. | K summaries, U distinct values, presence bits. Small insertion sort or linear search costs up to G·U. A full selection can still emit N rows. |
| 07–08 | Indexed join visits both inputs and J matches. Direct tiny oracle tests every left/right pair. | At most G₁G₂ run pairs before indexing, one count product per matched pair and one unmatched extension per left run for LEFT. Existence can stop early. | Store right index and any live join runs or aggregate on the fly. Each requested tuple costs at least one write. No general reduction at full fanout. |
| 09 | Compare-sort N values, take L. | Compare-sort G runs, consume through cutoff, emit L. For post-aggregation both sort K. | Merge sort O(n log n) comparisons with O(n) scratch for n sorted items. Tiny C compares two totals. Same serialized output cost in both. |
| 10 | N row visits, 64N bytes if materialized. | Supplied generator builds G entries, 64G bytes counted. File discovery costs O01–03. | C01 covers precisely these payloads. Both temporary plain and counted arrays coexist in the builder. |
| 11–12 | Direct sweep visits NS rows. A conventional compiled response can also use two coefficients per bin. | Build CSR by two passes per map plus offsets. Year uses 4 × 91,250 stored products and band uses 100,000. On Retail320 construct 500 intercepts then 1,000 products per discount. See O25 for the sparse case. Tax computes a present count and one weighted basis per nonempty cutoff plus one multiplication per rate. Empty cohorts bypass the call. | K=500. Emit 128,000 net values or stream them in order. Include parameter formation, all binds and rebuilds. The grouped cross-check visits GS payloads. |
| 13 | D full rescans cost DN visits. An indexed materialized view can use the same delta. | D lookups plus 2D signed contributions to each affected summary, at most five components per side. Binary override lookup O(log D), append in this trace. Rebuild invalidated extrema in O(G). | 8D bytes for ordered overrides. General replacement may require shifting D entries. Requesting all K totals per edit forces DK observations. |
| 14 | Fresh evaluation on every change or equivalent validated cache. | Compare snapshot and query tokens, validate bindings. Expired entries require the complete affected setup and execution. | Cache one sum and one non-null count together. Retain signatures, handle storage and graph until release. A failed bind adds work. |
| 15–17,21–22 | SC1–6 in the [scenario ledger](scenarios.md). Retail price direct schedule NS. | Same ledger. Retail adds G visits to obtain quantity and shares M06 gross. Three stored products per price plus point construction. | Emit 2S retail scalars. An ordinary program can evaluate a compiled polynomial too. |
| 18 | Read 2,000,000 inputs and visit J=1,000,000,000 pairs for the indexed enumeration. | Read both inputs, accumulate count and sum each, then four scalar products per key, 4,000 in the endpoint formula. | 4,000 summary entries plus four outputs. S14 implementation charges separately. A literal pair request still costs J writes. |
| 19 | Eight matched products and accumulations before filtering. | CP sums three pairs then two products. End elimination uses four pair sums, two products and one sum. Decision diagrams can reach all eight leaves. | Six CP values, eight factor cells, or six leaves and four internal input nodes. No general gain for a tiny diagram. |
| 20 | 81,920,000,000 logical predicate-free tariff evaluations for 256 row scans. | Grouped schedule 25,600,000. After the band map, 40,960 class evaluations. | 160 counts plus one scalar output per setting. Invalid on a distinguishing key. |
| 23 | Validate sizes and ranges before either execution. | Also validate representation, integer domains, intermediate charges, readout and version. | No credit for a failure or an absent output. Count process, host and library charges separately. |
| 24 | Sum and count N rows. The oracle uses raw twelfths only on the small fixture. | Aggregate G runs by O05. After aggregation both paths compare K keys with two range tests and two products per present pair, one tag test per operand, no products for NULLs. | One signed numerator, positive denominator and tag per key. Keep both product temporaries. Sort by O09 and check neighboring keys for DISTINCT. The tiny insertion sort costs at most 28 comparisons, then seven adjacent comparisons and 64 join tests per placement. No post-aggregate reduction. |
| 25 | The direct T8 occurrence stream visits 3,200,000 rows, then checks each setting with its own gross and net totals. A fresh scan per setting would visit 819,200,000 rows. | Inspect 100 groups twice per incidence map. Four annual projections use 80 entries each, the band diagnostic 100. Test both response coefficients per bin. Reuse 151 nonzeros for 256 settings, 38,656 stored products plus one final 151-product pin. | 12,800,000 bytes of ID references. Response scratch reserves 1,000 values and indices plus 501 offsets. Import 151 entries. Both paths inspect 128,000 bins and return 20,480 SQL rows or 128,000 dense rows. E5 tests both with one 500-row scratch buffer at a time. |

## Comparative claims and simultaneous storage

**C01** is mandatory and derived exactly in M05. **C02** compares
visits at O20 after preparation, with N/160 = 2,000,000 and G/160 = 625.
**C03** contrasts indexed pair enumeration with an aggregate contraction
at O18. **C04** contrasts 3,200,000,000,000 full recheck visits with
20,000 old/new contributions at O13, before lookup and output. **C05**
compares 320,000,000,000 raw price visits with one coefficient setup and
3,000 stored products for the two outputs. These last three are separate
work counts with unlike tasks per iteration. They imply no time ratios.
Retail320 requires one full initial scan and one final membership scan. Its diagnostic recounts include one billion
group visits across the edits and 100 million across the price checks.

For Retail320 retain the counted 6.4 MB store until teardown. The C
oracle streams from counters and keeps a separate answer. Each answer
contains 2,160 eight-byte integers. The initial plain dictionary dies
before incidence construction. A matrix with Z stored entries has
$K+1$ offsets, Z column indices and Z numbers. The builder reserves
G columns and G values, plus 501 offsets and 500 cursors, and imports
through Z numeric descriptors with two 32-bit limbs per value. Column
and data scratch die after import. Both maps can coexist with one
8G-byte host vector, a transient input descriptor array, imported
vector, result and one scalar readout. No 500 × G dense matrix is
needed. Release both maps before tariff composition. Release the tariff
before the 500 × 2 response and its plan, then release the plan before
the 2 × 3 price response. At recovery, the edit log, G charges, G
32-bit bin labels, G final counts and a new answer overlap the rebuilt
maps. For `joins` the two arrays of one million pairs of ints stay live
through the four-output check. The small stores reserve CAP=512 slots
even for eight inputs. Peak is the maximum sum of distinct live allocations
at each point including imports, copies, internal temporaries, stack and
results. Aliases count once. [Process RSS](evidence/process.txt) and
charged context peaks measure different scopes. Never add separate
high-water marks or multiply independent ratios.
