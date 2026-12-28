#ifndef MESH_BENCH_WORKFLOW_H
#define MESH_BENCH_WORKFLOW_H

#include <mesh/mesh.h>

enum {
    WF_DATASETS = 3,
    WF_BAD_DATASET = WF_DATASETS,
    WF_MAX_INPUTS = 4,
    WF_MAX_OUTPUTS = 3,
    WF_MAX_STAGES = 3,
    WF_MAX_SIZE = 16
};

typedef struct {
    int64_t num, den;
} WfFraction;

typedef struct {
    const WfFraction *entries;
    size_t length;
} WfInput;

typedef struct {
    const char *registration;
    MeshRequest request;
    size_t count, operands[3];
} WfStage;

typedef WfFraction WfResult[WF_MAX_OUTPUTS][WF_MAX_SIZE];
typedef int64_t WfReferenceSetup[WF_MAX_SIZE][WF_MAX_SIZE];

typedef struct WfCase {
    const char *name;
    size_t scale, fixture_bytes, reference_scratch_bytes;
    size_t input_count, stage_count, output_count, fail_stage;
    size_t outputs[WF_MAX_OUTPUTS], lengths[WF_MAX_OUTPUTS];
    WfStage stages[WF_MAX_STAGES];
    WfInput inputs[WF_DATASETS + 1][WF_MAX_INPUTS];
    WfInput shared, bad_shared;
    const char *prepare_registration;
    MeshRequest prepare_request;
    void (*reference_prepare)(const struct WfCase *, WfReferenceSetup);
    void (*reference_run)(const struct WfCase *, WfReferenceSetup, size_t, WfResult);
} WfCase;

void wf_measure(const WfCase *job);
void wf_polynomial(void);
void wf_implicit(void);
void wf_numerical(void);
void wf_require(bool condition, const char *message);
WfFraction wf_fraction(int64_t num, int64_t den);
void wf_check(MeshContext *context, MeshApiStatus status, const char *operation);
MeshValue *wf_import(MeshContext *context, WfInput input);
void wf_export(MeshContext *context, const MeshValue *vector, size_t index, char *text, size_t capacity);

#endif
