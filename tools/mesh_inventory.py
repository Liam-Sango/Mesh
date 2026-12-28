"""Generate the checked-in C inventories. Ordinary builds do not need Python."""
import argparse
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]

# This is the required membership, independent of the catalogue being checked.
# Development order can skip IDs. The public registry stays in numeric order.
ACTIVE_WAVE = 'B10'
WAVES = {
    'B0': range(1, 51),
    'B1': (51, 52, 53, 54, 55),
    'B2': (56, 57, 58, 59, 60),
    'B3': (61, 62, 63, 65, 91),
    'B4': (71, 66, 67, 64, 72),
    'B5': (74, 69, 70, 68, 75),
    'B6': (78, 76, 77, 79, 80),
    'B7': (73, 83, 81, 82, 85),
    'B8': (86, 88, 89, 90, 99),
    'B9': (92, 93, 94, 95, 100),
    'B10': (84, 96, 97, 87, 98),
}
WAVE_BY_ID = {f'S{n:02d}': wave for wave, numbers in WAVES.items() for n in numbers}

# Role, capability provided, and capabilities required by each expanded specialist.
CAPABILITIES = {
    'S84': ('K,V', 'function.chebyshev@1', ()),
    'S87': ('C', 'calculus.implicit@1', ()),
    'S96': ('C', 'integration.separated@1', ('function.chebyshev@1',)),
    'S97': ('V', 'root.contraction@1', ()),
    'S98': ('K,C', 'ode.taylor@1', ('algebra.jet@1',)),
    'S92': ('K', 'grammar.inside@1', ()),
    'S93': ('K', 'automaton.tree@1', ()),
    'S94': ('K', 'subset.table@1', ()),
    'S95': ('K,C', 'matroid.greedy@1', ()),
    'S100': ('K,C', 'statistical.observable@1', ()),
    'S86': ('C', 'expression.hvp@1', ()),
    'S88': ('V', 'quadratic.optimality@1', ()),
    'S89': ('K', 'linear.lp@1', ()),
    'S90': ('K,C', 'linear.proximal@1', ()),
    'S99': ('C', 'convex.support@1', ('linear.lp@1',)),
    'S73': ('K,C', 'linear.spectrum@1', ()),
    'S81': ('K', 'tensor.rounding@1', ()),
    'S82': ('K', 'linear.hmatrix@1', ()),
    'S83': ('V', 'linear.projection@1', ()),
    'S85': ('C,V', 'linear.reduced@1', ()),
    'S76': ('K', 'polynomial.tree@1', ()),
    'S77': ('K', 'series.truncated@1', ()),
    'S78': ('C', 'signal.integer_convolution@1', ()),
    'S79': ('K', 'algebra.jet@1', ()),
    'S80': ('K', 'field.haar@1', ()),
    'S68': ('K', 'linear.qr@1', ()),
    'S69': ('K,C', 'linear.cg@1', ()),
    'S70': ('K,C', 'linear.gmres@1', ('linear.inverse@1',)),
    'S74': ('V', 'linear.inverse@1', ()),
    'S75': ('C', 'linear.laplacian@1', ('linear.ldlt@1',)),
    'S64': ('K,V', 'linear.blocks@1', ('linear.bareiss@1',)),
    'S66': ('V,K', 'linear.pattern@1', ()),
    'S67': ('K', 'linear.ldlt@1', ('linear.pattern@1',)),
    'S71': ('K', 'linear.bareiss@1', ()),
    'S72': ('C', 'linear.schur@1', ('linear.bareiss@1',)),
    'S61': ('K', 'histogram@1', ()),
    'S62': ('V,C', 'markov.quotient@1', ()),
    'S63': ('C', 'group.action@1', ()),
    'S65': ('K', 'population@1', ()),
    'S91': ('K,C', 'moments.raw@1', ('population@1',)),
    'S51': ('V', 'inference.tree@1', ()),
    'S52': ('C', 'inference.messages@1', ('inference.tree@1',)),
    'S53': ('C', 'inference.condition@1', ('inference.tree@1', 'inference.messages@1')),
    'S54': ('K', 'inference.statistics@1', ('inference.tree@1', 'inference.messages@1')),
    'S55': ('C', 'inference.topk@1', ('inference.tree@1',)),
    'S56': ('K', 'circuit@1', ()),
    'S57': ('C', 'frontier.compile@1', ('circuit@1',)),
    'S58': ('K', 'set.zdd@1', ()),
    'S59': ('C', 'circuit.sampler@1', ('circuit@1',)),
    'S60': ('K', 'function.add@1', ()),
}
PRIMARY_INPUTS = {
    'S84': 'vector.number@1',
    'S87': 'vector.number@1',
    'S96': 'vector.number@1',
    'S97': 'vector.number@1',
    'S98': 'vector.number@1',
    'S92': 'vector.number@1',
    'S93': 'vector.number@1',
    'S94': 'vector.number@1',
    'S95': 'vector.number@1',
    'S100': 'vector.number@1',
    'S86': 'expression.dag@1',
    'S88': 'vector.number@1',
    'S89': 'vector.number@1',
    'S90': 'vector.number@1',
    'S99': 'vector.number@1',
    'S73': 'vector.number@1',
    'S81': 'function.tt@1',
    'S82': 'vector.number@1',
    'S83': 'vector.number@1',
    'S85': 'linear.csr@1',
    'S76': 'vector.number@1',
    'S77': 'vector.number@1',
    'S78': 'vector.number@1',
    'S79': 'vector.number@1',
    'S80': 'vector.number@1',
    'S68': 'linear.csr@1',
    'S69': 'linear.csr@1',
    'S70': 'linear.inverse@1',
    'S74': 'linear.inverse@1',
    'S75': 'linear.laplacian@1',
    'S64': 'linear.blocks@1',
    'S66': 'linear.csr@1',
    'S67': 'linear.csr@1',
    'S71': 'linear.bareiss@1',
    'S72': 'linear.schur@1',
    'S61': 'histogram@1',
    'S62': 'markov.partition@1',
    'S63': 'group.action@1',
    'S65': 'population@1',
    'S91': 'moments.raw@1',
    'S51': 'inference.input@1',
    'S52': 'inference.tree@1',
    'S53': 'inference.tree@1',
    'S54': 'inference.messages@1',
    'S55': 'inference.tree@1',
    'S56': 'circuit@1',
    'S57': 'frontier@1',
    'S58': 'set.zdd@1',
    'S59': 'circuit@1',
    'S60': 'function.add@1',
}


