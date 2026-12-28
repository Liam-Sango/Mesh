# S08 symbolic counts and scalar conversion

The registration benchmark invokes each of the 23 S08 implementation IDs with the required operand representations. Every pin runs at small, medium and large scales. The shared probe measures the pinned Mesh call. The independent C reference reports seven elapsed batches from typed operands to the mathematical result. It excludes fixture generation, Mesh import, export, and result validation.

| Workload | Small | Medium | Large |
| --- | ---: | ---: | ---: |
| Count top exponent, left operand | 192 | 768 | 3,072 |
| Terms in each sparse operand | 8 | 32 | 96 |
| Shift requested in scale | 7 | 10 | 13 |
| Bigint, natural or fraction numerator in bits | 29 | 257 | 901 |
| i64 magnitude in bits | 11 | 43 | 63 |

Sparse operands mix signed coefficients, overlapping exponents, and disjoint exponents. The right top exponent normally exceeds the left by one. Medium comparisons reverse this ordering. Large comparisons of matching formats use equal operands. Legacy operands are disagreement counts for the maps `3x` and `x` modulo a power of two. Each has exactly two signed terms under the legacy representation. Increasing its exponent increases expanded width while its compact storage stays fixed. Each comparison is checked against both the dense reference and the ordering implied by the top powers. For the signed scalar formats the medium case is positive and the other cases are negative. Fraction operands divide the numerator by three.

The count reference expands signed terms into dense base-2³² words, then performs signed arithmetic or an explicit dense shift. A separate modular evaluation checks the dense result. Exported Mesh counts and materialized integers are decoded and compared across all result words. The rational conversion reference forms a whole-number fraction with denominator one. The interval reference brackets a floating-point approximation by comparing endpoints with the original exact fraction using integer cross multiplication. The Mesh interval must contain the tight binary64 bracket and stay within six representable steps of its endpoints.
