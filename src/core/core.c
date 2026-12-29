/* Execute encoded operations under cumulative work and live memory limits. Programs count future
 * uses so intermediate codes can be released after their last consumer. */
#include "core/execution.h"
#include "api/context.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Keep the tail as raw allocated storage. Encoders can establish a typed
 * payload there without overlaying a declared character array. Aligning the
 * first member keeps the header size a multiple of the required alignment. */
struct MeshCode {
    _Alignas(MeshMaxAlign) MeshExecution *owner;
    const MeshFormat *format;
    size_t size;
    size_t references;
};

static MeshBuffer code_buffer(MeshCode *code)
{
    return (MeshBuffer){code->size ? (unsigned char *)code + sizeof *code : NULL, code->size};
}

typedef struct {
    const MeshCode *value;
    MeshCode *owned;
    size_t remaining_uses;
} MeshNode;

MeshStatus mesh_execution_charge(MeshExecution *execution, size_t work)
{
    /* Facade v2 bridges must supply their own tariff before reaching core work. */
    if (execution->facade_work_v2) {
        return MESH_STATUS_FORMAT_MISMATCH;
    }
    if (execution->work_reserved) {
        if (work > execution->reserved_work) {
            return MESH_STATUS_BUDGET_EXCEEDED;
        }
        execution->reserved_work -= work;
        return MESH_STATUS_OK;
    }
    if (work > execution->limits.work - execution->usage.work) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    execution->usage.work += work;
    return MESH_STATUS_OK;
}

/* Charge the whole ceiling before entering a kernel. Inner charges debit the reservation and cannot
 * consume unrelated context capacity. Unused units are not refunded. */
MeshStatus mesh_execution_begin_work(MeshExecution *execution, size_t ceiling)
{
    if (execution->work_reserved) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshStatus status = mesh_execution_charge(execution, ceiling);
    if (status == MESH_STATUS_OK) {
        execution->reserved_total += ceiling;
        execution->reserved_work = ceiling;
        execution->work_reserved = true;
    }
    return status;
}

void mesh_execution_end_work(MeshExecution *execution)
{
    if (execution->facade_work_v2) {
        return;
    }
    execution->undebited_total += execution->reserved_work;
    execution->work_reserved = false;
    execution->reserved_work = 0;
}

MeshStatus mesh_execution_allocate(MeshExecution *execution, size_t size, MeshBuffer *buffer)
{
    if (size > execution->limits.live_bytes - execution->usage.live_bytes) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    void *data = NULL;
    if (size != 0) {
        const MeshAllocator *allocator = execution->allocator;
        data = allocator == NULL ? malloc(size) : allocator->alloc(allocator->user, size);
    }
    if (size != 0 && data == NULL) {
        return MESH_STATUS_OUT_OF_MEMORY;
    }

    execution->usage.live_bytes += size;
    if (execution->usage.live_bytes > execution->usage.peak_bytes) {
        execution->usage.peak_bytes = execution->usage.live_bytes;
    }
    *buffer = (MeshBuffer){ .data = data, .size = size };
    return MESH_STATUS_OK;
}

void mesh_execution_free(MeshExecution *execution, MeshBuffer buffer)
{
    if (buffer.data != NULL) {
        const MeshAllocator *allocator = execution->allocator;
        if (allocator == NULL) {
            free(buffer.data);
        } else {
            allocator->free(allocator->user, buffer.data);
        }
    }
    execution->usage.live_bytes -= buffer.size;
}

bool mesh_execution_code_bytes(size_t payload, size_t *out)
{
    return mesh_api_add_size(sizeof(MeshCode), payload, out);
}

