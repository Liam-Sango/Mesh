/* Linked only into the instrumented static fixture executables. Keep the
 * reference stack separate from MeshWorkLedger, including its balances. */
typedef struct {
    const MeshWorkScope *owner;
    size_t remaining;
} RecountFrame;

typedef struct {
    const char *file;
    unsigned line;
    size_t visits, total, maximum;
} RecountSite;

static struct {
    const Fixture *fixture;
    RecountFrame stack[128];
    RecountSite sites[512];
    size_t depth, count, committed, held, peak, issued, released, scoped, opened;
    size_t multiply, shift, divide, linear, passes, repriced, pending;
    size_t structural, structural_visits, unpriced_visits;
    size_t gates, capacity;
    bool expecting;
    uint64_t fingerprint;
} audit;

static void recount_stop(void)
{
    /* Verification exports run under a separate accounting model. */
    audit.fixture = NULL;
}

static size_t checked_sum(size_t left, size_t right)
{
    if (right > SIZE_MAX - left)
        fail(audit.fixture, "recount overflow");
    return left + right;
}

/* Each external gate observes the same prefix as the shadow ledger.
 * A nested debit consumes an existing reservation, never a second peak. */
static void recount_gate(size_t committed, size_t work)
{
    if (!audit.fixture)
        return;
    if (audit.depth || audit.held || audit.committed != committed || !work)
        fail(audit.fixture, "invalid admission prefix");
    size_t required = checked_sum(audit.committed, work);
    if (required > audit.capacity)
        audit.capacity = required;
    ++audit.gates;
}

static size_t checked_product(size_t left, size_t right)
{
    if (left && right > SIZE_MAX / left)
        fail(audit.fixture, "recount product overflow");
    return left * right;
}

/* A zero-price event still has to match its own debit. Do not carry
 * expectations across a second event or into result verification. */
void mesh_recount_expected(size_t expected)
{
    if (!audit.fixture)
        return;
    if (audit.expecting || audit.pending)
        fail(audit.fixture, "overlapping tariff events");
    audit.expecting = true;
    audit.pending = expected;
}

void mesh_recount_price(char primitive, size_t left, size_t right, size_t charged)
{
    if (!audit.fixture)
        return;
    size_t price = 0;
    if (primitive == 'c') {
        const size_t width = left > right ? left : right;
        price = width ? checked_sum(width, 1) : 2;
        ++audit.linear;
    } else if (primitive == 'b' && left) {
        price = 1 + (left - 1) / 4;
        ++audit.passes;
    } else if (primitive == '*') {
        /* Row-by-column schoolbook work including both operand scans. */
        price = checked_product(checked_sum(left, 1), checked_sum(right, 1));
        ++audit.multiply;
    } else if (primitive == '/' && left >= right && right) {
        const size_t limbs = 1 + (left - 1) / 32;
        const size_t rounds = left - right + 1;
        price = checked_sum(1, checked_product(checked_product(4, rounds), limbs + 1));
        ++audit.divide;
    } else if (primitive == '<' && left) {
        const size_t result_bits = checked_sum(left, right);
        price = checked_sum(3 + (left - 1) / 32, (result_bits - 1) / 32);
        ++audit.shift;
    }
    if (!price || audit.pending || audit.expecting || price != charged)
        fail(audit.fixture, "independent arithmetic price");
    audit.pending = price;
    audit.repriced = checked_sum(audit.repriced, price);
}

void mesh_recount_scope(const MeshWorkScope *owner, size_t amount, bool opening)
{
    if (!audit.fixture)
        return;
    if (opening) {
        if (audit.depth == sizeof audit.stack / sizeof *audit.stack)
            fail(audit.fixture, "recount stack capacity");
        if (audit.depth) {
            RecountFrame *parent = &audit.stack[audit.depth - 1];
            if (parent->remaining < amount)
                fail(audit.fixture, "delegation exceeds parent");
            parent->remaining -= amount;
        } else {
            if (audit.held || amount > SIZE_MAX - audit.committed)
                fail(audit.fixture, "root exceeds capacity");
            audit.held = amount;
            audit.issued = checked_sum(audit.issued, amount);
            if (amount > audit.peak)
                audit.peak = amount;
        }
        audit.stack[audit.depth++] = (RecountFrame){owner, amount};
        ++audit.opened;
        return;
    }
    if (!audit.depth || audit.stack[audit.depth - 1].owner != owner ||
        audit.stack[audit.depth - 1].remaining != amount)
        fail(audit.fixture, "scope owner or balance mismatch");
    if (--audit.depth) {
        RecountFrame *parent = &audit.stack[audit.depth - 1];
        parent->remaining = checked_sum(parent->remaining, amount);
    } else {
        if (audit.held != amount)
            fail(audit.fixture, "root remainder mismatch");
        audit.held = 0;
        audit.released = checked_sum(audit.released, amount);
    }
}

