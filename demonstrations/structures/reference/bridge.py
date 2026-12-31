"""Generate an exact certificate for one load on the 512-panel truss.
Verify against element extensions before exporting the reduced stiffness.
Only the specification reference uses Python (3.10+ standard library).
"""
from fractions import Fraction as Q
from pathlib import Path
import sys

N = 512
# Node coordinates are (4*j, 3*top) metres. Use 1 kN down as positive load.
# Here the load vector is minus the upward top-ordinate basis vector.
keys = [(j, top, axis) for j in range(N + 1) for top in range(2)
        for axis in range(2)
        if top or (j and (axis == 0 or j % 8))]
pos = {key: i for i, key in enumerate(keys)}
load = pos[N // 2, 1, 1]
n = len(keys)
bars = []


def bar(j, top, k, other, stiffness):
    dx, dy = 4*(k-j), 3*(other-top)
    length = 3 if not dx else (5 if dy else 4)
    row = {}
    for end, label, sign in [(j, top, -1), (k, other, 1)]:
        for axis, delta in enumerate([dx, dy]):
            key = end, label, axis
            if key in pos and delta:
                row[pos[key]] = Q(sign * delta, length)
    bars.append((stiffness, row))


for j in range(N + 1):
    bar(j, 0, j, 1, 18)
    if j:
        for level in range(2):
            bar(j-1, level, j, level, 16)
            bar(j-1, level, j, 1-level, 25)

# Symmetric upper triangle in station order. Each pivot must be positive.
matrix = [dict() for _ in keys]
for stiffness, row in bars:
    for i, a in row.items():
        for k, b in row.items():
            if k >= i:
                matrix[i][k] = matrix[i].get(k, 0) + stiffness*a*b
rhs = [Q(-int(i == load)) for i in range(n)]
for i, row in enumerate(matrix):
    d = row.pop(i)
    if d <= 0:
        raise ArithmeticError("non-positive pivot")
    rhs[i] /= d
    for k, a in row.items():
        rhs[k] -= a*rhs[i]
        for l, b in row.items():
            if l >= k:
                matrix[k][l] = matrix[k].get(l, 0) - (a/d)*b
    matrix[i] = {k: a/d for k, a in row.items()}
for i in reversed(range(n)):
    rhs[i] -= sum(a*rhs[k] for k, a in matrix[i].items())

balance = [Q(0)]*n
for stiffness, row in bars:
    force = stiffness*sum(a*rhs[k] for k, a in row.items())
    for i, a in row.items():
        balance[i] += a*force
if balance != [-int(i == load) for i in range(n)] or n != 1986 or len(bars) != 2561:
    raise ArithmeticError("failed exact equilibrium")
base = -1/rhs[load]
if base <= 9:
    raise ArithmeticError("loss of stiffness")

def limbs(value):
    return ", ".join(str((value >> i) & 0xffffffff) + "u"
                     for i in range(0, value.bit_length(), 32))


out = Path(sys.argv[1])
with (out/"certificate.h").open("w", encoding="ascii") as file:
    for name, z in (("num", base.numerator), ("den", base.denominator)):
        print("static const uint32_t", name, "[] = {", limbs(z), "};", file=file)
# Check each candidate's equilibrium by substitution. With the unit load b
# and Kw=b, K' (s*w) = b*(s + delta*s*h). K' remains positive definite
# since all axial stiffnesses stay positive and the support graph is fixed.
with (out/"expected.txt").open("w", encoding="ascii") as file:
    h = -rhs[load]
    for case in range(4096):
        delta = Q(2*case - 4095, 512)
        y = 1/(base + delta)
        if (y/h) + delta*y != 1:
            raise ArithmeticError("updated equilibrium")
        print(y, file=file)
print("certificate ok n=1986 members=2561 pivots=positive residual=0 bits=%d/%d" %
      (base.numerator.bit_length(), base.denominator.bit_length()))
