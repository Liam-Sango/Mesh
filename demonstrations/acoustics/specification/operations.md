# G2 operation register

[Product](product.md) · [Mathematics](mathematics.md) · [Proofs](proofs.md) · [Routes](specialists.md) · [Checks](verification.md) · [Record](record.md)

All IDs below carry the AC prefix. O01–16 are permanent mathematical
operation IDs. The first table records **passed specification checks**
with their scope. Use the same ID in the [proof index](proofs.md) for
the hypotheses, source and composition of the named declarations. Use
R01–14 for operand order, lifetime, metadata and refusal rules.
E14 is the [audit](evidence/axioms.txt), E15 the
[small captures](evidence/check.txt), E16 the
[large capture](evidence/flagship.txt). All arithmetic is exact on the
discrete input unless explicitly marked as a preview or diagnostic.

## Construction through observation

| ID and task | Conventional and compact construction | Lean result, executed reference and independent check |
| --- | --- | --- |
| AC-O01 · F01, F03 · M01–02 | Build AC2 signed gains, coefficients, inputs and drive. R01 compares the full model and both initial layers at each projected site. Only dividing periods with reciprocal faces are admissible. | `profile_bound`, `entry`, `defect`. T02–07 [dense.c](../reference/dense.c) generates the original model. [check.c](../reference/check.c) `admits` and `challenges` reject four mutations, an invalid divisor, a repeating nonreciprocal grid and a reciprocal grid with out-of-range weights, then accept the original and identity. |
| AC-O02 · F01–02 · M01–03 | R07 uses old neighbor differences and overwrites prior history. R02–04 build additive CSR rows including both layers and shifted tape. Import once, repeatedly call `S21.csr.apply.v1`. | `balance`, `coalesce`, `scaled_run`, `propagation`. T02–06 check.c `build`, `update` versus `advance_dense`. T03 includes self and parallel taps. T04 includes end walls. T05 checks all logical sites. |
| AC-O03 · F04, F12 · M04 | R05 `mesh.vector.entry.v1` extracts exact integers, R06 decodes by the common scale. Projection retains logical order including repeated sites, entire frames and seams. | `observations`, `recover`. T02–06 `verify` reads every component, then both levels at all logical coordinates in order. T02 reaches the seam at step two. T06 `wide` checks canonical export against $25·8^{25}$. O14 covers quantization. |
| AC-O04 · F05 · M03–04 | Resume at a completed step with both layers, time and remaining drive. Preserve the input job. A changed coefficient or schedule requires a new run. | `restart`, `finite_tape`. T02–06 `run` passes each completed state to the next call after comparing every tape register and pressure with an uninterrupted dense run. O10 separately exercises a copied physical checkpoint. |
| AC-O05 · F11 · M05 | Sum once per bond, wall as an extra bond to zero. Multiply the tile by its repeat count. Check work and unforced loss. This calibration functional has its own scaled units. | `calibration_work`, `calibration_stability`, `passive`. T02–06 `ledger` at steps 0–4 checks a full-site stiffness product against representative face differences and the work identity. |
| AC-O06 · F01, F03, F09 · M07–08 | Build a complete primitive scene. Intersect centered slit residues on the active axes. Specify both directed sides of cuts. R08 compares density, speed, damping, masks and boundary records before any propagation. | `grid_entry`, `slit_repeats`, `edit_conflict`. T27 [experiment.c](../reference/experiment.c) `scene`, `certify` accept repeated edits and disprove local changes, including an asymmetric impedance. T17, T18 check 3D and 2D geometry separately. |
| AC-O07 · F01–02, F11 · M07 | Form compressibility, open-face mean densities, ghost restoring weights, bulk and boundary losses. Require positive denominators and strict local stiffness test. R14 accelerates dynamic faces and solves the first-order pressure balance directly. R08 eliminates velocities for pressure. | `face_impulse`, `flux_change`, `staggered_run`, `law_projection`. T27 `derive` versus [first_order.c](../reference/first_order.c) `direct` using once-owned bonds at full extent. Reject unpaired links and excessive time step. |
| AC-O08 · F01–03, F09–10 · M07–09 | Evaluate pulse and repeat tables with absolute phase, apply all masks and combine. R14 uses the interval injection. R10 computes its first difference divided by mass plus loss after initial silence. | `silent_tail`, `phase_wrap`, `inject_step`, `difference`, `square_source`, `weighted_integer`, `drive_integer`. T27 `source` combines two channels with a phase shift. `square_drive` resets phase, builds both half cycles and selects $W/H$. `direct` uses the independently expanded interval values. T17 traverses a wrap and verifies cancellation planes. |
| AC-O09 · F02, F06 · M08–09 | R08 clears reduced denominators for coefficients and weighted tables independently. R09–12 import integer rows, gather nine lanes in signed axis order, apply S21, export, then rescale history and rotate only after a whole step. | `clears`, `integer_dot`, `strip_row`, `constructed_read`, `cleared_read`, `signed_reimport`. T27 `derive`, `solve_case` and [strip.c](../reference/strip.c) compare both layers against R14 including $D=360$ and $K=1,10,15$ across jobs. T28 [wide.c](../reference/wide.c) `decode`, `mul_add`, `gather` and `direct` test full wide histories and reimport. T17–19 [array.c](../reference/array.c) separately checks every next value by flux form. |
| AC-O10 · F04–05, F12 · M08–09 | R13 decodes absolute requests by projection. Retain clock, both scaled layers, scale, oriented velocities, running totals and any unfinished sample prefix across a split. | `physical_observe`, `physical_resume`, `bank_read`. T27 `solve_case` copies its checkpoint after step two, continues the window and compares all logical cells and velocities to uninterrupted R14. T17–19 use the specified logical microphones. T28 checks all five T20 probes through step 32. |
| AC-O11 · F11 · M10 | R13 advances outward velocity, reads a preview from the new pressure, sums once per physical face and rescales by copies and volume. Report stored energy, signed work, two losses and residual in J. | `incidence`, `global_work`, `pressure_stability`, `repeat_sum`. T27 `account` weights both orientations by half only on links. `direct` owns each link once. All twelve runs agree term by term. Lossless 1 J, silent 0 J, residual exactly zero. T17 also has a separate binary64 diagnostic. |
| AC-O12 · F09–10 · M11 | R13 gathers the selected pressure window and unweighted source with one-interval offset. Fold powers by sign into ascending rational coordinates for each requested Hz bin. | `root_power`, `collected`, `bin_correct`, `source_window`, `root_dft`, `cleared_window`. T27 [spectrum.c](../reference/spectrum.c) `term`, `spectrum`, `square_bin`, `weighted_bin` use the original `channel` samples saved with the waveform. Compare with `quadrature` at all four-sample bins. Two pulse-off amplitudes give $H=3i/2560$ against direct first-order quadratures. T18 separately checks both signed quadratures at 2,560 Hz. |
| AC-O13 · F09–10 · M11 | R13 checks every denominator before forming pressure/input or screen/open polynomial pairs. Conjugate by negating the second exponent for each squared magnitude product. Test phase availability separately. | `certified_inverse`, `certified_silence`, `certified_response`, `norm_correct`, `division_check`. T27 `inverse` builds each nonzero witness, `witness` checks the unreduced identity and rejects a corruption. `spectra` checks silent open, zero pressure and unexcited input separately. `divide` multiplies back, `norm` agrees with squared quadratures, $225/21481$ at 0.5 Hz. |
| AC-O14 · F04, F10, F12 · M04, M11 | R13 bounds the display using exact rational endpoints. Quantize pressure by clamped floor at fixed Pa per level. Only the latter loses resolution. | `grid_encloses`, `half_angle`, `horner_holds`, `preview_holds`, `unresolved_iff`, `clipped`. T27 [preview.c](../reference/preview.c) `attempt` and `preview` enclose recovered results and an eight-sample norm. Independent exact quadratures and square-root brackets validate the bounds. `preview_edges` checks unsafe and wide retries and exhaustion. `pixel` checks every decoded frame against threshold inequalities and both saturation extremes. |
| AC-O15 · F03, F05, F09 · M08 | Discard the old certificate on each edit. After invalidation refuse the fold or explicitly rebuild at full period. Never repeat an isolated change. | `edit_conflict`, `law_projection`, `constructed_read`. T27 regenerates open, slit and moved jobs, then recovers the three localized edits at full width. Every logical pressure and velocity must agree. |
| AC-O16 · F06, F08 · M06, M12 | Count accepted site updates, retained levels, temporary payloads and emitted values separately. R01–14 check exact range and actual context counters. | `growth`, `layout`, `saving`, `strip_peak`, `flagship_cost`, `flagship_width`, `wide_cost`. T05 executes both paths. T19 executes all compact rows and verifies every row against a separate flux formula. The full T19 count is derived. T27 checks row and drive bounds and the identity period. T28 measures cumulative canonical bytes and decimal digit passes. |