MeshStatus mesh_execution_create_managed(MeshLimits limits, size_t resident_bytes,
                                         const MeshAllocator *allocator, MeshExecution **output)
{
    if (output == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    /* Compatibility accounting preserves the legacy execution-header charge.
     * The facade always supplies an allocator and charges the extended size. */
    const size_t charged_header = allocator == NULL
        ? offsetof(MeshExecution, allocator) : sizeof(MeshExecution);
    if (resident_bytes > limits.live_bytes || charged_header > limits.live_bytes - resident_bytes) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }

    MeshExecution *execution = allocator == NULL ? malloc(sizeof *execution)
        : allocator->alloc(allocator->user, sizeof *execution);
    if (execution == NULL) {
        return MESH_STATUS_OUT_OF_MEMORY;
    }
    const size_t base_bytes = resident_bytes + charged_header;
    *execution = (MeshExecution){
        .limits = limits,
        .usage = { .live_bytes = base_bytes, .peak_bytes = base_bytes },
        .base_bytes = base_bytes,
        .allocator = allocator,
    };
    *output = execution;
    return MESH_STATUS_OK;
}

MeshStatus mesh_execution_create(MeshLimits limits, size_t resident_bytes,
                                 MeshExecution **output)
{
    return mesh_execution_create_managed(limits, resident_bytes, NULL, output);
}

MeshUsage mesh_execution_usage(const MeshExecution *execution)
{
    return execution->usage;
}

MeshStatus mesh_execution_destroy(MeshExecution *execution)
{
    if (execution == NULL || execution->usage.live_bytes != execution->base_bytes) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const MeshAllocator *allocator = execution->allocator;
    if (allocator == NULL) {
        free(execution);
    } else {
        allocator->free(allocator->user, execution);
    }
    return MESH_STATUS_OK;
}

const MeshFormat *mesh_code_format(const MeshCode *code)
{
    return code->format;
}

size_t mesh_code_size(const MeshCode *code)
{
    return code->size;
}

const void *mesh_code_data(const MeshCode *code)
{
    return code->size ? (const unsigned char *)code + sizeof *code : NULL;
}

void mesh_code_destroy(MeshExecution *execution, MeshCode *code)
{
    if (code == NULL || code->owner != execution) {
        return;
    }
    if (--code->references == 0) {
        mesh_execution_free(execution, (MeshBuffer){ code, sizeof *code + code->size });
    }
}

static int valid_code(const MeshExecution *execution, const MeshCode *code)
{
    return code != NULL && code->owner == execution;
}

static int valid_operation(const MeshOperation *operation)
{
    return operation != NULL && operation->output_format != NULL &&
           operation->plan != NULL && operation->run != NULL &&
           (operation->input_count == 0 || operation->input_formats != NULL);
}

MeshContext *mesh_core_facade_context(const MeshExecution *execution)
{
    return execution != NULL && execution->facade_work_v2 ? execution->facade_ledger->owner : NULL;
}

/* Only internal v2 calls pass the private token to a built-in callback.
 * Never cast a user-supplied descriptor parameter to a context. Keep the
 * binding local to this thread and restore it before leaving each callback. */
#ifdef _MSC_VER
static __declspec(thread) MeshContext *callback_context;
#else
static _Thread_local MeshContext *callback_context;
#endif

MeshContext *mesh_core_callback_meter(const void *parameters)
{
    return parameters == &callback_context ? callback_context : NULL;
}

MeshStatus mesh_core_facade_plan_encoder(MeshContext *ctx, const MeshEncoder *encoder,
                                         const void *input, MeshCodePlan *plan)
{
    if (ctx == NULL) {
        return encoder->plan(encoder->parameters, input, plan);
    }
    MeshContext *previous = callback_context;
    callback_context = ctx;
    const MeshStatus status = encoder->plan(&callback_context, input, plan);
    callback_context = previous;
    return status;
}

static MeshStatus facade_status(MeshApiStatus status)
{
    switch (status) {
    case MESH_OK: return MESH_STATUS_OK;
    case MESH_BUDGET: return MESH_STATUS_BUDGET_EXCEEDED;
    case MESH_NOMEM: return MESH_STATUS_OUT_OF_MEMORY;
    case MESH_RANGE: return MESH_STATUS_ARITHMETIC_OVERFLOW;
    default: return (MeshStatus)-1; /* Internal status propagated by the facade adapter. */
    }
}

