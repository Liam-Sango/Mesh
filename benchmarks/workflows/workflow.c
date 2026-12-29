#include "workflow.h"
#include "../harness/timing.h"

#include <errno.h>
#include <inttypes.h>
#include <mesh/formats/vector.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <time.h>
#endif

/* Short reference batches can fit inside a single microsecond tick on
 * Darwin. Use its raw nanosecond clock for all phases of this comparison.
 * Registration timing windows keep their host CLOCK_MONOTONIC epoch. */
static inline uint64_t workflow_time_ns(void)
{
#ifdef __APPLE__
    return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
#else
    return bench_time_ns();
#endif
}

enum { TRIALS = 7, REUSES = 9, RESULTS = 1 + REUSES };
enum Phase { IMPORT, PREPARE, COMPILE, FIRST, REUSE, DECODE, PHASE_COUNT };

typedef struct {
    MeshContext *context;
    MeshPlan *plan;
    MeshValue *prepared;
    const MeshValue *inputs[WF_DATASETS + 1][WF_MAX_INPUTS];
    MeshValue *outputs[RESULTS][WF_MAX_OUTPUTS];
    WfResult decoded[RESULTS];
} MeshRun;

typedef struct {
    uint64_t elapsed[PHASE_COUNT];
    size_t work[PHASE_COUNT], budget, resident, peak, retained, payload, emitted, reuses;
} Sample;

static const char *active_workflow;

void wf_require(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "%s workflow: %s\n", active_workflow, message);
        exit(2);
    }
}

void wf_check(MeshContext *context, MeshApiStatus status, const char *operation)
{
    if (status != MESH_OK) {
        const MeshDiagnostic diagnostic = mesh_context_diagnostic(context);
        fprintf(stderr, "%s workflow: %s failed (%d, node %" PRIu32 ", %s)\n",
                active_workflow, operation, status, diagnostic.node,
                diagnostic.message ? diagnostic.message : "no diagnostic");
        exit(2);
    }
}

WfFraction wf_fraction(int64_t num, int64_t den)
{
    wf_require(den != 0, "zero denominator");
    if (den < 0) {
        den = -den;
        num = -num;
    }
    int64_t a = num % den;
    int64_t b = den;
    if (a < 0)
        a = -a;
    while (a) {
        const int64_t remainder = b % a;
        b = a;
        a = remainder;
    }
    return (WfFraction){num / b, den / b};
}

MeshValue *wf_import(MeshContext *context, WfInput input)
{
    MeshNumberInput *packed = malloc(input.length * sizeof *packed);
    uint32_t *numerator = malloc(input.length * sizeof *numerator);
    uint32_t *denominator = malloc(input.length * sizeof *denominator);
    wf_require(packed && numerator && denominator, "allocate input descriptor");
    for (size_t i = 0; i < input.length; ++i) {
        const WfFraction x = input.entries[i];
        const uint64_t magnitude = (uint64_t)(x.num < 0 ? -x.num : x.num);
        wf_require(magnitude <= UINT32_MAX && x.den > 0 && x.den <= UINT32_MAX,
                   "fixture coefficient exceeds the import representation");
        numerator[i] = (uint32_t)magnitude;
        denominator[i] = (uint32_t)x.den;
        packed[i] = (MeshNumberInput){
            .numerator = {x.num < 0 ? -1 : 1, 1, numerator + i},
            .denominator = {1, 1, denominator + i}};
        if (!x.num)
            packed[i].numerator = (MeshIntegerInput){0};
    }
    const MeshNumericVectorInput typed = {MESH_DOMAIN_Q, input.length, NULL, packed};
    MeshValue *value = NULL;
    wf_check(context, mesh_value_import(context, "vector.number@1", &typed, sizeof typed, &value),
          "import Q vector");
    free(denominator);
    free(numerator);
    free(packed);
    return value;
}

static size_t resident_bytes(const WfCase *job)
{
    size_t largest = job->shared.length;
    for (size_t v = 0; v <= WF_BAD_DATASET; ++v)
        for (size_t i = 0; i < job->input_count; ++i)
            if (job->inputs[v][i].length > largest)
                largest = job->inputs[v][i].length;
    return job->fixture_bytes + sizeof(MeshRun) +
           largest * (sizeof(MeshNumberInput) + 2 * sizeof(uint32_t));
}

