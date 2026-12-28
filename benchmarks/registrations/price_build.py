"""Prepare an isolated source tree with tariff observers at the original call sites."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent

# The second price is evaluated from the shape, storage size or branch
# conditions. A byte pass rounds up once, even if it spans many words.
VARIABLE = {
    "src/api/native.c": {21: "WORDS(bytes)", 51: "WORDS(n * sizeof(uint64_t))"},
    "src/api/context.c": {656: "WORDS(bytes)"},
    "src/api/value.c": {252: "WORDS(sizeof(MeshValue))"},
    "src/core/core.c": {270: "WORDS(bytes)"},
    "src/core/vector.c": {46: "bytes / (sizeof(uint64_t) + sizeof(MeshNum))"},
    "src/core/numeric.c": {
        189: "0", 219: "0", 266: "1", 518: "1 + (gcd != den)", 874: "1", 945: "3",
        997: "1 + (domain == MESH_DOMAIN_INTERVAL)", 1036: "1 + (domain == MESH_DOMAIN_INTERVAL)",
        1104: "6 + 5 * ((bits - 1) / 32 - (bits - take) / 32)", 1184: "1",
        1210: "1 + 2 * !tiny", 1270: "1",
    },
    "src/registry/modules.c": {273: "1", 301: "2"},
    "include/internal/planner/plan.h": {144: "WORDS(bytes)"},
    "src/planner/signatures.c": {105: "signature->first_count + signature->second_count"},
    "src/planner/request.c": {57: "2 + length / 4", 206: "count + WORDS(sizeof(MeshAttr) * count)"},
    "src/planner/graph.c": {101: "WORDS(n * sizeof(MeshNodeId))"},
    "src/planner/compile.c": {
        39: "node->ninputs", 129: "consumer->ninputs",
        194: "WORDS(p->count * sizeof(Node))", 204: "WORDS(sizeof(MeshNodeId) * p->noutputs)",
        212: "1 + WORDS(sizeof p->nodes[i].inputs)", 281: "p->noutputs + p->count",
    },
    "src/planner/routes.c": {228: "1", 326: "1 + choice_steps", 580: "1"},
    "src/planner/execute.c": {
        151: "1", 173: "p->count + WORDS(sizeof *values * p->count)",
        184: "WORDS(sizeof *uses * p->count)", 199: "p->noutputs + WORDS(sizeof *staged * p->noutputs)",
        210: "p->noutputs", 220: "p->nodes[i].ninputs", 240: "node->ninputs",
        255: "node->ninputs", 290: "WORDS(sizeof *outputs * p->noutputs)",
    },
    "src/specialists/legacy/routes.c": {
        215: "1 + WORDS(sizeof *fg)", 229: "1", 470: "4",
        520: "WORDS(sizeof *out)", 602: "WORDS(sizeof *out)",
    },
    "src/specialists/legacy/s01_integer_logic.c": {227: "4 + 12 * WORD_BITS"},
    "src/specialists/discrete/s33_factor_graph.c": {
        751: "1 + cells + WORDS(cells * sizeof(MeshNum))", 825: "126", 886: "cells",
        961: "n + 126 + WORDS(126 * sizeof(size_t))", 975: "WORDS(wfbytes)",
        1189: "WORDS(sizeof(Graph)) + total", 1196: "WORDS(sizeof(Axis) * g->n)",
        1202: "WORDS(sizeof(size_t) * g->k)", 1208: "WORDS(sizeof(Factor) * g->f)",
    },
    "src/specialists/discrete/s51_decomposition.c": {
        357: "16 * (m->bags + m->factors + m->n + m->incidences) + 4 * m->incidences * audit_log(m->n)",
    },
    "src/specialists/discrete/s93_tree.c": {273: "n * (1 + width * s) + width + m"},
    "src/specialists/discrete/s94_subset.c": {
        49: "in[0]->layout[MESH_VECTOR_LENGTH]", 65: "in[0]->layout[MESH_VECTOR_LENGTH] >> 1",
    },
    "src/specialists/discrete/s95_matroid.c": {
        258: "4 + p.m * (16 * (2 + audit_log(p.m)) + 8 * p.rows * (p.rank + 1))",
    },
    "src/specialists/simulation/s27_response.c": {
        51: "meta->layout[MESH_RESPONSE_CELLS]", 60: "count + WORDS(bytes)",
    },
    "src/specialists/simulation/s29_interaction.c": {
        57: "WORDS(width * count)",
        369: "2 * words * (1 + count - index) + WORDS((count - index) * sizeof(MeshNum))",
        403: "cap * n", 408: "1 + 2 * words", 423: "5 + 2 * words",
        439: "2 * (1 + vector->counts[i])", 562: "2 * WORDS(words * sizeof(uint64_t))",
    },
    "src/specialists/algebra/s87_implicit.c": {
        209: "WORDS(bytes) + 2 * n * (n + 1)", 254: "n + n",
    },
    "src/specialists/discrete/s92_parse.c": {
        318: "WORDS(plan.bytes) + plan.n * plan.n * plan.symbols", 351: "count + count + count",
    },
    "src/specialists/process/s39_statistics.c": {178: "count"},
    "src/specialists/simulation/s100_monte.c": {
        160: "inputs[0]->meta.layout[MESH_VECTOR_LENGTH] + inputs[1]->meta.layout[MESH_VECTOR_LENGTH]",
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


def instrument(text, rules):
    """Observe the work argument only when its expression is evaluated."""
    lines = text.splitlines(keepends=True)
    for number, (name, rate) in sorted(rules.items(), reverse=True):
        if not 1 <= number <= len(lines):
            raise ValueError(f"tariff outside source at line {number}")
        line = lines[number - 1]
        matches = [m for m in CALL.finditer(line) if not name or m[1] == name]
        if len(matches) != 1:
            raise ValueError(f"stale or ambiguous tariff at line {number}: {line}")
        call = matches[0]
        start = line.index(',', call.end()) + 1
        if call[1] == 'GRAPH_STEP':
            start = line.index(',', start) + 1
        # Account for a multiline argument without moving any source positions.
        depth = 1
        for i in range(number - 1, len(lines)):
            for j in range(start if i == number - 1 else 0, len(lines[i])):
                depth += (lines[i][j] == '(') - (lines[i][j] == ')')
                if not depth:
                    break
            if not depth:
                break
        if depth:
            raise ValueError(f"unterminated call on line {number}")
        if name and (i != number - 1 or line[start:j].strip() != rate):
            raise ValueError(f"fixed tariff changed at line {number}, expected {rate}")
        price = rate.replace('WORDS(', 'mesh_audit_words(').replace('audit_log(', 'mesh_audit_log(')
        lines[i] = lines[i][:j] + '))' + lines[i][j:]
        here = lines[number - 1]
        observer = f"mesh_recount_expected({price})"
        context = line[call.end():start - 1].strip()
        if call[1] in {"poly_visit", "dense_visit", "visit", "tensor_step", "tensor_condition_step",
                       "mesh_plan_v2_charge", "rank_work", "legacy_work", "v2_charge"}:
            if not re.fullmatch(r"(?:\w+)(?:->\w+)*", context):
                raise ValueError(f"unexpected context at {number}: {context}")
            guard = f"mesh_api_v2({context})"
            if call[1] == "v2_charge" and rate == "0":
                # Nonempty limb passes already have their own arithmetic hook.
                guard += " && !" + {189: "n->size", 219: "input->limb_count"}[number]
            observer = f"{guard} ? {observer} : (void)0"
        elif call[1] == "mesh_core_facade_charge":
            observer = f"{context} && ({price}) ? {observer} : (void)0"
        lines[number - 1] = here[:start] + f" ({observer}, (" + here[start:]
    return ''.join(lines)


def prepare(destination):
    destination = destination.resolve()
    if ROOT / 'build' not in destination.parents or destination.exists():
        raise ValueError("use a fresh directory below build/")
    rules = {path: {i: (None, rate) for i, rate in entries.items()} for path, entries in VARIABLE.items()}
    for row in (HERE / 'fixed_tariffs.tsv').read_text().splitlines():
        path, line, name, price = row.split('\t')
        if int(line) in rules.setdefault(path, {}):
            raise ValueError(f'duplicate tariff {path}:{line}')
        rules[path][int(line)] = name, str(int(price))
    files = subprocess.check_output(['git', 'ls-files', '-z', '--cached', '--others', '--exclude-standard',
                                     '--', 'Makefile', 'cmake', 'src', 'include', 'benchmarks', 'tests', 'tools'],
                                    cwd=ROOT).decode().split('\0')
    for path in filter(None, files):
        src, dst = ROOT / path, destination / path
        dst.parent.mkdir(parents=True, exist_ok=True)
        if path in rules:
            try:
                result = instrument(src.read_text(), rules.pop(path))
            except ValueError as error:
                raise ValueError(f'{path}: {error}') from error
            dst.write_text(result)
        else:
            shutil.copy2(src, dst)
    if rules:
        raise ValueError(f"missing tariff sources {sorted(rules)}")
    (destination / 'audit.h').write_text(PREAMBLE)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    prepare(parser.parse_args().destination)
