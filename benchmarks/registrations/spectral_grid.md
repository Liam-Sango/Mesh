# Boolean polynomial and Walsh grids

The 17 S23 and S24 pins run on 2, 4 and 6 binary axes with 4, 16 and 64 assignments. The input combines a mean of five with signed single-axis and adjacent-pair Walsh characters. Möbius inversion of its dense values gives the sparse multilinear polynomial. The nonzero mean exercises the constant coefficient in the Walsh sum, the uniform expectation and the integral over the unit cube. Inversion alone uses a centered copy.

The dense reference evaluates reductions and pointwise arithmetic from a precomputed table. The partial derivative takes the difference between the two faces of the first axis. Pullback flips the first bit. The Laplacian sums differences with one-bit neighbors. Noise averages over independent flips with probability one quarter.

The Walsh conversion uses a dense butterfly transform. The reverse
conversion uses subset inversion. The benchmark checks both by transforming
the coefficient vectors back to point values. The CP comparison copies the
dense equivalent into a new buffer and measures no CP factorization. The
inverse transforms the table, removes the constant mode, divides each other
coefficient by twice its degree and transforms back. Applying the dense
Laplacian checks the centered right-hand side. Every Mesh scalar and
every point of each returned function is checked outside the timers.
