"""Prepare an isolated source tree with tariff observers at the original call sites."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
# Make reads the catalogue at parse time, including for benchmark-only targets.
INPUTS = ('Makefile', 'cmake', 'examples/catalogue.tsv', 'src', 'include', 'benchmarks', 'tests', 'tools')


@dataclass(frozen=True)
class Tariff:
    name: str
    price: str
    argument: str
    anchor: tuple[int, tuple[str, ...]] | None = None
    empty_pass: str | None = None

# The second price is evaluated from the shape, storage size or branch
# conditions. A byte pass rounds up once, even if it spans many words.
VARIABLE = {
    "src/api/native.c": {
        21: Tariff('mesh_api_charge', 'WORDS(bytes)', 'mesh_api_byte_work(bytes)', (0, ('status = mesh_api_charge(ctx, mesh_api_byte_work(bytes));', 'if (status == MESH_OK)'))),
        51: Tariff('mesh_api_charge', 'WORDS(n * sizeof(uint64_t))', 'mesh_api_byte_work(bytes)', (0, ('status = mesh_api_charge(ctx, mesh_api_byte_work(bytes));', 'if (status == MESH_OK) {'))),
    },
    "src/api/context.c": {
        656: Tariff('mesh_api_charge', 'WORDS(bytes)', 'mesh_api_v2(ctx) ? mesh_api_byte_work(bytes) : bytes', (0, ('const MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx)',))),
    },
    "src/api/value.c": {
        252: Tariff('mesh_api_charge', 'WORDS(sizeof(MeshValue))', 'mesh_api_byte_work(sizeof(MeshValue))', (0, ('status = mesh_api_charge(ctx, mesh_api_byte_work(sizeof(MeshValue)));',))),
    },
    "src/core/core.c": {
        270: Tariff('mesh_core_facade_charge', 'WORDS(bytes)', 'mesh_api_byte_work(bytes)', (0, ('return mesh_core_facade_charge(parameters, mesh_api_byte_work(bytes));',))),
    },
    "src/core/vector.c": {
        46: Tariff('mesh_api_charge', 'bytes / (sizeof(uint64_t) + sizeof(MeshNum))', 'meta->layout[MESH_VECTOR_LENGTH]', (0, ('? mesh_api_charge(ctx, meta->layout[MESH_VECTOR_LENGTH]) : MESH_OK;',))),
    },
    "src/core/numeric.c": {
        189: Tariff('v2_charge', '0', 'n->size', (0, ('status = v2_charge(ctx, n->size);',)), 'n->size'),
        219: Tariff('v2_charge', '0', 'input->limb_count', (0, ('status = v2_charge(ctx, input->limb_count);',)), 'input->limb_count'),
        266: Tariff('mesh_api_charge', '1', 'mesh_api_v2(ctx) ? 1 : 3 * max + 1', (0, ('MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 3 * max + 1);',))),
        518: Tariff('mesh_api_charge', '1 + (gcd != den)', 'den == gcd ? 1 : 2', (0, ('status = mesh_api_charge(ctx, den == gcd ? 1 : 2);',))),
        874: Tariff('mesh_api_charge', '1', 'mesh_api_v2(ctx) ? 1 : 8', (0, ('MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 8);',))),
        945: Tariff('mesh_api_charge', '3', 'mesh_api_v2(ctx) ? 3 : 1', (0, ('status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 3 : 1);',))),
        997: Tariff('v2_charge', '1 + (domain == MESH_DOMAIN_INTERVAL)', 'domain == MESH_DOMAIN_INTERVAL ? 2 : 1', (1, ('return MESH_UNSUPPORTED;', 'MeshApiStatus status = v2_charge(ctx, domain == MESH_DOMAIN_INTERVAL ? 2 : 1);'))),
        1036: Tariff('v2_charge', '1 + (domain == MESH_DOMAIN_INTERVAL)', 'domain == MESH_DOMAIN_INTERVAL ? 2 : 1', (1, ('}', 'MeshApiStatus status = v2_charge(ctx, domain == MESH_DOMAIN_INTERVAL ? 2 : 1);'))),
        1104: Tariff('v2_charge', '6 + 5 * ((bits - 1) / 32 - (bits - take) / 32)', '5 * (high - words) + 6', (0, ('MeshApiStatus status = v2_charge(ctx, 5 * (high - words) + 6);',))),
        1184: Tariff('mesh_api_charge', '1', 'mesh_api_v2(ctx) ? 1 : 128 + v->numerator.size + v->denominator.size', (0, ('status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 128 + v->numerator.size + v->denominator.size);',))),
        1210: Tariff('v2_charge', '1 + 2 * !tiny', 'tiny ? 1 : 3', (0, ('status = v2_charge(ctx, tiny ? 1 : 3);',))),
        1270: Tariff('mesh_api_charge', '1', 'mesh_api_v2(ctx) ? 1 : 128 + 2 * (value->numerator.size + value->denominator.size)', (0, ('status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 :',))),
    },
    "src/registry/modules.c": {
        273: Tariff('mesh_api_charge', '1', 'mesh_api_v2(ctx) ? 1 : 3', (0, ('MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 3);',))),
        301: Tariff('mesh_api_charge', '2', 'mesh_api_v2(ctx) ? 2 : entry->key_bytes', (0, ('MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 2 : entry->key_bytes);',))),
    },
    "include/internal/planner/plan.h": {
        144: Tariff('mesh_api_charge', 'WORDS(bytes)', 'mesh_api_v2(ctx) ? mesh_api_byte_work(bytes) : bytes', (0, ('return mesh_api_charge(ctx, mesh_api_v2(ctx) ? mesh_api_byte_work(bytes) : bytes);',))),
    },
    "src/planner/signatures.c": {
        105: Tariff('mesh_api_charge', 'signature->first_count + signature->second_count', 'mesh_api_v2(ctx) ? groups : signature->bytes', (0, ('status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? groups : signature->bytes);',))),
    },
    "src/planner/request.c": {
        57: Tariff('mesh_api_charge', '2 + length / 4', '1 + mesh_api_byte_work(length + 1)', (0, ('*status = mesh_api_charge(c, 1 + mesh_api_byte_work(length + 1));',))),
        206: Tariff('mesh_plan_v2_charge', 'count + WORDS(sizeof(MeshAttr) * count)', 'count + mesh_api_byte_work(count * sizeof *attrs)', (0, ('status = mesh_plan_v2_charge(ctx, count + mesh_api_byte_work(count * sizeof *attrs));',))),
    },
    "src/planner/graph.c": {
        101: Tariff('mesh_plan_v2_charge', 'WORDS(n * sizeof(MeshNodeId))', 'mesh_api_byte_work(n * sizeof *p)', (0, ('alloc_status = mesh_plan_v2_charge(g->ctx, mesh_api_byte_work(n * sizeof *p));',))),
    },
    "src/planner/compile.c": {
        39: Tariff('mesh_plan_v2_charge', 'node->ninputs', 'node->ninputs', (0, ('status = mesh_plan_v2_charge(plan->ctx, node->ninputs);',))),
        129: Tariff('mesh_plan_v2_charge', 'later_node->ninputs', 'later_node->ninputs', (0, ('visit = mesh_plan_v2_charge(ctx, later_node->ninputs);',))),
        194: Tariff('mesh_plan_v2_charge', 'WORDS(p->count * sizeof(Node))', 'mesh_api_byte_work(node_bytes)', (0, ('s = mesh_plan_v2_charge(c, mesh_api_byte_work(node_bytes));',))),
        204: Tariff('mesh_plan_v2_charge', 'WORDS(sizeof(MeshNodeId) * p->noutputs)', 'mesh_api_byte_work(p->noutputs * sizeof *p->outputs)', (0, ('s = mesh_plan_v2_charge(c, mesh_api_byte_work(p->noutputs * sizeof *p->outputs));',))),
        212: Tariff('mesh_plan_v2_charge', '1 + WORDS(sizeof p->nodes[i].inputs)', '1 + mesh_api_byte_work(sizeof p->nodes[i].inputs)', (0, ('s = mesh_plan_v2_charge(c, 1 + mesh_api_byte_work(sizeof p->nodes[i].inputs));',))),
        281: Tariff('mesh_plan_v2_charge', 'p->noutputs + p->count', 'overhead_visits', (0, ('s = mesh_plan_v2_charge(c, overhead_visits);',))),
    },
    "src/planner/routes.c": {
        228: Tariff('mesh_api_charge', '1', 'mesh_api_v2(search->ctx) ? 1 : PROBE_WORK', (0, ('MeshApiStatus status = mesh_api_charge(search->ctx, mesh_api_v2(search->ctx) ? 1 : PROBE_WORK);',))),
        326: Tariff('mesh_api_charge', '1 + choice_steps', '(mesh_api_v2(search->ctx) ? 1 : 64) * (choice_steps + 1)', (0, ('status = mesh_api_charge(search->ctx, (mesh_api_v2(search->ctx) ? 1 : 64) * (choice_steps + 1));',))),
        580: Tariff('mesh_api_charge', '1', 'v2 ? 1 : indexed ? (pin ? 40u : 8u) : 3u * 40u', (0, ('status = mesh_api_charge(ctx, v2 ? 1 : indexed ? (pin ? 40u : 8u) : 3u * 40u);',))),
    },
    "src/planner/execute.c": {
        151: Tariff('mesh_api_charge', '1', 'v2 ? 1 : overhead.work', (0, ('status = mesh_api_charge(c, v2 ? 1 : overhead.work);',))),
        173: Tariff('mesh_api_charge', 'p->count + WORDS(sizeof *values * p->count)', 'mesh_api_byte_work(p->count * sizeof *values) + p->count', (0, ('status = v2 ? mesh_api_charge(c, mesh_api_byte_work(p->count * sizeof *values) + p->count) : MESH_OK;',))),
        184: Tariff('mesh_api_charge', 'WORDS(sizeof *uses * p->count)', 'mesh_api_byte_work(p->count * sizeof *uses)', (0, ('status = v2 ? mesh_api_charge(c, mesh_api_byte_work(p->count * sizeof *uses)) : MESH_OK;',))),
        199: Tariff('mesh_api_charge', 'p->noutputs + WORDS(sizeof *staged * p->noutputs)', 'mesh_api_byte_work(p->noutputs * sizeof *staged) + p->noutputs', (0, ('status = v2 ? mesh_api_charge(c, mesh_api_byte_work(p->noutputs * sizeof *staged) + p->noutputs) : MESH_OK;',))),
        210: Tariff('mesh_api_charge', 'p->noutputs', 'p->noutputs', (0, ('status = v2 ? mesh_api_charge(c, p->noutputs) : MESH_OK;',))),
        220: Tariff('mesh_api_charge', 'p->nodes[i].ninputs', 'p->nodes[i].ninputs', (0, ('status = v2 ? mesh_api_charge(c, p->nodes[i].ninputs) : MESH_OK;',))),
        240: Tariff('mesh_api_charge', 'node->ninputs', 'node->ninputs', (2, ('continue;', '}', 'status = v2 ? mesh_api_charge(c, node->ninputs) : MESH_OK;'))),
        255: Tariff('mesh_api_charge', 'node->ninputs', 'node->ninputs', (2, ('return status;', '}', 'status = v2 ? mesh_api_charge(c, node->ninputs) : MESH_OK;'))),
        290: Tariff('mesh_api_charge', 'WORDS(sizeof *outputs * p->noutputs)', 'mesh_api_byte_work(p->noutputs * sizeof *outputs)', (0, ('status = v2 ? mesh_api_charge(c, mesh_api_byte_work(p->noutputs * sizeof *outputs)) : MESH_OK;',))),
    },
    "src/specialists/legacy/routes.c": {
        215: Tariff('legacy_work', '1 + WORDS(sizeof *fg)', '1 + mesh_api_byte_work(sizeof *fg)', (0, ('s = legacy_work(ctx, 1 + mesh_api_byte_work(sizeof *fg));',))),
        229: Tariff('mesh_api_charge', '1', 'mesh_api_v2(ctx) ? 1 : enc->planning_work', (0, ('s = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : enc->planning_work);',))),
        470: Tariff('legacy_work', '4', 'mesh_api_byte_work(2 * sizeof(int64_t))', (0, ('s = legacy_work(ctx, mesh_api_byte_work(2 * sizeof(int64_t)));',))),
        520: Tariff('legacy_work', 'WORDS(sizeof *out)', 'mesh_api_byte_work(sizeof *out)', (1, ('if (v2) {', 's = legacy_work(ctx, mesh_api_byte_work(sizeof *out));'))),
        602: Tariff('legacy_work', 'WORDS(sizeof *out)', 'mesh_api_byte_work(sizeof *out)', (1, ('}', 's = legacy_work(ctx, mesh_api_byte_work(sizeof *out));'))),
    },
    "src/specialists/legacy/s01_integer_logic.c": {
        227: Tariff('MESH_CORE_WORK', '4 + 12 * WORD_BITS', '2 * (2 + 6 * WORD_BITS)', (0, ('MESH_CORE_WORK(meter, 2 * (2 + 6 * WORD_BITS));',))),
    },
    "src/specialists/discrete/s33_factor_graph.c": {
        751: Tariff('GRAPH_STEP', '1 + cells + WORDS(cells * sizeof(MeshNum))', 'setup', (0, ('s = GRAPH_STEP(v2, c, setup);',))),
        825: Tariff('GRAPH_STEP', '126', 'mesh_api_byte_work(sizeof(uint64_t[63]))', (0, ('MeshApiStatus s = GRAPH_STEP(v2, c, mesh_api_byte_work(sizeof(uint64_t[63])));',))),
        886: Tariff('GRAPH_STEP', 'cells', 'cells', (0, ('s = GRAPH_STEP(v2, c, cells);',))),
        961: Tariff('GRAPH_STEP', 'n + 126 + WORDS(126 * sizeof(size_t))', 'n + mesh_api_byte_work(sizeof(size_t[126]) + sizeof(uint64_t[63]))', (0, ('s = GRAPH_STEP(v2, c, n + mesh_api_byte_work(sizeof(size_t[126]) + sizeof(uint64_t[63])));',))),
        975: Tariff('GRAPH_STEP', 'WORDS(wfbytes)', 'mesh_api_byte_work(wfbytes)', (0, ('s = GRAPH_STEP(v2, c, mesh_api_byte_work(wfbytes));',))),
        1189: Tariff('GRAPH_STEP', 'WORDS(sizeof(Graph)) + total', 'ownership', (0, ('s = GRAPH_STEP(v2, c, ownership);',))),
        1196: Tariff('GRAPH_STEP', 'WORDS(sizeof(Axis) * g->n)', 'mesh_api_byte_work(g->n * sizeof(Axis))', (0, ('s = GRAPH_STEP(v2, c, mesh_api_byte_work(g->n * sizeof(Axis)));',))),
        1202: Tariff('GRAPH_STEP', 'WORDS(sizeof(size_t) * g->k)', 'mesh_api_byte_work(g->k * sizeof(size_t))', (0, ('s = GRAPH_STEP(v2, c, mesh_api_byte_work(g->k * sizeof(size_t)));',))),
        1208: Tariff('GRAPH_STEP', 'WORDS(sizeof(Factor) * g->f)', 'mesh_api_byte_work(g->f * sizeof(Factor))', (0, ('s = GRAPH_STEP(v2, c, mesh_api_byte_work(g->f * sizeof(Factor)));',))),
    },
    "src/specialists/discrete/s51_decomposition.c": {
        357: Tariff('mesh_api_charge', '16 * (m->bags + m->factors + m->n + m->incidences) + 4 * m->incidences * audit_log(m->n)', 'm->validation', (0, ('MeshApiStatus s = mesh_api_charge(ctx, m->validation);',))),
    },
    "src/specialists/discrete/s93_tree.c": {
        273: Tariff('mesh_api_charge', 'n * (1 + width * s) + width + m', 'm + n + cells', (0, ('status = mesh_api_charge(ctx, m + n + cells);',))),
    },
    "src/specialists/discrete/s94_subset.c": {
        49: Tariff('mesh_api_charge', 'in[0]->layout[MESH_VECTOR_LENGTH]', 'n', (0, ('s = mesh_api_charge(ctx, n);',))),
        65: Tariff('mesh_api_charge', 'in[0]->layout[MESH_VECTOR_LENGTH] >> 1', 'n / 2', (0, ('s = mesh_api_charge(ctx, n / 2);',))),
    },
    "src/specialists/discrete/s95_matroid.c": {
        258: Tariff('mesh_api_charge', '4 + p.m * (16 * (2 + audit_log(p.m)) + 8 * p.rows * (p.rank + 1))', 'p.steps', (0, ('s = mesh_api_charge(ctx, p.steps);',))),
    },
    "src/specialists/simulation/s27_response.c": {
        51: Tariff('rank_work', 'meta->layout[MESH_RESPONSE_CELLS]', 'meta->layout[MESH_RESPONSE_CELLS]', (0, ('MeshApiStatus status = rank_work(ctx, meta->layout[MESH_RESPONSE_CELLS]);',))),
        60: Tariff('rank_work', 'count + WORDS(bytes)', 'mesh_api_byte_work(bytes) + count', (0, ('status = rank_work(ctx, mesh_api_byte_work(bytes) + count);',))),
    },
    "src/specialists/simulation/s29_interaction.c": {
        57: Tariff('mesh_api_charge', 'WORDS(width * count)', 'mesh_api_byte_work(bytes)', (0, ('*status = mesh_api_charge(ctx, mesh_api_byte_work(bytes));',))),
        369: Tariff('mesh_api_charge', '2 * words * (1 + count - index) + WORDS((count - index) * sizeof(MeshNum))', 'mesh_api_byte_work((moved + 1) * words * sizeof(uint64_t)) + mesh_api_byte_work(moved * sizeof(MeshNum))', (0, ('MeshApiStatus status = mesh_api_charge(ctx, mesh_api_byte_work((moved + 1) * words * sizeof(uint64_t)) +',))),
        403: Tariff('mesh_api_charge', 'cap * n', 'cells', (0, ('status = mesh_api_charge(ctx, cells);',))),
        408: Tariff('mesh_api_charge', '1 + 2 * words', '1 + mesh_api_byte_work(words * sizeof(uint64_t))', (0, ('if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 1 + mesh_api_byte_work(words * sizeof(uint64_t)))) != MESH_OK)',))),
        423: Tariff('mesh_api_charge', '5 + 2 * words', '5 + mesh_api_byte_work(words * sizeof(uint64_t))', (0, ('if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 5 + mesh_api_byte_work(words * sizeof(uint64_t)))) != MESH_OK)',))),
        439: Tariff('mesh_api_charge', '2 * (1 + vector->counts[i])', '2 + 2 * vector->counts[i]', (0, ('if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 2 + 2 * vector->counts[i])) != MESH_OK)',))),
        562: Tariff('mesh_api_charge', '2 * WORDS(words * sizeof(uint64_t))', '4 * words', (0, ('if (mesh_api_v2(ctx) && (status = mesh_api_charge(ctx, 4 * words)) != MESH_OK)',))),
    },
    "src/specialists/algebra/s87_implicit.c": {
        209: Tariff('dense_visit', 'WORDS(bytes) + 2 * n * (n + 1)', 'mesh_api_byte_work(bytes) + cells', (0, ('s = dense_visit(ctx, mesh_api_byte_work(bytes) + cells);',))),
        254: Tariff('dense_visit', 'n + n', '2 * n', (0, ('s = dense_visit(ctx, 2 * n);',))),
    },
    "src/specialists/discrete/s92_parse.c": {
        318: Tariff('dense_visit', 'WORDS(plan.bytes) + plan.n * plan.n * plan.symbols', 'mesh_api_byte_work(plan.bytes) + plan.cells', (0, ('s = dense_visit(ctx, mesh_api_byte_work(plan.bytes) + plan.cells);',))),
        351: Tariff('dense_visit', 'count + count + count', '3 * count', (0, ('s = dense_visit(ctx, 3 * count);',))),
    },
    "src/specialists/process/s39_statistics.c": {
        178: Tariff('mesh_api_charge', 'count', 'count', (0, ('const MeshApiStatus status = mesh_api_charge(value->context, count);',))),
    },
    "src/specialists/simulation/s100_monte.c": {
        160: Tariff('mesh_api_charge', 'inputs[0]->meta.layout[MESH_VECTOR_LENGTH] + inputs[1]->meta.layout[MESH_VECTOR_LENGTH]', 'count + length', (0, ('s = mesh_api_charge(ctx, count + length);',))),
    },
}

PREAMBLE = """#include <stddef.h>
void mesh_recount_expected(size_t expected);
static inline size_t mesh_audit_words(size_t bytes) { return bytes ? 1 + (bytes - 1) / 4 : 0; }
static inline size_t mesh_audit_log(size_t n) {
    size_t k = 0;
    for (size_t i = n ? n - 1 : 0; i; i /= 2) ++k;
    return k;
}
"""

CALL = re.compile(r'\b(mesh_api_charge|v2_charge|graph_step|GRAPH_STEP|rank_work|legacy_work|'
                  r'mesh_plan_v2_charge|mesh_core_facade_charge|MESH_CORE_WORK|'
                  r'poly_visit|dense_visit|tensor_step|tensor_condition_step|visit)\(')


# Ignore delimiters inside comments and literals while keeping source offsets.
C_LITERAL_OR_COMMENT = re.compile(r"""//[^\n]*|/\*[\s\S]*?\*/|"(?:\\[\s\S]|[^"\\])*"|'(?:\\[\s\S]|[^'\\])*'""")
GUARDED_HELPERS = {
    "poly_visit", "dense_visit", "visit", "tensor_step", "tensor_condition_step",
    "mesh_plan_v2_charge", "rank_work", "legacy_work", "v2_charge",
}