MeshStatus mesh_core_facade_charge(const void *parameters, size_t units)
{
    MeshContext *ctx = (MeshContext *)parameters;
    if (ctx == NULL || units == 0) {
        return MESH_STATUS_OK;
    }
    if (!mesh_api_incremental(ctx) || ctx->execution->facade_ledger->scope != NULL) {
        return facade_status(mesh_api_charge(ctx, units));
    }
    /* An unconditional batch is the smallest certified core phase. */
    MeshWorkScope phase = {0};
    MeshApiStatus status = mesh_api_reserve_work(ctx, &phase, units);
    if (status == MESH_OK) {
        status = mesh_api_charge(ctx, units);
        mesh_api_release_work(ctx, &phase);
    }
    return facade_status(status);
}

MeshStatus mesh_core_facade_copy(const void *parameters, size_t bytes)
{
    return mesh_core_facade_charge(parameters, mesh_api_byte_work(bytes));
}

static MeshStatus bridge_allocate(MeshExecution *execution, size_t bytes, MeshBuffer *buffer)
{
    MeshContext *ctx = mesh_core_facade_context(execution);
    if (ctx == NULL) {
        return mesh_execution_allocate(execution, bytes, buffer);
    }
    *buffer = (MeshBuffer){ .size = bytes };
    return bytes == 0 ? MESH_STATUS_OK : facade_status(mesh_api_alloc(ctx, bytes, &buffer->data));
}

static MeshStatus prepare_code(MeshExecution *execution, const MeshFormat *format,
                               MeshCodePlan plan, MeshCode **code, MeshBuffer *scratch)
{
    MeshContext *ctx = mesh_core_facade_context(execution);
    const size_t available = execution->limits.live_bytes - execution->usage.live_bytes;
    if (sizeof(MeshCode) > available || plan.code_bytes > available - sizeof(MeshCode) ||
        plan.cost.scratch_bytes > available - sizeof(MeshCode) - plan.code_bytes) {
        size_t required;
        if (!mesh_api_add_size(sizeof(MeshCode), plan.code_bytes, &required) ||
            !mesh_api_add_size(required, plan.cost.scratch_bytes, &required)) {
            required = SIZE_MAX;
        }
        mesh_api_resource_failure(ctx, MESH_RESOURCE_LIVE_MEMORY, required, available);
        return MESH_STATUS_BUDGET_EXCEEDED;
    }

    MeshStatus status = ctx != NULL ? MESH_STATUS_OK : mesh_execution_charge(execution, plan.cost.work);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    MeshBuffer storage;
    status = bridge_allocate(execution, sizeof(MeshCode) + plan.code_bytes, &storage);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    status = bridge_allocate(execution, plan.cost.scratch_bytes, scratch);
    if (status != MESH_STATUS_OK) {
        mesh_execution_free(execution, storage);
        return status;
    }

    status = mesh_core_facade_copy(ctx, sizeof(MeshCode));
    if (status != MESH_STATUS_OK) {
        mesh_execution_free(execution, *scratch);
        mesh_execution_free(execution, storage);
        return status;
    }
    *code = storage.data;
    **code = (MeshCode){
        .owner = execution, .format = format, .size = plan.code_bytes, .references = 1,
    };
    return MESH_STATUS_OK;
}

static MeshStatus finish_code(MeshExecution *execution, MeshCode *code,
                              MeshBuffer scratch, MeshStatus status, MeshCode **output)
{
    mesh_execution_free(execution, scratch);
    if (status == MESH_STATUS_OK) {
        *output = code;
    } else {
        mesh_code_destroy(execution, code);
    }
    return status;
}