static void import_datasets(const WfCase *job, MeshRun *run, size_t count)
{
    for (size_t v = 0; v < count; ++v)
        for (size_t i = 0; i < job->input_count; ++i)
            if (job->inputs[v][i].entries)
                run->inputs[v][i] = wf_import(run->context, job->inputs[v][i]);
}

static MeshValue *prepare(const WfCase *job, MeshContext *context, WfInput shared)
{
    MeshValue *points = wf_import(context, shared);
    const MeshValue *input = points;
    MeshValue *value = NULL;
    wf_check(context, mesh_call_specialist(context, job->prepare_registration,
                                       &job->prepare_request, &input, 1, NULL, &value),
          "prepare fixed product tree");
    mesh_value_release(points);
    return value;
}

static void prepare_datasets(const WfCase *job, MeshRun *run, size_t count)
{
    if (!job->shared.length)
        return;
    run->prepared = prepare(job, run->context, job->shared);
    for (size_t v = 0; v < count; ++v)
        run->inputs[v][0] = run->prepared;
}

static MeshGraph *graph(const WfCase *job, MeshContext *context)
{
    MeshGraph *result = NULL;
    wf_check(context, mesh_graph_create(context, &result), "create graph");
    MeshNodeId nodes[WF_MAX_INPUTS + WF_MAX_STAGES], outputs[WF_MAX_OUTPUTS];
    for (size_t i = 0; i < job->input_count; ++i)
        wf_check(context, mesh_graph_input(result, i, nodes + i), "add input");
    for (size_t i = 0; i < job->stage_count; ++i) {
        const WfStage *stage = job->stages + i;
        MeshNodeId args[3];
        for (size_t a = 0; a < stage->count; ++a)
            args[a] = nodes[stage->operands[a]];
        wf_check(context, mesh_graph_add(result, &stage->request, args, stage->count,
                                      nodes + job->input_count + i),
              stage->request.operation_id);
    }
    for (size_t i = 0; i < job->output_count; ++i)
        outputs[i] = nodes[job->outputs[i]];
    wf_check(context, mesh_graph_set_outputs(result, outputs, job->output_count), "add graph outputs");
    return result;
}

static void compile(const WfCase *job, MeshRun *run)
{
    MeshGraph *definition = graph(job, run->context);
    wf_check(run->context, mesh_plan_compile(run->context, definition, run->inputs[0],
                                         job->input_count, NULL, &run->plan),
          "compile graph");
    mesh_graph_release(definition);
}

static void release_outputs(const WfCase *job, MeshValue **outputs)
{
    for (size_t i = 0; i < job->output_count; ++i) {
        mesh_value_release(outputs[i]);
        outputs[i] = NULL;
    }
}

static void execute(const WfCase *job, MeshRun *run, size_t result)
{
    MeshContext *context = run->context;
    MeshValue **outputs = run->outputs[result];
    const size_t dataset = result % WF_DATASETS;
    if (run->plan) {
        wf_check(context, mesh_plan_run(context, run->plan, run->inputs[dataset], job->input_count,
                                     outputs, job->output_count),
              "run compiled graph");
        return;
    }

    MeshValue *intermediate[WF_MAX_STAGES] = {0};
    for (size_t i = 0; i < job->stage_count; ++i) {
        const WfStage *stage = job->stages + i;
        const MeshValue *args[3];
        for (size_t a = 0; a < stage->count; ++a) {
            const size_t id = stage->operands[a];
            args[a] = id < job->input_count ? run->inputs[dataset][id] :
                      intermediate[id - job->input_count];
        }
        wf_check(context, mesh_call(context, &stage->request, args, stage->count, NULL, intermediate + i),
              stage->request.operation_id);
    }
    for (size_t i = 0; i < job->output_count; ++i) {
        outputs[i] = intermediate[job->outputs[i] - job->input_count];
        wf_check(context, mesh_value_retain(outputs[i]), "retain workflow output");
    }
    for (size_t i = 0; i < job->stage_count; ++i)
        mesh_value_release(intermediate[i]);
}

