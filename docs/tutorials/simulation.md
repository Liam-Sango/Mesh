# Observe a response family and a grid

```sh
make -j1 build/make/examples/simulation/response_family build/make/examples/simulation/grid_action
./build/make/examples/simulation/response_family
./build/make/examples/simulation/grid_action
```

Run the [response family](../../examples/simulation/response_family.c) and [grid action](../../examples/simulation/grid_action.c) separately. Follow each from its input description through the final scalar.

## Parameter family

The one-dimensional model uses rational inputs. Import the rank-one family and solve for its structured response. Construct the observation from a compatible row, then inspect the two elements of the range. The expected endpoints are `1/4` and `1/2`. Keep the rationals exact by using the canonical text export. The scalar equation is `(2 + 1 + z)x = 1`. At `z = −1` the
response is 1/2, and at `z = +1` it is 1/4. The maximizing witness is
encoded as bit 0 for the negative sign. With unit quadratic weight, the
maximum energy is `(1/2)² = 1/4`.

## Grid action

The program applies taps `[−1,2,−1]` to a 2×2 grid of ones with zero
padding. Every cell has one in-range neighbor on each axis. The two
local contributions are each `2−1 = 1`. The program contracts the output
with the original all-ones input, giving `4 × 2 = 8`. With periodic
boundaries both neighbors would contribute, giving zero on each axis.
Changing the boundary requires updating the expected result too.

[Rank-one response](../specialists/S27.md) · [Grid stencils](../specialists/S47.md) · [Results and exports](../guides/extracting-results.md)