MeshStatus mesh_encode(MeshExecution *execution, const MeshEncoder *encoder,
                       const void *input, MeshCode **output)
{
    if (execution == NULL || encoder == NULL || encoder->output_format == NULL ||
        encoder->plan == NULL || encoder->run == NULL || output == NULL) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MeshContext *ctx = mesh_core_facade_context(execution);
    const void *parameters = ctx != NULL ? (const void *)&callback_context : encoder->parameters;
    MeshStatus status = ctx != NULL ? mesh_core_facade_charge(ctx, 1)
                                    : mesh_execution_charge(execution, 1);
    if (status == MESH_STATUS_OK) {
        status = ctx != NULL ? mesh_core_facade_charge(ctx, 1)
                            : mesh_execution_charge(execution, encoder->planning_work);
    }
    if (status != MESH_STATUS_OK) {
        return status;
    }

    MeshCodePlan plan = {0};
    status = mesh_core_facade_plan_encoder(ctx, encoder, input, &plan);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    MeshCode *code;
    MeshBuffer scratch;
    status = prepare_code(execution, encoder->output_format, plan, &code, &scratch);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    status = mesh_core_facade_charge(ctx, 1);
    if (status == MESH_STATUS_OK) {
        MeshContext *previous = callback_context;
        callback_context = ctx;
        status = encoder->run(parameters, input,
                              code_buffer(code),
                              scratch);
        callback_context = previous;
    }
    return finish_code(execution, code, scratch, status, output);
}

