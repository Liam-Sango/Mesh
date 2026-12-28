# Shared scalar work bounds

`mesh_num_bound(domain, B, &work, &scratch)` budgets one basic scalar call. For exact domains, `B` bounds the magnitude width of each incoming numerator and stored denominator. For an import, it must cover the raw input components. For a chain of calls, the caller must establish the width of the operands at each call and count the calls separately. The work units below are ledger debits from `numeric.c`, `interval.c` and `mesh_api_alloc`. Scratch counts live limb allocations above the caller-owned inputs, including a result under construction.

## Integer tariffs

Let `L = max(1, ceil(B/32))` and `w = floor(B/32)+2`, so `L <= w-1`. The following ceilings cover both ledger versions.

| Primitive | Work ceiling |
| --- | --- |
| Reserve `s` limbs | `s+1` including the v2 allocation debit if the limbs go on the heap |
| Copy or import `s` limbs | `2s+1` |
| Compare integers of at most `m` limbs | `2m+1` including the limb comparison debit and excluding the outer scalar wrapper |
| Add integers of at most `m` limbs | `4m+4` for `m >= 2`, covering two comparisons and the copy on the opposite-sign path |
| Multiply integers of at most `L` limbs | `L^2+4L+3` including reserve, the visit and the schoolbook product |

A copy uses inline storage for up to two limbs. The ceiling includes the allocation debit for larger copies. On a zero or unit fast path the skipped arithmetic leaves only the visit, reserve or copy. For shift, when the source and logical result have at most `m` limbs, the reserved length can reach `m+1`. The v2 debit is at most `3m+4`, including allocation, the visit and the source and result limb counts. V1 pays at most `m+2`.

For Z and Nat, addition, subtraction, multiplication, comparison, copy, negation and import are covered by `48*w^2`. The basic call adds at most two wrapper units and the finishing copy, if any, has at most `2L` limbs. Integer comparison and import need no cross-products. For Boolean and GF(2), the normal operands are inline and all basic routes fit the fixed 256 units. For Interval, rounding support costs at most four units, finite and order checks at most three, and the metered endpoint add, multiply and divide at most eight, twenty and ten, respectively. Setup, sign flips, endpoint comparisons and the wrapper fit within the fixed 256 units with room for a one-word constant conversion. The bit and interval paths use no limb heap on valid inputs.

## Rational arithmetic above 31 bits

Q addition can use three products and one sum before reduction. Q multiplication and division use two products. Min-plus multiplication uses rational addition, and min-plus addition uses comparison and a copy. For all these paths the raw width is at most `R = 2B+1`. Put `m = ceil(R/32)`, so `m <= 2w-2` and `m >= 2` here. Cross-product comparison uses at most two products and one comparison of components of at most `2L` limbs. Adding the outer debit, the min-plus wrapper and the result copy gives a ceiling of `2L^2+16L+19` for either comparison or min-plus addition.

For an ordered magnitude division let `g` be the dividend bit length minus the divisor bit length. The v2 loop costs `(4m+4)*(g+1)+1`. Its setup costs at most `5m+6` including the initial debit, remainder copy and alignment shift. A quotient reserve costs at most `m+1`, giving a total of at most `6m+8+(4m+4)*(g+1)` for a division with a quotient. When the dividend has fewer bits, division uses only the visit and remainder copy. A smaller dividend with the same bit length takes the full path with `g = 0`.

In Euclid's ordered part there are at most `2R` visits. For ordered magnitudes `a >= b > 0`, the first remainder is less than `a/2`: either `b <= a/2` or the quotient is one. Thus after two visits the first argument has at most half its previous magnitude. The sum of the bit gaps is at most `R` by telescoping across adjacent arguments. Including the outer loop visit, an ordered remainder therefore costs at most `9m+12+(4m+4)*g`. All ordered remainders together cost at most `(22m+28)*R`. The one possible initial visit with a smaller dividend costs at most `9m+12`, using the full path with zero gap.

The final two exact divisions each have at most `R` quotient-bit visits. Including the initial two copies and reduction debit gives the reduction ceiling `(30m+36)*R+25m+31`. Initial products, the sum, wrappers and the two possible finishing copies give the full ceiling
`3L^2+12L+(30m+36)*R+33m+48`.
Substitution bounds it by `(120w-48)*B+3w^2+132w-51`. The slack in `48*w^2+128*w*B` is at least `(8w+48)*B+45w^2-132w+51`, which is positive for `w >= 3`. The short reduction branch also fits this larger envelope. The same envelope covers import, copy and negation because those paths use the original components and omit the three-product setup.