## Comparative cost by operation

Use one site update, scalar arithmetic term, coefficient, index or
numeric slot as explicitly named. Convert to bytes at actual widths.
In M06 and M12 $L=AB$ full sites have $B$ representatives. Let $T$
be steps, $H$ AC2 tape length, $S$ ACP source count, $H_s$ each table
length, $w$ strip width, $W$ spectral window, $n=W/2$, $Q$ requested
pressure samples and $C$ simultaneously cached strip matrices. Bit
costs and integer limits are those of M06, M12 and A05. A pair of
rational limbs here means numerator and denominator at their actual
widths. Include scratch and a copy while changing representation.

| IDs | Direct and compact schedules, simultaneous intermediates and result |
| --- | --- |
| O01, O06, O15 | A full input scans $L$ sites on both paths, including masks and face pairs. The compact path adds equality checks. A generated tile needs $B$ records before expansion. Derivation and setup arrays can then be $B$ versus $L$. Each accepted edit rebuilds. No saving in full input validation or full-period recovery. T27 compares 32 supplied records even for 16 representatives. |
| O02, O04 | $TL$ versus $TB$ new pressures. Native holds $2L$ values and tape. S21 holds at most $8B+H-1$ matrix coefficients plus indices, $2B+H+1$ offsets and two $2B+H$ vectors during replacement. Count one product per nonzero plus additions and copies, against four native differences and products plus local terms per site. Reference construction scans $(2B+H)^2$ scratch positions, one row live. T05 uses 451 nonzeros, 131 old and 131 new entries, hence 4,510 sparse products over ten steps. The 256× applies to site count and carried pressures only. |
| O03, O10, O14 | Both emit $Q$ logical values. Compact adds projection, extraction and ordered expansion. One frame row can stream. A checkpoint contains the same certified representatives on both paths with both levels, tape or clock, optional velocities, ledger and analysis prefix. No output or pixel-count gain. T05 validates 360,448 values across 11 boundaries, including repetitions. T27 checks 128 frame pixels per run plus explicit clipping probes. |
| O05, O11 | Each diagnostic scans sites and owned faces, plus fixed-length accumulators. For repeated scenes count $L$ versus $B$ sites and the same factor for dynamic faces. The compact path multiplies sums by $A$. T27 slit has 16 representative horizontal links, 10 vertical links and four ghosts versus 60 full bonds. Counting both directed open velocities makes 56 active representative lanes. Full oracle uses 112 active lanes including opposites. The T27 verifier allocates fixed 32-site capacity on both sides and copies state for checking. No physical allocation factor follows. |
| O07–09 | Form materials and up to six faces at each site. For each of $B\sum_s H_s$ entries, multiply mask and sample, divide by mass plus loss, reduce and fold the denominator by GCD and checked multiplication. Keep one running LCM and one temporary fraction. T27 slit checks 80 entries at period four and 48 at period two. A direct first-order method needs no LCM. Both store the original tables. Per-step mask work is at most $SL$ versus $SB$ terms with the compact increment requiring two time levels of source evaluation. The full recurrence can use two pressure banks. The compact schedule uses three, plus $9w$ gathered and $w$ result slots, one $w$-integer export, at most $C(19w+1)$ matrix number/index slots, descriptor scratch and Mesh temporaries. No CSR saving relative to an implicit stencil. T27 slit uses 16 calls at width four with $9w=36$ and 512 export bytes. The three identity jobs use width eight, 16 calls and 1,024 bytes each. |
| O08, O12 | Both paths fill $H$ square-drive samples per edit, reset phase, check divisibility and compute one fundamental per window. Each recorded channel uses $W$ pre-mask values alongside $W$ pressure values. Each channel and bin costs $W$ signed additions and $n$ coefficient slots. T27 adds two drive edits of periods 2 and 4. Both use a four-entry input window and a four-entry pressure window. |
| O13 | Both scan $n$ coefficients. For each nonzero operand the dyadic inverse costs two $n^2$ products at each halving, under $8n^2/3$ product terms plus one scalar reciprocal. The independent check adds $n^2$ products and a $2n$-slot buffer. With shrinking arrays, live widths across levels sum to less than $2n$ for each scratch vector. The fixture reserves four slots per polynomial at every level. The eight-sample test uses 40 inverse-construction terms and 16 verification terms per nonzero operand. Each paired squared magnitude adds two $n^2$ passes and two $n$-slot outputs. No spatial gain. |
| O14 | Identical previews. Per ratio and precision $r$ use at most $4r(\log_2 W-1)$ root bisections, $2n$ complex Horner products and additions, one conjugate product, two real interval squares and up to two interval divisions. Each scalar product or quotient tests four corners with two directed bounds. Use constant live interval scratch beside both arrays, including root, two accumulators, conjugate product, squared modulus and output. Charge $r$ quotient bits per division and all widened operands. T27 at $W=8$ uses eight Horner products per pass, retries at 32 after 16 bits and separately checks 16-bit refusal. No speed or width gain from spatial folding. |
| O16 | T19 uses $A=256$, $B=1,048,576$, $T=8$, $C=4$, $w=1024$. The exact 8,388,608 compact pressures replace 2,147,483,648 full pressures. At eight bytes each, retained layers use 16 MiB versus 4 GiB. Three banks use 24 MiB versus 6 GiB, or 24 MiB versus 4 GiB if native reuses history. Count the 8,192 calls, 64 MiB cumulative exports and measured context peak separately. T27 reduces 128 to 64 updates in nine runs. Three identity runs stay at 128. |