MeshStatus mesh_apply(MeshExecution *execution, const MeshOperation *operation,
                      const MeshCode *const *inputs, size_t input_count,
                      MeshCode **output)
{
    if (execution == NULL || !valid_operation(operation) || output == NULL ||
        input_count != operation->input_count || (input_count != 0 && inputs == NULL)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MeshContext *ctx = mesh_core_facade_context(execution);
    MeshOperation facade_operation;
    if (ctx != NULL) {
        facade_operation = *operation;
        facade_operation.parameters = &callback_context;
        operation = &facade_operation;
    }
    MeshStatus status = ctx != NULL ? mesh_core_facade_charge(ctx, 1)
                                   : mesh_execution_charge(execution, 1);
    if (ctx == NULL && status == MESH_STATUS_OK) {
        status = mesh_execution_charge(execution, input_count);
    }
    if (status != MESH_STATUS_OK) {
        return status;
    }
    for (size_t i = 0; i < input_count; ++i) {
        MESH_CORE_WORK(ctx, 1);
        if (!valid_code(execution, inputs[i]) || operation->input_formats[i] == NULL) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        MESH_CORE_WORK(ctx, 1);
        if (inputs[i]->format != operation->input_formats[i]) {
            return MESH_STATUS_FORMAT_MISMATCH;
        }
    }

    status = ctx != NULL ? mesh_core_facade_charge(ctx, 1)
                        : mesh_execution_charge(execution, operation->planning_work);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    MeshCodePlan plan = {0};
    MeshContext *previous = callback_context;
    callback_context = ctx;
    status = operation->plan(operation, inputs, &plan);
    callback_context = previous;
    if (status != MESH_STATUS_OK) {
        return status;
    }
    MeshCode *code;
    MeshBuffer scratch;
    status = prepare_code(execution, operation->output_format, plan, &code, &scratch);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    status = mesh_core_facade_charge(ctx, 1);
    if (status == MESH_STATUS_OK) {
        previous = callback_context;
        callback_context = ctx;
        status = operation->run(operation, inputs,
                                code_buffer(code),
                                scratch);
        callback_context = previous;
    }
    return finish_code(execution, code, scratch, status, output);
}

/* Validate the entire schedule before any primitive runs. The graph charge
 * covers each node and each input reference used by the scheduler. */
static MeshStatus validate_program(MeshExecution *execution, const MeshProgram *program,
                                   const MeshCode *const *inputs, size_t node_count,
                                   size_t *max_arity)
{
    MeshStatus status = mesh_execution_charge(execution, node_count);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    for (size_t i = 0; i < program->input_count; ++i) {
        if (!valid_code(execution, inputs[i])) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
    }

    for (size_t i = 0; i < program->step_count; ++i) {
        const MeshStep *step = &program->steps[i];
        const MeshOperation *operation = step->operation;
        if (!valid_operation(operation) ||
            (operation->input_count != 0 && step->input_indices == NULL)) {
            return MESH_STATUS_INVALID_ARGUMENT;
        }
        status = mesh_execution_charge(execution, operation->input_count);
        if (status != MESH_STATUS_OK) {
            return status;
        }
        if (operation->input_count > *max_arity) {
            *max_arity = operation->input_count;
        }

        for (size_t j = 0; j < operation->input_count; ++j) {
            const size_t index = step->input_indices[j];
            if (index >= program->input_count + i || operation->input_formats[j] == NULL) {
                return MESH_STATUS_INVALID_ARGUMENT;
            }
            const MeshFormat *format = index < program->input_count
                ? inputs[index]->format
                : program->steps[index - program->input_count].operation->output_format;
            if (format != operation->input_formats[j]) {
                return MESH_STATUS_FORMAT_MISMATCH;
            }
        }
    }
    return MESH_STATUS_OK;
}

static MeshStatus retain_code(const MeshCode *code, MeshCode **output)
{
    if (code->references == SIZE_MAX) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    /* Only the reference count changes. The public payload is read-only. */
    MeshCode *reference = (MeshCode *)code;
    ++reference->references;
    *output = reference;
    return MESH_STATUS_OK;
}

static void release_node(MeshExecution *execution, MeshNode *node)
{
    mesh_code_destroy(execution, node->owned);
    node->owned = NULL;
    node->value = NULL;
}

static MeshStatus run_steps(MeshExecution *execution, const MeshProgram *program,
                             MeshNode *nodes, const MeshCode **arguments, MeshCode **output)
{
    /* Keep the designated result through its last use, including later steps. */
    ++nodes[program->output_index].remaining_uses;
    for (size_t i = 0; i < program->step_count; ++i) {
        const MeshStep *step = &program->steps[i];
        for (size_t j = 0; j < step->operation->input_count; ++j) {
            ++nodes[step->input_indices[j]].remaining_uses;
        }
    }

    for (size_t i = 0; i < program->step_count; ++i) {
        const MeshStep *step = &program->steps[i];
        MeshNode *node = &nodes[program->input_count + i];
        const size_t arity = step->operation->input_count;
        for (size_t j = 0; j < arity; ++j) {
            arguments[j] = nodes[step->input_indices[j]].value;
        }
        const MeshStatus status = mesh_apply(execution, step->operation, arguments,
                                             arity, &node->owned);
        if (status != MESH_STATUS_OK) {
            return status;
        }
        node->value = node->owned;

        for (size_t j = 0; j < arity; ++j) {
            MeshNode *input = &nodes[step->input_indices[j]];
            if (--input->remaining_uses == 0) {
                release_node(execution, input);
            }
        }
        if (node->remaining_uses == 0) {
            release_node(execution, node);
        }
    }

    MeshNode *result = &nodes[program->output_index];
    if (result->owned == NULL) {
        return retain_code(result->value, output);
    }
    *output = result->owned;
    result->owned = NULL;
    return MESH_STATUS_OK;
}

MeshStatus mesh_execute(MeshExecution *execution, const MeshProgram *program,
                        const MeshCode *const *inputs, size_t input_count,
                        MeshCode **output)
{
    if (execution == NULL || program == NULL || output == NULL ||
        input_count != program->input_count || (input_count != 0 && inputs == NULL) ||
        (program->step_count != 0 && program->steps == NULL) ||
        program->step_count > SIZE_MAX - input_count) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    const size_t node_count = input_count + program->step_count;
    if (program->output_index >= node_count) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }

    size_t max_arity = 0;
    MeshStatus status = validate_program(execution, program, inputs, node_count, &max_arity);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    if (program->step_count == 0) {
        return retain_code(inputs[program->output_index], output);
    }
    size_t node_bytes, argument_bytes;
    if (!mesh_api_mul_size(node_count, sizeof(MeshNode), &node_bytes) ||
        !mesh_api_mul_size(max_arity, sizeof(const MeshCode *), &argument_bytes)) {
        return MESH_STATUS_BUDGET_EXCEEDED;
    }

    MeshBuffer node_storage;
    status = mesh_execution_allocate(execution, node_bytes, &node_storage);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    MeshBuffer argument_storage;
    status = mesh_execution_allocate(execution, argument_bytes, &argument_storage);
    if (status == MESH_STATUS_OK) {
        MeshNode *nodes = node_storage.data;
        for (size_t i = 0; i < node_count; ++i) {
            nodes[i] = (MeshNode){ .value = i < input_count ? inputs[i] : NULL };
        }
        status = run_steps(execution, program, nodes, argument_storage.data, output);
        for (size_t i = input_count; i < node_count; ++i) {
            release_node(execution, &nodes[i]);
        }
        mesh_execution_free(execution, argument_storage);
    }
    mesh_execution_free(execution, node_storage);
    return status;
}