void wf_export(MeshContext *context, const MeshValue *vector, size_t index, char *out, size_t capacity)
{
    const MeshAttr argument = {"index", MESH_ATTR_U64, {.u64 = index}};
    const MeshRequest request = {"vector.entry", &argument, 1};
    MeshValue *value = NULL;
    wf_check(context, mesh_call_specialist(context, "mesh.vector.entry.v1", &request, &vector, 1,
                                       NULL, &value), "read Q entry");
    MeshBlob text = {0};
    wf_check(context, mesh_value_export(context, value, "text/canonical", NULL, 0, &text),
          "export Q entry");
    wf_require(text.size < capacity, "canonical result exceeds output buffer");
    memcpy(out, text.data, text.size + 1);
    mesh_blob_release(context, &text);
    mesh_value_release(value);
}

static WfFraction read_cell(MeshContext *context, const MeshValue *vector, size_t index)
{
    char text[64];
    wf_export(context, vector, index, text, sizeof text);
    WfFraction result = {.den = 1};
    char *end;
    errno = 0;
    result.num = strtoimax(text, &end, 10);
    if (*end == '/')
        result.den = strtoimax(end + 1, &end, 10);
    wf_require(!errno && !*end && result.den > 0, "noncanonical or oversized result");
    return result;
}

static size_t decode(const WfCase *job, MeshRun *run)
{
    size_t bytes = 0;
    for (size_t v = 0; v < RESULTS; ++v)
        for (size_t o = 0; o < job->output_count; ++o) {
            MeshValueInfo info;
            wf_check(run->context, mesh_value_describe(run->outputs[v][o], &info), "describe output");
            wf_require(info.domain == MESH_DOMAIN_Q && info.guarantee == MESH_PRECISION_EXACT &&
                       info.logical_axis_count_known && info.logical_axis_count == job->lengths[o],
                       "unexpected output domain, guarantee or shape");
            if (!v)
                bytes += info.stored_bytes;
            for (size_t i = 0; i < job->lengths[o]; ++i)
                run->decoded[v][o][i] = read_cell(run->context, run->outputs[v][o], i);
        }
    return bytes;
}

static void destroy(const WfCase *job, MeshRun *run)
{
    for (size_t v = 0; v < RESULTS; ++v)
        release_outputs(job, run->outputs[v]);
    mesh_plan_release(run->plan);
    mesh_value_release(run->prepared);
    for (size_t v = 0; v <= WF_BAD_DATASET; ++v)
        for (size_t i = 0; i < job->input_count; ++i)
            if (job->inputs[v][i].entries)
                mesh_value_release((MeshValue *)run->inputs[v][i]);
    wf_check(run->context, mesh_context_destroy(run->context), "destroy context");
}

static void print_sample(const WfCase *job, const char *method, size_t trial, const Sample *s)
{
    printf("sample %s %zu %s %zu %zu", job->name, job->scale, method, trial, s->reuses);
    for (size_t i = 0; i < PHASE_COUNT; ++i)
        printf(" %" PRIu64, s->elapsed[i]);
    for (size_t i = 0; i < PHASE_COUNT; ++i)
        printf(" %zu", s->work[i]);
    printf(" %zu %zu %zu %zu %zu %zu\n", s->budget, s->resident, s->peak, s->retained,
           s->payload, s->emitted);
}

static void print_results(const WfCase *job, const char *method, size_t trial, WfResult *results)
{
    for (size_t v = 0; v < RESULTS; ++v)
        for (size_t o = 0; o < job->output_count; ++o) {
            printf("answer %s %zu %s %zu %zu %zu", job->name, job->scale, method, trial, v, o);
            for (size_t i = 0; i < job->lengths[o]; ++i) {
                const WfFraction x = results[v][o][i];
                printf(" %" PRId64 "/%" PRId64, x.num, x.den);
            }
            putchar('\n');
        }
}

static MeshConfig config(const WfCase *job)
{
    MeshConfig settings = mesh_config_default();
    const uint64_t ceiling = UINT64_C(1) << 60;
    settings.budget.work_units = ceiling > SIZE_MAX ? SIZE_MAX : (size_t)ceiling;
    settings.budget.resident_bytes = resident_bytes(job);
    return settings;
}