The rational scratch peak has at most ten allocations, even if the cross-products and raw fraction remain live during a final exact division. The simultaneously owned allocations can include the cross-products, raw fraction, two Euclid operands, two exact quotients, one remainder and the aligned divisor. Each allocation uses at most `2w` limbs, including reserved padding. Compaction takes place after clearing the arithmetic temporaries and can briefly own both the old and replacement limb buffers. Both peaks fit `32*w` limbs. `mesh_num_heap_bound` accounts for the retained buffers of multiple compacted results separately. Each retained capacity is at most one more than its logical size, and values of at most two limbs are inline after finishing.

## Short rational arithmetic

When `B <= 31`, the raw rational width is at most 63 bits and the short reduction branch applies. Its v1 debit is fixed at 130 units. The v2 branch charges two units for every word remainder plus up to two for the exact divisions, in addition to the entry debit. The alternating Euclidean remainder sequence requires a larger work floor for widths from 26 through 31 bits.

A Q addition of the canonical inputs `264425524/1835435011` and `743723919/1569146920` has a raw numerator of `1779979416004714189` and denominator of `2880067194370816120`. These are consecutive Fibonacci numbers and give 89 remainder iterations, including the first visit with the smaller argument on the left. The v2 ledger debits `1 + 3*5 + 8 + 1 + 2*89 + 2 = 205` units. The same arithmetic runs for min-plus multiplication. This exceeds the previous 192-unit reservation and fits the 224-unit floor.

For a strictly ordered pair taking `t` word remainders, the larger magnitude is at least `F_(t+2)`. Working backward from the last nonzero remainder gives this lower bound when each quotient except the last is one. An equal pair takes one visit. A reversed pair adds at most one initial visit. Since `F_93 > 2^63`, the raw width of at most 63 bits allows at most 90 ordered visits plus one reverse visit. Allowing two wrapper units, three products of six, an addition of eleven, the reduction entry and two exact divides gives `2+18+11+1+2*91+2 = 216`, within 224. The addition allowance covers the opposite-sign route with two comparisons and a copy. Cancellation or an early error can only shorten the reduction or stop the charges. For `B <= 25` the raw width is at most 51 bits and `F_76 > 2^51` gives at most 73 ordered visits plus one reverse visit. The same accounting gives `182` units, within 192.

## Shifts, powers and conversions

`mesh_num_shift` requires a width accounting for the shifted numerator before reduction. The input coefficient width alone does not describe the shift. Its tariff includes the shift, denominator copy, reduction and finishing. `mesh_num_pow` includes a constant constructor, a possible base copy, one visit for every exponent bit, and at most `popcount(power)+floor(log2(power))` multiplications for positive powers on its general path. It requires a width bound across all intermediate operands. The scalar tariff alone does not budget a whole power call.

`mesh_num_to_f64` has its own bound. Let `F = floor(B/32)+36`. The scaling shift is at most 1074 bits. The bit-length gap after shifting, when nonnegative, is at most 53, so magnitude division visits at most 54 quotient bits. The original shift, a possible remainder doubling, the comparison, and the initial floating-point checks plus division fit `233F+361 <= 512F` units. The outer shift, aligned divisor, quotient and remainder are the four live buffers at the division peak. Remainder doubling can replace the aligned divisor at the later peak. Each uses at most `F` limbs.

`mesh_num_enclose` streams leading bits and reads discarded limbs only up to the first nonzero word. The overflow boundary check streams the two fixed shifts and the addition and comparison. With `m` the larger component limb count including an implicit unit denominator, its charge is at most `6m+132`. The two mantissa scans and fixed endpoint work give a total of at most `8m+190` units and zero limb scratch. This standalone conversion bound applies to the exact input components. The interval scalar tariff covers the fixed-width integer constructors.

These bounds cover charged work in the shared helpers. They leave the caller's structural loops, metadata denominator scans, direct calls to the unmetered word GCD and aggregate checked arithmetic to their own workload derivations. Errors can terminate the charged paths early. A checked work or scratch overflow yields no finite budget from the helper.