void mesh_recount_debit(size_t work, const char *file, unsigned line)
{
    if (!audit.fixture)
        return;
    if ((audit.expecting || audit.pending) && audit.pending != work) {
        fprintf(stderr, "%s:%u expected %zu, charged %zu\n", file, line, audit.pending, work);
        fail(audit.fixture, "tariff mismatch");
    }
    if (audit.expecting) {
        audit.structural = checked_sum(audit.structural, audit.pending);
        ++audit.structural_visits;
        audit.expecting = false;
    } else if (!audit.pending) {
        ++audit.unpriced_visits;
    }
    audit.pending = 0;
    if (audit.depth) {
        RecountFrame *frame = &audit.stack[audit.depth - 1];
        if (frame->remaining < work || audit.held < work)
            fail(audit.fixture, "debit exceeds reservation");
        frame->remaining -= work;
        audit.held -= work;
        audit.scoped = checked_sum(audit.scoped, work);
    }
    audit.committed = checked_sum(audit.committed, work);
    audit.fingerprint = (audit.fingerprint ^ work) * UINT64_C(1099511628211);
    size_t i = 0;
    while (i < audit.count && (audit.sites[i].line != line || strcmp(audit.sites[i].file, file)))
        ++i;
    if (i == audit.count) {
        if (i == sizeof audit.sites / sizeof *audit.sites)
            fail(audit.fixture, "recount site capacity");
        audit.sites[audit.count++] = (RecountSite){.file = file, .line = line};
    }
    RecountSite *site = &audit.sites[i];
    ++site->visits;
    site->total = checked_sum(site->total, work);
    if (work > site->maximum)
        site->maximum = work;
}

static void recount_fixture(const Fixture *fixture, const char *variant, uint64_t shape)
{
    memset(&audit, 0, sizeof audit);
    audit.fingerprint = UINT64_C(14695981039346656037);
    audit.fixture = fixture;
    PhaseSweep trace = {.target = SIZE_MAX, .balanced = true};
    const Trial trial = replay_observed(fixture, unlimited, &trace);
    if (!trace.balanced || !balanced_trial(&trial) || trial.status != MESH_OK ||
        audit.depth || audit.held || audit.pending || audit.expecting ||
        audit.gates != trace.count || audit.capacity != trace.maximum_capacity || audit.capacity < audit.committed ||
        audit.committed != trial.usage.charged_work || audit.scoped != trial.work.scoped_work ||
        audit.peak != trial.work.peak_reserved_work || audit.issued != trial.work.issued_work ||
        audit.released != trial.work.released_work || audit.fingerprint != trial.debit_fingerprint)
        fail(fixture, "recount differs from ledger");
    fputs("mesh_recount {\"pin\":", stdout);
    print_string(fixture->pin);
    fputs(",\"variant\":", stdout);
    print_string(variant);
    print_operands(fixture);
    printf(",\"structural\":%zu,\"structural_visits\":%zu,\"unpriced_visits\":%zu",
           audit.structural, audit.structural_visits, audit.unpriced_visits);
    print_trial("success", &trial);
    fputs(",\"result\":", stdout);
    print_info(fixture->replay_meta);
    printf(",\"capacity_witness\":{\"gate_count\":%zu,\"committed\":%zu,"
           "\"required\":%zu,\"node\":%" PRIu32 ",\"gate\":",
           trace.count, trace.peak.committed, trace.peak.requested, trace.peak.node);
    print_string(trace.peak.gate);
    fputs(",\"phase\":", stdout);
    print_optional_text(trace.peak.phase);
    putchar('}');
    printf(",\"linear_limb_ops\":%zu,\"limb_passes\":%zu", audit.linear, audit.passes);
    printf(",\"shape\":\"%016" PRIx64 "\",\"charged\":%zu,\"scoped\":%zu,\"peak\":%zu,"
           "\"issued\":%zu,\"released\":%zu,\"opened\":%zu,\"debits\":\"%016" PRIx64 "\","
           "\"multiplies\":%zu,\"divisions\":%zu,\"shifts\":%zu,\"repriced\":%zu,\"sites\":[",
           shape, audit.committed, audit.scoped, audit.peak, audit.issued, audit.released, audit.opened,
           audit.fingerprint, audit.multiply, audit.divide, audit.shift, audit.repriced);
    for (size_t i = 0; i < audit.count; ++i) {
        const RecountSite *site = &audit.sites[i];
        printf("%s[", i ? "," : "");
        print_string(site->file);
        printf(",%u,%zu,%zu,%zu]", site->line, site->visits, site->total, site->maximum);
    }
    puts("]}");
}