static void phase(MeshRun *run, Sample *s, enum Phase p, uint64_t start, size_t *previous_work)
{
    s->elapsed[p] = workflow_time_ns() - start;
    const size_t work = mesh_context_usage(run->context).charged_work;
    s->work[p] = work - *previous_work;
    *previous_work = work;
}

static size_t measure_mesh(const WfCase *job, bool compiled, size_t trial)
{
    const char *method = compiled ? "compiled" : "routed";
    const MeshConfig settings = config(job);
    Sample s = {.reuses = REUSES, .budget = settings.budget.work_units,
                .resident = settings.budget.resident_bytes};
    MeshRun run = {0};
    uint64_t start = workflow_time_ns();
    wf_check(NULL, mesh_context_create(&settings, &run.context), "create context");
    const size_t empty = mesh_context_usage(run.context).live_bytes;
    size_t work = 0;
    import_datasets(job, &run, WF_DATASETS);
    phase(&run, &s, IMPORT, start, &work);
    if (job->shared.length) {
        start = workflow_time_ns();
        prepare_datasets(job, &run, WF_DATASETS);
        phase(&run, &s, PREPARE, start, &work);
    }
    const size_t prepared_work = work;
    if (compiled) {
        start = workflow_time_ns();
        compile(job, &run);
        phase(&run, &s, COMPILE, start, &work);
    }
    s.retained = mesh_context_usage(run.context).live_bytes - empty;
    start = workflow_time_ns();
    execute(job, &run, 0);
    phase(&run, &s, FIRST, start, &work);
    start = workflow_time_ns();
    for (size_t i = 1; i <= s.reuses; ++i)
        execute(job, &run, i);
    phase(&run, &s, REUSE, start, &work);
    start = workflow_time_ns();
    s.payload = decode(job, &run);
    phase(&run, &s, DECODE, start, &work);
    const MeshAccounting end = mesh_context_usage(run.context);
    s.peak = end.peak_bytes;
    s.emitted = end.emitted_bytes;
    print_sample(job, method, trial, &s);
    print_results(job, method, trial, run.decoded);
    destroy(job, &run);
    return prepared_work;
}

static void measure_reference(const WfCase *job, size_t trial)
{
    Sample s = {.reuses = REUSES, .resident = job->fixture_bytes};
    WfReferenceSetup setup;
    WfResult value[RESULTS], decoded[RESULTS];
    s.retained = job->reference_prepare ? sizeof setup : 0;
    s.peak = s.resident + sizeof setup + sizeof value + sizeof decoded + job->reference_scratch_bytes;
    for (size_t o = 0; o < job->output_count; ++o)
        s.payload += job->lengths[o] * sizeof(WfFraction);
    if (job->reference_prepare) {
        const uint64_t start = workflow_time_ns();
        job->reference_prepare(job, setup);
        s.elapsed[PREPARE] = workflow_time_ns() - start;
    }
    uint64_t start = workflow_time_ns();
    job->reference_run(job, setup, 0, value[0]);
    BENCH_KEEP(value[0]);
    s.elapsed[FIRST] = workflow_time_ns() - start;
    start = workflow_time_ns();
    for (size_t i = 1; i <= s.reuses; ++i) {
        job->reference_run(job, setup, i % WF_DATASETS, value[i]);
        BENCH_KEEP(value[i]);
    }
    s.elapsed[REUSE] = workflow_time_ns() - start;
    start = workflow_time_ns();
    for (size_t v = 0; v < RESULTS; ++v)
        for (size_t o = 0; o < job->output_count; ++o)
            memcpy(decoded[v][o], value[v][o], job->lengths[o] * sizeof(WfFraction));
    BENCH_KEEP(decoded);
    s.elapsed[DECODE] = workflow_time_ns() - start;
    print_sample(job, "reference", trial, &s);
    print_results(job, "reference", trial, decoded);
}

