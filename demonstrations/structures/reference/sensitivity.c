/* One clamped spatial frame, length 2, nu = 0. Work in local order
 * (u, twist, v, theta_z, w, -theta_y). The clamp translates by 1 in x.
 * Compare every free DOF to the independent cantilever flexibility law. */
#include "check.h"

enum { E, AREA, IY, IZ, J, DENSITY, LOAD, PARAMETERS };
enum { DIM = 6 };

static void assemble(const int *p, int *a, int *f)
{
    const int axial = p[E] * p[AREA] / 2;
    a[0] = axial;
    a[7] = p[E] * p[J] / 4;
    for (int i = 2; i < DIM; i += 2) {
        const int ei = p[E] * p[i == 2 ? IZ : IY];
        int *block = &a[i * (DIM + 1)];
        block[0] = 3 * ei / 2;
        block[1] = block[DIM] = -block[0];
        block[DIM + 1] = 2 * ei;
    }
    /* Normalized gravity gives q = -3 rho A, including the fixed end
     * share. Only the free contributions (q, -q/3) enter this solve. */
    const int q = -3 * p[DENSITY] * p[AREA];
    const int external[] = {24, 24, 78 + q, -50 - q / 3, -36, 24};
    for (int i = 0; i < DIM; i++)
        f[i] = p[LOAD] * external[i];
    f[0] += axial;
}

static void reduced(char *out, int num, int den)
{
    int a = abs(num), b = den;
    while (b) {
        const int r = a % b;
        a = b;
        b = r;
    }
    if (den == a)
        snprintf(out, 32, "%d", num / a);
    else
        snprintf(out, 32, "%d/%d", num / a, den / a);
}

/* Return the selected displacement as numerator / *den. The same
 * denominator applies to both entries of a bending block. */
static int checked(const int *p, const int *a, const int *f, int axis, int *den)
{
    int n[DIM] = {2 * f[0], 4 * f[1]}, d[DIM] = {p[E] * p[AREA], p[E] * p[J]};
    for (int i = 2; i < DIM; i += 2) {
        n[i] = 8 * f[i] + 6 * f[i + 1];
        n[i + 1] = 6 * (f[i] + f[i + 1]);
        d[i] = d[i + 1] = 3 * p[E] * p[i == 2 ? IZ : IY];
    }
    char text[DIM][32];
    const char *want[DIM];
    for (int i = 0; i < DIM; i++) {
        reduced(text[i], n[i], d[i]);
        want[i] = text[i];
    }
    MeshValue *matrix = csr(a, DIM), *pattern = NULL, *rhs = vector(f, DIM);
    MeshValue *factor = ldlt(matrix, DIM, &pattern), *u = solve(factor, rhs);
    entries(u, DIM, want);
    mesh_value_release(u);
    mesh_value_release(factor);
    mesh_value_release(pattern);
    mesh_value_release(rhs);
    mesh_value_release(matrix);
    *den = d[axis];
    return n[axis];
}

void sensitivity(void)
{
    const int p[] = {12, 2, 2, 4, 4, 1, 1};
    const int axis[] = {0, 0, 4, 2, 1, 2, 2};
    const int u[] = {3, 2, 2, 1, -2, -1};
    /* Nonzero reference derivatives, in the same order as p. */
    const int num[] = {-1, -1, 1, -1, -1, -1, 2};
    const int den[] = {6, 1, 1, 2, 2, 4, 1};
    int a[DIM * DIM] = {0}, f[DIM], d;
    assemble(p, a, f);
    const int base = checked(p, a, f, 0, &d);
    CHECK(base == u[0] * d);
    for (int i = 0; i < DIM; i++) {
        int row = 0;
        for (int j = 0; j < DIM; j++)
            row += a[i * DIM + j] * u[j];
        CHECK(row == f[i]);
    }
    for (int k = 0; k < PARAMETERS; k++) {
        int next[PARAMETERS], b[DIM * DIM] = {0}, g[DIM], tangent[DIM];
        memcpy(next, p, sizeof next);
        next[k]++;
        assemble(next, b, g);
        /* Each single parameter enters the effective matrix and load
         * affinely. This difference is exact, including the lift term. */
        for (int i = 0; i < DIM; i++) {
            tangent[i] = g[i] - f[i];
            for (int j = 0; j < DIM; j++)
                tangent[i] -= (b[i * DIM + j] - a[i * DIM + j]) * u[j];
        }
        const int r = axis[k];
        const int direct = checked(p, a, tangent, r, &d);
        CHECK(direct * den[k] == d * num[k]);

        int selector[DIM] = {0}, dv;
        selector[r] = 1;
        const int v = checked(p, a, selector, r, &dv);
        int dual = v * tangent[r];
        if (r >= 2) {
            /* The off-diagonal entry of the inverse bending block. */
            dual += 6 * tangent[r + 1];
        }
        CHECK(direct * dv == dual * d);

        int df;
        const int alt = checked(next, b, g, r, &df);
        const int change = alt - u[r] * df;
        CHECK(change * num[k] > 0);
        /* The changed system acts on the finite difference, whereas
         * the original system acts on the tangent. */
        int dc;
        const int increment = checked(next, b, tangent, r, &dc);
        CHECK(change * dc == increment * df);
        CHECK((change * d == direct * df) == (k == DENSITY || k == LOAD));
    }
    puts("sensitivity ok E,A,Iy,Iz,J,density,load direct=adjoint finite=7 lift=1 gravity=updated");
}