The same propagation is charged once across O07–11. Add all setup,
entry, output, observation and analysis work for a complete job.
Never multiply these factors. At $T=0$ report zero updates and omit
that ratio. No process-peak, time, throughput or capacity inference is
made from these counts.

### T28 · O07–10, O16, exact wide conversion

The following counts apply to each T20 pressure run over 32 steps.
Open and screened figures are given in that order. The full first-order
oracle and S21 pressure recurrence retain different state.

| Boundary | Full R14 | Compact R09–13 |
| --- | --- | --- |
| Setup and propagation, derived | Initialize three balanced integers per full site. Advance 8,388,608 pressures and 16,777,216 or 16,547,840 owned face fluxes. A cut removes $28·256$ faces per step. Each update carries across seven digits. | Import four $32×288$ matrices with 800 or 744 nonzeros in total. Apply 1,024 strips with $32(6·1024+32)$ or $32(6·1024+32-56)$ row terms over the run. Produce 32,768 pressures, a 256× site reduction. |
| Gather, rescale and output, derived | Direct reads at physical addresses. No Mesh import or integer text conversion. All 160 logical samples are required. | Fill and import 294,912 numeric lanes in total, with at most seven limb reads each for trimming and seven limbs each for import. Perform 32,768 scalar extractions and canonical exports, then 32,768 history and 32 scale multiplications by 16. Project the same 160 samples. |
| Simultaneous storage, reference ABI | One 28-byte pressure and two 28-byte fluxes per site, including inactive slots, 22,020,096 bytes. No old pressure copy is needed after the flux pass. | Three banks of 1,024 signed 32-byte slots, 98,304 bytes, plus scale and drive. The 892,936-byte fixed scratch includes 288 active descriptors borrowing bank limbs. Count the four matrices, input and result during application, result plus one scalar and one blob during readout, Mesh scratch and the 64-byte diagnostic buffer separately. |