static void explain(const WfCase *job, MeshRun *run)
{
    MeshBlob description = {0};
    wf_check(run->context, mesh_plan_explain(run->context, run->plan, &description), "explain plan");
    for (size_t i = 0; i < job->stage_count; ++i)
        wf_require(strstr(description.data, job->stages[i].registration) != NULL,
                   "compiled plan lacks an expected specialist");
    mesh_blob_release(run->context, &description);
}

static void refusal(const WfCase *job, const char *kind, MeshApiStatus status, size_t budget,
                    MeshAccounting before, MeshAccounting after, bool preserved)
{
    wf_require(before.live_bytes == after.live_bytes && before.emitted_bytes == after.emitted_bytes &&
               preserved, "refusal published an output or leaked storage");
    printf("refusal %s %zu %s %d %zu %zu %zu %d %d %d\n", job->name, job->scale, kind, status,
           budget, after.charged_work, after.peak_bytes, preserved,
           before.live_bytes == after.live_bytes, before.emitted_bytes == after.emitted_bytes);
}

static void probe_guarantee(const WfCase *job)
{
    const MeshConfig settings = config(job);
    MeshRun run = {0};
    wf_check(NULL, mesh_context_create(&settings, &run.context), "create guarantee probe context");
    import_datasets(job, &run, WF_DATASETS + 1);
    prepare_datasets(job, &run, WF_DATASETS + 1);
    compile(job, &run);
    explain(job, &run);
    MeshValue *bad = NULL;
    if (job->bad_shared.length) {
        bad = prepare(job, run.context, job->bad_shared);
        run.inputs[WF_BAD_DATASET][0] = bad;
    }
    execute(job, &run, 0);
    MeshValue *outputs[WF_MAX_OUTPUTS];
    memcpy(outputs, run.outputs[0], sizeof outputs);
    const MeshAccounting before = mesh_context_usage(run.context);
    const MeshApiStatus status = mesh_plan_run(run.context, run.plan, run.inputs[WF_BAD_DATASET],
                                               job->input_count, outputs, job->output_count);
    const MeshDiagnostic diagnostic = mesh_context_diagnostic(run.context);
    const WfStage stage = job->stages[job->fail_stage];
    wf_require(status == MESH_GUARANTEE && diagnostic.operation_id &&
               strcmp(diagnostic.operation_id, stage.request.operation_id) == 0,
               "invalid dataset did not reach the expected guarantee check");
    refusal(job, stage.request.operation_id, status, settings.budget.work_units, before,
            mesh_context_usage(run.context), memcmp(outputs, run.outputs[0], sizeof outputs) == 0);
    mesh_value_release(bad);
    destroy(job, &run);
}

static void probe_budget(const WfCase *job, size_t prepared_work)
{
    MeshConfig settings = config(job);
    settings.budget.work_units = prepared_work + 1048576;
    MeshRun run = {0};
    wf_check(NULL, mesh_context_create(&settings, &run.context), "create budget probe context");
    import_datasets(job, &run, WF_DATASETS);
    prepare_datasets(job, &run, WF_DATASETS);
    MeshGraph *definition = graph(job, run.context);
    const MeshAccounting before = mesh_context_usage(run.context);
    const MeshApiStatus status = mesh_plan_compile(run.context, definition, run.inputs[0],
                                                   job->input_count, NULL, &run.plan);
    wf_require(status == MESH_BUDGET, "tight compilation allowance did not give MESH_BUDGET");
    refusal(job, "compile-budget", status, settings.budget.work_units, before,
            mesh_context_usage(run.context), run.plan == NULL);
    mesh_graph_release(definition);
    destroy(job, &run);
}

void wf_measure(const WfCase *job)
{
    active_workflow = job->name;
    size_t prepared_work = 0;
    for (size_t trial = 0; trial < TRIALS; ++trial)
        for (size_t offset = 0; offset < 3; ++offset)
            switch ((trial + offset) % 3) {
            case 0:
                prepared_work = measure_mesh(job, true, trial);
                break;
            case 1:
                measure_mesh(job, false, trial);
                break;
            case 2:
                measure_reference(job, trial);
                break;
            }
    probe_guarantee(job);
    probe_budget(job, prepared_work);
}

int mesh_workflows(void)
{
    wf_polynomial();
    wf_implicit();
    active_workflow = "numerical";
    wf_numerical();
    return 0;
}