def reference_inputs(ident):
    """Ordered import selectors for the primary example."""
    if ident == "S87":
        return ("vector.number@1",) * 3
    if ident in {"S84", "S96", "S97", "S98"}:
        return ("vector.number@1",) * 2
    if ident == "S86":
        return ("expression.dag@1", "vector.number@1", "vector.number@1")
    if ident in {"S88", "S89", "S90", "S99", "S92", "S93", "S95", "S100"}:
        return ("vector.number@1",) * 2
    if ident == "S81":
        return ("function.tt@1", "scalar.rational@1")
    if ident == "S85":
        return ("linear.csr@1",) * 3
    if ident == "S68":
        return ("linear.csr@1", "linear.qr_schedule@1")
    if ident == "S74":
        return ("linear.inverse@1", "vector.number@1", "vector.number@1")
    if ident in {"S64", "S69", "S70", "S71", "S72", "S75", "S78", "S83"}:
        return (PRIMARY_INPUTS[ident], "vector.number@1")
    if ident == "S91":
        return ("moments.raw@1", "moments.transfer@1")
    return (PRIMARY_INPUTS[ident],)


def required_ids(wave):
    numbers = []
    for name, batch in WAVES.items():
        numbers.extend(batch)
        if name == wave:
            return [f'S{n:02d}' for n in sorted(numbers)]
    raise ValueError(f'Unknown wave {wave}')