def argument_bounds(source, opening, name):
    """Return the bounds of the final argument in a tariff helper call."""
    delimiters = []
    starts = [opening]
    for position in range(opening, len(source)):
        char = source[position]
        if char in "([{":
            delimiters.append(char)
        elif char in ")]}":
            if not delimiters:
                count = 3 if name == "GRAPH_STEP" else 2
                if char == ")" and len(starts) == count:
                    return starts[-1], position
                break
            if delimiters.pop() != {")": "(", "]": "[", "}": "{"}[char]:
                break
        elif char == "," and not delimiters:
            starts.append(position + 1)
    raise ValueError(f"unexpected argument list for {name}")


def instrument(text, rules):
    """Observe the work argument only when its expression is evaluated."""
    lines = text.splitlines(keepends=True)
    source = C_LITERAL_OR_COMMENT.sub(lambda match: re.sub(r'[^\r\n]', ' ', match[0]), text)
    masked = source.splitlines(keepends=True)
    offsets = []
    offset = 0
    for line in lines:
        offsets.append(offset)
        offset += len(line)
    edits = {}
    for number, rule in sorted(rules.items()):
        if not 1 <= number <= len(lines):
            raise ValueError(f"tariff outside source at line {number}")
        line = masked[number - 1]
        matches = [m for m in CALL.finditer(line) if m[1] == rule.name]
        if len(matches) != 1:
            raise ValueError(f"stale or ambiguous tariff at line {number}: {lines[number - 1].rstrip()}")
        opening = offsets[number - 1] + matches[0].end()
        try:
            start, end = argument_bounds(source, opening, rule.name)
        except ValueError as error:
            raise ValueError(f"{error} at line {number}") from error
        if ' '.join(text[start:end].split()) != rule.argument:
            raise ValueError(f"tariff debit argument changed at line {number}, expected {rule.argument}")
        price = rule.price.replace('WORDS(', 'mesh_audit_words(').replace('audit_log(', 'mesh_audit_log(')
        observer = f"mesh_recount_expected({price})"
        if rule.name in GUARDED_HELPERS:
            context = text[opening:start - 1].strip()
            if not re.fullmatch(r"\w+(?:->\w+)*", context):
                raise ValueError(f"unexpected context at line {number}: {context}")
            guard = f"mesh_api_v2({context})"
            if rule.empty_pass:
                # Nonempty limb passes already have their own arithmetic hook.
                guard += f" && !{rule.empty_pass}"
            observer = f"{guard} ? {observer} : (void)0"
        elif rule.name == "mesh_core_facade_charge":
            context = text[opening:start - 1].strip()
            observer = f"{context} && ({price}) ? {observer} : (void)0"
        edits[start] = f" ({observer}, ("
        edits[end] = "))"
    result = []
    previous = 0
    for position, addition in sorted(edits.items()):
        result += [text[previous:position], addition]
        previous = position
    return ''.join(result) + text[previous:]