The [measured capture](evidence/check.txt) gives 518,272 or 460,362
canonical bytes, below $32{,}768·59$. Each nonzero digit string needs
one multiply-add per digit per limb. The measured 506,944 or 447,576
digit passes and the rescalings above give $7(506944+32768+32)$
or $7(447576+32768+32)$ limb iterations. This is extra conversion
work compared with native access. More generally budget up to
$O(b^2)$ bit work per $b$-bit decimal conversion in each direction.
The context peaks of 143,278 or 137,006 bytes include library work
and exclude both host states. The diagnostic compares both layers
at each full site after each step, another 16,777,216 comparisons
per scene. It keeps both solvers live and supplies no timing ratio.

## Reverse feature map and open engineering tests

| Mandatory feature | Mathematical operations | Application checks still required |
| --- | --- | --- |
| F01 | O01–02, O06–09 | T08–11, T20–22, T26 input formats and validation |
| F02 | O02, O07–09 | T08–11, T20–22, T26 complete propagation |
| F03 | O01, O06, O08, O15 | T11, T13–14, T24–26 diagnostics and rebuild |
| F04 | O03, O10, O14 | T09–10, T20–26 ordered output files |
| F05 | O04, O10, O15 | T13, T26 checkpoint encoding, cross-backend restore |
| F06 | O09, O16 | T09–12, T16, T20–22, T24–25 full comparisons |
| F07 | Engineering only | T15, T26 installed, checkout and embedding builds |
| F08 | O16 for mathematical ranges | T12–16, T25–26 budgets, cancellation, recovery |
| F09 | O06, O08, O12–13, O15 | T20–24, T26 editor, replay and reporting |
| F10 | O08, O12–14 | T20–23, T25–26 analysis files, general display refinement |
| F11 | O05, O07, O11 | T08, T20–22, T26 ledger files and restart |
| F12 | O03, O10, O14 | T20, T22–23, T26 animation sequencing and codec |