def versioned_names(entry, field):
    names = entry.get(field)
    if (not isinstance(names, list) or (field != 'dependencies' and not names)
            or any(not isinstance(name, str) or not re.fullmatch(
                r'[a-z][a-z0-9_.-]*@[1-9][0-9]*', name) for name in names)
            or len(names) != len(set(names))):
        raise ValueError(f'Invalid versioned {field} for {entry["id"]}')
    return set(names)


def validate_capabilities(entries):
    providers, dependencies = {}, {}
    for entry in entries:
        ident = entry['id']
        wave = WAVE_BY_ID[ident]
        if wave == 'B0':
            continue
        if entry.get('wave') != wave:
            raise ValueError(f'{ident} belongs to {wave}')
        if not isinstance(entry.get('role'), str):
            raise ValueError(f'Missing role for {ident}')
        roles = entry['role'].split(',')
        if set(roles) - {'K', 'C', 'V'} or len(set(roles)) != len(roles):
            raise ValueError(f'Invalid role for {ident}')
        if entry.get('guarantee') not in ('exact', 'enclosed', 'ieee64'):
            raise ValueError(f'Invalid guarantee for {ident}')
        inputs = versioned_names(entry, 'inputs')
        capabilities = versioned_names(entry, 'capabilities')
        dependencies[ident] = versioned_names(entry, 'dependencies')
        for capability in capabilities:
            if capability in providers:
                raise ValueError(f'Duplicate provider for {capability}')
            providers[capability] = ident
        if ident in CAPABILITIES:
            role, capability, _ = CAPABILITIES[ident]
            if (roles != role.split(',') or capabilities != {capability}
                    or inputs != set(reference_inputs(ident)) or entry['guarantee'] != 'exact'):
                raise ValueError(f'Incorrect specialist contract for {ident}')

    # Resolve by exact version, independently of numeric order. A provider
    # might appear later than its consumer in the public catalogue.
    visited, active = set(), set()

    def visit(ident):
        if ident in active:
            raise ValueError(f'Cyclic capability dependency at {ident}')
        if ident in visited:
            return
        active.add(ident)
        for dependency in dependencies[ident]:
            if dependency not in providers:
                raise ValueError(f'{ident} requires unavailable capability {dependency}')
            owner = providers[dependency]
            if int(WAVE_BY_ID[owner][1:]) > int(WAVE_BY_ID[ident][1:]):
                raise ValueError(f'{ident} cannot depend on later wave provider {owner}')
            visit(owner)
        active.remove(ident)
        visited.add(ident)

    for ident in dependencies:
        visit(ident)
    for ident, (_, _, expected) in CAPABILITIES.items():
        if ident in dependencies and dependencies[ident] != set(expected):
            raise ValueError(f'Incorrect specialist dependencies for {ident}')


def catalogue_entries():
    entries = json.loads((ROOT / 'tools/specialists.json').read_text(encoding='utf-8'))
    validate(entries)
    # The published corpus gives each specialist its own entry point.
    fixtures = {}
    for entry in entries:
        fixture, ident = entry['fixture'], entry['id']
        if fixture in fixtures:
            raise ValueError(f'{ident} and {fixtures[fixture]} share reference fixture {fixture}')
        fixtures[fixture] = ident
    return entries