def resolve_rules(source, rules):
    """Resolve each reviewed source snippet to exactly one current source line."""
    nonempty = [(i, line.strip()) for i, line in enumerate(source.splitlines(), 1) if line.strip()]
    positions = {}
    for index, (_, line) in enumerate(nonempty):
        positions.setdefault(line, []).append(index)
    normalized = tuple(line for _, line in nonempty)
    resolved = {}
    for hint, rule in rules.items():
        before, snippet = rule.anchor
        size = len(snippet)
        if not 0 <= before < size:
            raise ValueError(f"invalid source context at line {hint}")
        matches = []
        for index in positions.get(snippet[before], ()):
            start = index - before
            if start >= 0 and normalized[start:start + size] == snippet:
                matches.append(nonempty[index][0])
        if len(matches) != 1:
            reason = "ambiguous" if matches else "stale"
            raise ValueError(f"{reason} tariff near original line {hint}: {snippet[before]}")
        number, = matches
        if number in resolved:
            raise ValueError(f"duplicate tariff at line {number}")
        resolved[number] = rule
    return resolved


def specialist_observers(schedule):
    """Read independent C observers grouped by source and exact call context."""
    groups = {}
    current = None
    for block in schedule.strip().split("\n\n"):
        lines = block.splitlines()
        if not lines:
            raise ValueError("empty specialist observer block")
        if lines[0].startswith("// source: "):
            path = Path(lines[0].removeprefix("// source: "))
            if (len(lines) != 1 or path in groups or '..' in path.parts
                    or not ((path.parts[:2] == ('src', 'specialists') and path.suffix == '.c')
                            or (path.parts[:3] == ('include', 'internal', 'specialists') and path.suffix == '.h'))):
                raise ValueError(f"invalid observer source: {block}")
            current = groups[path] = []
            continue
        anchor = []
        while lines and lines[0].startswith("// before: "):
            anchor.append(lines.pop(0).removeprefix("// before: "))
        body = '\n'.join(lines)
        if current is None or len(anchor) < 2 or 'mesh_recount_expected(' not in body:
            raise ValueError(f"malformed specialist observer: {block}")
        current.append((tuple(anchor), body))
    if not groups or not all(groups.values()):
        raise ValueError("missing specialist observers")
    return groups


