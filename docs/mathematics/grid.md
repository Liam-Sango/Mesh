# Grid stencils and separated convolution

## S47 · Stencils on CP and tensor trains

A stencil tap at offset `s` reads `j+s`. Spacing must be positive. Include
physical scaling in the weights, since the kernel does not divide by spacing.

For a Cartesian grid the separable stencil is a sum of operators with
one local stencil and identity operators on all other axes. Applied to a
CP function, each sum term changes just the corresponding factor. Rank
is bounded by input rank times axis count. Each local stencil visits only
the admitted offsets. Zero boundary omits out-of-domain taps, and periodic
boundary reduces each offset modulo the axis length.

A TT stencil application uses a two-state bond alongside the input TT
bond. The transition from state zero to state one applies the local
stencil, and a transition that stays in its state copies the local
core. A chain beginning in zero and ending in one takes exactly one
stencil transition. Thus the resulting TT is the entire sum with at most
twice the input bond ranks and at most four times its core storage.
Both apply routes operate on the stored factors or cores and local taps.

## Rayleigh quotient and Kronecker conversion

For a product vector the Rayleigh quotient is the sum of local
`(vᵢᵀ Lᵢ vᵢ)/(vᵢᵀ vᵢ)`. Other axes contribute the same norm
factors to numerator and denominator, and each local norm must be
certified positive. For exact rationals the common squared denominator of
each local vector cancels in its quotient. Summing the quotients then uses
at most two copies of each vector coefficient width and one copy of each
stencil weight width, plus bits for the number of summands.
The Kronecker bridge writes one term per axis using
explicit local matrices. With `d` axes of lengths `Nᵢ`, it charges
`d × Σᵢ Nᵢ²` local cells and
enforces the resource bounds before allocating them.

## S48 · Separable convolution

A filter operates on two or three axes. For a product filter, convolution along every axis applies the
corresponding one-dimensional stencil to each factor of each CP term.
The filter uses the source index `j - s` for tap offset `s`. For example, with zero padding, a single unit tap at +1 maps `[2,3,5]`
to `[0,2,3]` by convolution. The stencil convention gives `[3,5,0]`.
The representation retains the original rank. For rank `R` and `kᵢ` taps on axis `i`,
the kernel takes `O(R × Σᵢ Nᵢ (1 + kᵢ))` work including output writes.
Even a zero-tap axis needs storage. Admission uses the maximum tap count
as a conservative bound. Both stencils and filters accept matching domains
and can apply a rational kernel to integer or natural factors.
The scalar field wrapper retains
a CP value, so B10 can expose that value without copying its coefficients.
Field projection and bounded tile extraction can then use the common
field routes.