def validate(entries, wave=ACTIVE_WAVE):
    if [entry['id'] for entry in entries] != required_ids(wave):
        raise ValueError(f'Expected the exact {wave} specialist inventory in numeric registry order')
    validate_capabilities(entries)
    slugs = set()
    for entry in entries:
        ident = entry['id']
        operations = entry.get('operations')
        if not isinstance(operations, list) or not operations:
            raise ValueError(f'Missing observation contract for {ident}')
        requests = [op['request'] for op in operations if isinstance(op, dict)
                    and isinstance(op.get('contract'), str) and op['contract'].strip()
                    and isinstance(op.get('request'), str) and re.fullmatch(r'[a-z0-9_.]+', op['request'])]
        if len(set(requests)) != len(operations):
            raise ValueError(f'Missing or duplicate observation contract for {ident}')
        slug = entry['slug']
        if not re.fullmatch(r'[a-z0-9-]+', slug) or slug in slugs:
            raise ValueError(f'Invalid or duplicate slug for {ident}')
        slugs.add(slug)
        if not re.fullmatch(rf'\w+/{ident.lower()}_\w+\.c', entry['kernel'], re.ASCII):
            raise ValueError(f'Invalid kernel for {ident}')
        if not re.fullmatch(r'(unit|integration|regression|specialists|resources)/\w+_test\.c',
                            entry['test'], re.ASCII):
            raise ValueError(f'Invalid test for {ident}')
        for key in ('fixture', 'benchmark'):
            if not re.fullmatch(r'[A-Za-z_]\w*', entry[key], re.ASCII):
                raise ValueError(f'Invalid {key} for {ident}')
        sweep = entry['sweep']
        sizes, limits = sweep['sizes'], sweep['limits']
        if (not re.fullmatch(r'[a-z_][a-z0-9_]*', sweep['scale'])
                or not isinstance(sizes, list) or len(sizes) < 2
                or any(type(n) is not int or n <= 0 for n in sizes) or len(set(sizes)) != len(sizes)
                or not isinstance(limits, list) or 'work' not in limits
                or len(set(limits)) != len(limits) or set(limits) - {'work', 'bytes', 'output'}):
            raise ValueError(f'Invalid benchmark sweep for {ident}')
        if 'encodings' in sweep:
            names = sweep['encodings']
            if (not isinstance(names, list) or not names or any(not isinstance(v, str) or not v for v in names)
                    or len(set(names)) != len(names)):
                raise ValueError(f'Invalid encodings for {ident}')
        if 'infeasible_seeds' in sweep:
            seeds = sweep['infeasible_seeds']
            if (not isinstance(seeds, list) or len(seeds) != len(sizes)
                    or any(type(n) is not int or n <= 0 for n in seeds)):
                raise ValueError(f'Invalid infeasible seeds for {ident}')
        # Variant selectors must fit even the minimum C11 size_t range.
        if type(entry['variant']) is not int or not 0 <= entry['variant'] <= 65535:
            raise ValueError(f'Invalid variant for {ident}')


def generated_files(entries, cases):
    if {e['id'] for e in entries} != set(cases):
        raise ValueError('Each specialist requires exactly one manual example')
    banner = '/* Generated by tools/mesh_inventory.py from tools/specialists.json and reference pins. */'
    registry = [banner, 'static const char *const specialist_ids[] = {']
    tests, benchmarks = [banner], [banner]
    for entry in entries:
        ident = entry['id']
        pin = cases[ident]['pin']
        if not re.fullmatch(rf'{ident}\.[A-Za-z0-9_.-]+\.v1', pin):
            raise ValueError(f'Invalid owner or version for {ident} reference pin {pin}')
        if ident in CAPABILITIES:
            selectors = tuple(selector for _, _, selector in cases[ident]["operands"])
            if selectors != reference_inputs(ident):
                raise ValueError(f'Incorrect typed inputs for {ident}')
        registry.append(f'    "{ident}",')
        tests.append(f'CASE("{ident}", "{pin}", {entry["fixture"]})')
        benchmarks.append(f'BENCHMARK("{ident}", "{entry["slug"]}", {entry["benchmark"]}, {entry["variant"]})')
    registry.append('};')
    return {ROOT / path: '\n'.join(lines) + '\n' for path, lines in [
        ('include/internal/registry/specialists.h', registry),
        ('tests/fixtures/specialists.def', tests),
        ('benchmarks/specialists.def', benchmarks),
    ]}


def synchronize(check):
    from mesh_registry_docs import REFERENCE_CASES
    for path, content in generated_files(catalogue_entries(), REFERENCE_CASES).items():
        if path.is_file() and path.read_text(encoding='utf-8') == content:
            continue
        if check:
            raise ValueError(f'Stale {path.relative_to(ROOT)}. Run python3 tools/mesh_inventory.py')
        path.write_text(content, encoding='utf-8')
        print('Wrote', path.relative_to(ROOT))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    synchronize(parser.parse_args().check)