def insert_observers(text, blocks):
    """Insert before unique statements in the isolated build, never by line number."""
    rules = {i: Tariff('', '', '', (0, anchor)) for i, (anchor, _) in enumerate(blocks)}
    positions = resolve_rules(text, rules)
    bodies = dict(blocks)
    lines = text.splitlines(keepends=True)
    for line, rule in positions.items():
        lines[line - 1] = bodies[rule.anchor[1]] + '\n' + lines[line - 1]
    return ''.join(lines)


def source_files():
    """Use tracked paths in a checkout and the same input roots in an archive."""
    if (ROOT / '.git').exists():
        paths = subprocess.check_output(
            ['git', 'ls-files', '-z', '--cached', '--deduplicate', '--', *INPUTS], cwd=ROOT,
        )
        return [Path(os.fsdecode(path)) for path in paths.split(b'\0') if path]

    files = []
    for entry in INPUTS:
        path = ROOT / entry
        if path.is_file():
            files.append(Path(entry))
        else:
            for directory, children, names in os.walk(path):
                children[:] = sorted(name for name in children if name != '__pycache__')
                files.extend((Path(directory) / name).relative_to(ROOT) for name in sorted(names))
    return files


def prepare(destination):
    destination = destination.resolve()
    if ROOT / 'build' not in destination.parents or destination.exists():
        raise ValueError("use a fresh directory below build/")
    rules = {Path(path): entries.copy() for path, entries in VARIABLE.items()}
    for row in (HERE / 'fixed_tariffs.tsv').read_text().splitlines():
        path, line, name, price, encoded = row.split('\t')
        path, line = Path(path), int(line)
        if line in rules.setdefault(path, {}):
            raise ValueError(f'duplicate tariff {path}:{line}')
        before, snippet = json.loads(encoded)
        price = str(int(price))
        rules[path][line] = Tariff(name, price, price, (before, tuple(snippet)))

    observers = specialist_observers((HERE / 'observers.inc').read_text())
    files = source_files()
    missing = sorted((set(rules) | set(observers)).difference(files))
    if missing:
        raise ValueError(f"missing tariff sources {', '.join(map(str, missing))}")
    for path in files:
        if not (ROOT / path).is_file():
            raise ValueError(f"missing benchmark input: {path}")
    observed = {}
    for path in sorted(set(rules) | set(observers)):
        try:
            text = (ROOT / path).read_text()
            if path in observers:
                text = insert_observers(text, observers[path])
            entries = rules.get(path, {})
            observed[path] = instrument(text, resolve_rules(text, entries))
        except ValueError as error:
            raise ValueError(f'{path}: {error}') from error

    for path in files:
        src, dst = ROOT / path, destination / path
        dst.parent.mkdir(parents=True, exist_ok=True)
        if path in observed:
            dst.write_text(observed[path])
        else:
            shutil.copy2(src, dst)
    (destination / 'audit.h').write_text(PREAMBLE)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    prepare(parser.parse_args().destination)