MeshStatus mesh_decode(MeshExecution *execution, const MeshDecoder *decoder,
                       const MeshCode *code, const void *query, void *answer)
{
    if (execution == NULL || decoder == NULL || decoder->input_format == NULL ||
        decoder->plan == NULL || decoder->run == NULL || !valid_code(execution, code) ||
        (decoder->answer_bytes != 0 && answer == NULL)) {
        return MESH_STATUS_INVALID_ARGUMENT;
    }
    MeshContext *ctx = mesh_core_facade_context(execution);
    MeshDecoder facade_decoder;
    if (ctx != NULL) {
        MESH_CORE_WORK(ctx, 2); /* entry and format comparison */
        facade_decoder = *decoder;
        facade_decoder.parameters = &callback_context;
        decoder = &facade_decoder;
    }
    if (code->format != decoder->input_format) {
        return MESH_STATUS_FORMAT_MISMATCH;
    }

    MeshStatus status = ctx != NULL ? MESH_STATUS_OK : mesh_execution_charge(execution, 1);
    if (status == MESH_STATUS_OK) {
        status = ctx != NULL ? mesh_core_facade_charge(ctx, 1)
                            : mesh_execution_charge(execution, decoder->planning_work);
    }
    if (status != MESH_STATUS_OK) {
        return status;
    }
    MeshCost cost = {0};
    MeshContext *previous = callback_context;
    callback_context = ctx;
    status = decoder->plan(decoder, code, query, &cost);
    callback_context = previous;
    if (status != MESH_STATUS_OK) {
        return status;
    }

    const size_t available = execution->limits.live_bytes - execution->usage.live_bytes;
    if (decoder->answer_bytes > available || cost.scratch_bytes > available - decoder->answer_bytes ||
        (ctx == NULL && decoder->answer_bytes > SIZE_MAX - cost.work)) {
        size_t required;
        if (!mesh_api_add_size(decoder->answer_bytes, cost.scratch_bytes, &required)) {
            required = SIZE_MAX;
        }
        mesh_api_resource_failure(ctx, MESH_RESOURCE_LIVE_MEMORY, required, available);
        return MESH_STATUS_BUDGET_EXCEEDED;
    }
    /* The copy into the caller's answer is charged per byte. */
    status = ctx != NULL ? MESH_STATUS_OK
                        : mesh_execution_charge(execution, cost.work + decoder->answer_bytes);
    if (status != MESH_STATUS_OK) {
        return status;
    }

    MeshBuffer staging;
    status = bridge_allocate(execution, decoder->answer_bytes, &staging);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    MeshBuffer scratch;
    status = bridge_allocate(execution, cost.scratch_bytes, &scratch);
    if (status == MESH_STATUS_OK) {
        status = mesh_core_facade_charge(ctx, 1);
        if (status == MESH_STATUS_OK) {
            previous = callback_context;
            callback_context = ctx;
            status = decoder->run(decoder, code, query, staging, scratch);
            callback_context = previous;
        }
        if (status == MESH_STATUS_OK && staging.size != 0) {
            status = mesh_core_facade_copy(ctx, staging.size);
            if (status == MESH_STATUS_OK) {
                memcpy(answer, staging.data, staging.size);
            }
        }
        mesh_execution_free(execution, scratch);
    }
    mesh_execution_free(execution, staging);
    return status;
}
