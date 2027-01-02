# Frozen reference protocol

Define these measurements before observing the training or timing results.
These are short reference runs. Keep this file and all outcomes, including
regressions. The application gates in verification.md are separate.

The UTF-8 text is the unaltered Mesh guide *Choose a representation*
from commit 37b870197e37f82d3a81585c7834bb6e4ed55122, MIT, copyright
2026 Liam Sango. Use bytes [0,4900) for training and [4900,6134) for
validation. SHA-256 of [guide.txt](../datasets/guide.txt) is
`8252ae59527ac41cac4e6adcd8c6230e961fab1036993bd392e9e1a7045d1720`.
No preprocessing or boundary crossing. Split once, no seed selection.

* Train Standard, Expanded (4 by 16) and Structured (R=2) on the same
  consecutive length-eight next-byte windows starting at byte 0, stride
  eight. One optimizer step per window, eight steps. Seeds 17, 29, 43.
  Evaluate eight positions from offset 4900 before and after. Compare
  held-out cross entropy, bits/byte, perplexity and fixed-tape samples.
  Screen paired mean excess over Standard against 0.02 nats/byte.
  Tiny samples can expose a failure and cannot establish language quality.
* Measure the same learned function at a feasible explicit size. Expanded
  4 by 8, seed 17, same first training window, one step, then held-out
  prompt of eight and two incremental greedy predictions (feed the first
  prediction back). Include construction of the explicit W from the
  checkpoint or Mesh import in each phase and release it before the
  boundary. Do not charge independent validation to either timed path.
  Use identical host reverse rules in factor coordinates. Compare exact
  state and output after each pair. One warm pair then six alternating
  pairs, dense first in odd measured pairs. One CPU, monotonic clock,
  no dropping slow pairs. Keep train, decode and sum in seconds, compare
  per-pair dense/Mesh, report the full range. No significance or
  application performance conclusion. Allow 512 MiB resident and
  180 seconds per pair. Run the largest operator separately, without
  claiming a time for an unexecuted dense path.

## Additional control after the eight-byte screen

The first run gave excesses +0.002056381 and +0.061564583 nats/byte
respectively. R=2 missed the margin. Changing the number of initialization
draws also changed subsequent unstructured weights. Keep the first runs.
For a diagnostic, copy every shared initial row from Standard, including
the ordinary heads. Leave unique coordinates at their original values.
Report the effect on the original eight positions and on 16 disjoint
eight-position windows starting at 4900 with stride eight, reset positions
per window. Keep all seeds, training and margin. This test was designed
after seeing the screen. It cannot replace it. Also exercise all 256
positions through the Expanded cache and compare selected complete
next-byte logit rows with replay at the same positions.

## Full-width follow-up

Freeze a second pair after the explicit 4096² study. Compare Expanded
n=16 with a conventional explicit feature model using all the available
local key transformations. Calculate z once per key, expand each query
and transformed key once to 65,536 elements, then use contiguous binary64
dot products over the causal triangle, sharing the same factor-coordinate
backward pass. This avoids building W. The Mesh path uses S17 and S15.
Include a third, unpaired diagnostic using the same compact algebra on
the host. All three round the score to binary32. Use seed 17, 32 training
tokens, one update, 32 held-out prompt tokens followed by two greedy
predictions, rebuilding representations for each phase. Compare full
state, loss, logits, decisions and gradients, including prompt logits
and feedback. Use the same warmup, AB/BA, memory and time rules as the
first study. Time a diagnostic after each pair. Record contrary results.

## Reproduction conditions

The first capture on the activation-checkpoint revision overlapped
a proof build on the same low-priority core. Retain it in full with
the suffix `-overlap`. Repeat both timing series once, serially, with
no other Mesh jobs during the timed phases. Keep all six pairs in each
series, including slowdowns and any host-governor interruptions. Never
pool these into a performance qualification.

## Store-level audit rerun

The original pre-audit captures at `fa56d2ce33015b4d66a7169065a7b887d3e246d6`
preceded direct store logging. Keep the contended series as historical
diagnostics. Rerun both serial series with unchanged pairs and decision
rules, adding ordered scalar capture inside each measured route. Check
every value outside the measured regions, including the first score
where the normalized probability is always one. Expect 81 stores in
the smaller pair and 1,089 in the larger. The quality-only studies are
independent training screens. They have no conventional paired timing
or trajectory claim. Recount the printed means and timing ratios from
the new files separately.

## Longer autoregressive correspondence

Before the audit recheck, add a separate deterministic stress test
on the aligned seed 17, training the three architectures for the same
eight length-eight updates. Keep paired trained states for each. Use
full explicit features for Expanded and direct matrix entries for
Structured. For Standard both modes run ordinary C. Start from the
nine bytes `Choose a `. Generate 64 bytes greedily and 64 with k=8,
temperature .8 and stream 17 from the same checkpoint. Compare every
store, all 256 logits and probabilities per position, each feedback
decision, final stream and training state. Preserve every byte in hex,
including repetitions and non-text. This probes correspondence beyond
the two-byte pilot. It has no timing or language-quality threshold.
