"""Build the cross-linked Markdown reference using the checked registry and public headers."""
from collections import defaultdict
from pathlib import Path
import json
import re

ROOT = Path(__file__).resolve().parents[1]


def manual_entries():
    return json.loads((ROOT / 'tools/manual_specialists.json').read_text(encoding='utf-8'))


def text(lines):
    return '\n'.join(lines).rstrip() + '\n'


def table(columns):
    return ['| ' + ' | '.join(columns) + ' |', '|' + ' --- |' * len(columns)]


def cell(value):
    return value.replace('|', r'\|').replace('\n', ' ')


def row(*values):
    return '| ' + ' | '.join(cell(value) for value in values) + ' |'


def registry_pages(entries, registry, schemas, cases, reference_sections):
    from mesh_manual_evidence import evidence

    from mesh_examples import catalogue

    _, clients = catalogue()
    details = manual_entries()
    results = json.loads((ROOT / 'tools/manual_results.json').read_text(encoding='utf-8'))
    if set(results) != set(schemas) or not all(results.values()):
        raise ValueError('Every registered route needs checked result examples')
    prepared = evidence(results)
    pages = {'reference/formats/imports.md': import_index(cases)}
    if set(details) != set(cases):
        raise ValueError('Manual must explain each specialist')
    files = {entry['id']: entry['kernel'] for entry in entries}
    operations, producers, consumers = defaultdict(list), defaultdict(list), defaultdict(list)
    for ident, routes in registry.items():
        for line in routes:
            signature, encoded = line.split(' contract=', 1)
            owner, pin, op, inputs, arrow, output, precision, state, *reason = signature.split()
            if reason:
                state += ' (' + ' '.join(reason) + ')'
            if owner != ident or arrow != '->' or not re.fullmatch(r'[a-z0-9_.]+', op):
                raise ValueError(signature)
            operations[op].append((ident, pin, inputs, output, precision, state, json.loads(encoded)))
            # Only advertised and actually observed formats are edges. Do not
            # infer closure over every possible arithmetic domain.
            for fmt in {output} | {case[1] for case in results[pin] + prepared[pin]}:
                producers[fmt].append((ident, op))
            for position, fmt in enumerate(inputs.split(','), 1):
                consumers[fmt].append((ident, op, position))

    def family(ident, prefix=''):
        if ident == 'core':
            return 'Core vectors'
        return f'[{ident}]({prefix}specialists/{ident}.md)'

    def op_link(op, prefix=''):
        return f'[`{op}`]({prefix}reference/operations/{op}.md)'

    def workflow_links(ident, paragraph):
        def link(match):
            owner, op = match.groups()
            pins = [pin for route_owner, pin, *_ in operations[op]
                    if route_owner == (owner or ident)]
            if not pins:
                raise ValueError(f'{ident} workflow refers to an unregistered operation {match[0]}')
            anchor = f'#{pins[0].lower().replace(".", "")}' if len(pins) == 1 else ''
            label = f'`{op}`'
            if owner and owner != ident:
                label = f'{"Core" if owner == "core" else owner} {label}'
            return f'[{label}](../reference/operations/{op}.md{anchor})'

        return re.sub(r'\[\[(?:(S\d+|core):)?([a-z0-9_.]+)\]\]', link, paragraph)

    op_index = ['# Operations', '', 'Choose a request by its mathematical action. Each entry lists the accepted input order, output, required and optional attributes, registered guarantee and implementation IDs. A successful format match still requires valid metadata, precision and budget.', '',
                '[Calling an operation](../../guides/calling-operations.md) · [Format connections](../formats/index.md) · [Conversions and fusions](../conversions.md)', '',
                *table(['Request', 'Specialists', 'Implementations'])]
    shared = sum(case in prepared[k] for k, examples in results.items() for case in examples)
    op_index[2:2] = [
        f'{len(operations)} requests cover {len(results)} implementations. '
        f'Of {sum(map(len, results.values()))} independent test signatures and '
        f'{sum(map(len, prepared.values()))} prepared benchmark signatures, {shared} occur in both. '
        'Each signature records the implementation, ordered operand domains, result format, domain and guarantee. '
        '[How to interpret the evidence](../../guides/extracting-results.md#read-an-operation-table)', '']
    for op, routes in sorted(operations.items()):
        owners = ', '.join(family(i, '../../') for i in dict.fromkeys(r[0] for r in routes))
        op_index.append(row(f'[`{op}`]({op}.md)', owners, str(len(routes))))
        page = [f'# {op}', '', '[Operations](index.md) · [Attribute types](../../guides/calling-operations.md) · [Precision](../../guides/precision.md)', '',
                'Pass operands in the order shown. Availability and nominal outputs come from the build registry. Tables show [tested examples](../../guides/extracting-results.md#read-an-operation-table), not every supported input. Inspect the actual result with `mesh_value_describe`.', '']
        for ident, pin, inputs, output, precision, state, contract in routes:
            ordered = ', '.join(f'`{fmt}`' for fmt in inputs.split(','))
            page.extend([f'## {pin}', '', f'{family(ident, "../../")} · registry default {precision} · {state.partition("=")[2]}', '',
                         contract.replace('[', r'\[').replace(']', r'\]').replace('*', r'\*'), '', f'**Inputs in order**  {ordered}', '',
                         f'**Nominal output**  `{output}`', '', '**Attributes**  ' + schemas[pin].describe(), ''])
            page.extend(table(['Operand domains in order', 'Observed format', 'Result domain', 'Guarantee', 'Evidence']))
            for case in results[pin] + [item for item in prepared[pin] if item not in results[pin]]:
                operands, fmt, domain, guarantee = case
                label = 'Both' if case in results[pin] and case in prepared[pin] else (
                    'Test' if case in results[pin] else 'Benchmark')
                page.append(row(operands, f'`{fmt}`', domain, guarantee, label))
            page.append('')
        pages[f'reference/operations/{op}.md'] = text(page)
    pages['reference/operations/index.md'] = text(op_index)
    formats = ['# Format compatibility matrix', '', '[Typed imports](imports.md) · [Operation directory](../operations/index.md)', '',
               'Find the output format of one operation in the first column. The last column lists requests that accept it directly and the operand position, counted from one. Follow the request to check its other operands and attributes. These are candidate edges. Domain, axes, rank, policy, bounds and runtime guards can still rule them out.', '',
               'An empty producer column can indicate a typed import. An empty consumer column can indicate a terminal result. Producers include nominal formats and those observed in independent tests or prepared benchmarks. The S31 placeholder `scalar.by-domain` is a registry label. Open the operation for tested results and check the returned handle before connecting it. Typed import selectors can differ from stored formats. For additional paths see [conversions](../conversions.md) and [composition](../../guides/combining-specialists.md).', '',
               *table(['Stored or nominal format', 'Nominal or tested producer', 'Accepted by · position'])]
    def family_order(ident):
        return int(ident[1:]) if ident != 'core' else float('inf')

    def route_order(route):
        return family_order(route[0]), route[1:]

    for fmt in sorted(producers.keys() | consumers.keys()):
        left = ', '.join(f'{i} {op_link(op, "../../")}' for i, op in sorted(set(producers[fmt]), key=route_order))
        right = ', '.join(f'{i} {op_link(op, "../../")} ({pos})' for i, op, pos in sorted(set(consumers[fmt]), key=route_order))
        formats.append(row(f'`{fmt}`', left or '—', right or '—'))
    pages['reference/formats/index.md'] = text(formats)
    index = ['# Choose a specialist', '', 'Start with the structure you have and the result you need. The ID also selects a corpus test and a benchmark. For ordinary calls use the [operation name](../reference/operations/index.md). Check [compatibility](../reference/formats/index.md) before connecting two operations.', '']
    coverage = ['# Implementation and test map', '', 'Paths are relative to `src/specialists/` and `tests/`. Each test is a starting point. The complete [verification guide](testing.md) also covers fixtures and replay checks.', '', *table(['ID', 'Kernel', 'Representative test'])]
    groups = defaultdict(list)
    for entry in entries:
        ident = entry['id']
        item = details[ident]
        groups[entry['package']].append(row(item['task'], f'[{item["title"]}]({ident}.md)', ident))
        coverage.append(row(f'[{ident}](../specialists/{ident}.md)', f'`{files[ident]}`', f'`{entry["test"]}`'))
        case = cases[ident]
        ref = reference_sections(ident, case)
        math = 'legacy.md' if int(ident[1:]) < 8 else case['math']
        notes = (ROOT / 'docs/mathematics' / math).read_text(encoding='utf-8')
        heading = next(line[3:] for line in notes.splitlines() if line.startswith('## ') and re.search(rf'\b{ident}\b', line))
        math += '#' + re.sub(r'[^\w\- ]', '', heading.lower()).replace(' ', '-')
        ref = [s.replace('mathematics/' + case['math'], '../mathematics/' + math).replace('### ', '## ', 1)
               if s.startswith(('### ', '[Mathematical')) else s for s in ref]
        ref[0] = '## Inputs for the example'
        ref.insert(1, '\nSee [all typed import selectors](../reference/formats/imports.md) for alternative descriptors and stored formats.')
        example_policy = 'enclosed' if case.get('enclosed_default') else 'exact'
        page = [f'# {item["title"]} · {ident}', '', '[Specialists](index.md) · [Representation guide](../guides/choosing-representations.md) · [Status codes](../reference/errors.md)', '',
                f'**Package**  {entry["package"].capitalize()} · **Default example policy**  {example_policy} · **Corpus pin**  `{case["pin"]}`', '']
        page += ['## When to use it', '', item['task'] + '. ' + item['tradeoff'], '',
                 entry['semantics'], '', '**Domains**  ' + entry['coefficient_domains'], '',
                 '## Prepare and budget', '', item['prepare'], '', entry['resource_bound'], '', entry['guard'], '',
                 '[Resource budgets](../guides/resource-budgets.md) · [Work policies](../guides/work-accounting.md) · [Interpreting costs](../concepts/computational-complexity.md)', '',
                 '## Operations', '', 'Open a request for its attributes and precise contract. Inputs are ordered. Observed results come from independent tests and prepared benchmarks. Check `mesh_value_describe` before decoding. [How to read results](../guides/extracting-results.md#read-an-operation-table)', '',
                 *table(['Request', 'Inputs', 'Registry default', 'Observed results', 'Implementation'])]
        for line in registry[ident]:
            _, pin, op, inputs, _, out, precision, *_ = line.split()
            tested = sorted({(fmt, guarantee) for _, fmt, _, guarantee in results[pin] + prepared[pin]})
            observed = ', '.join(f'`{fmt}` {guarantee}' for fmt, guarantee in tested)
            page.append(row(op_link(op, '../'), ', '.join(f'`{v}`' for v in inputs.split(',')),
                            f'`{out}` {precision}', observed, f'`{pin}`'))
        page += ['', '## Use the result', '', workflow_links(ident, item['workflow']), '',
                 '[Result accessors and export](../guides/extracting-results.md) · [Format compatibility](../reference/formats/index.md)', '',
                 '### Runnable C examples', '',
                 *(f'- [{title}](../../examples/{path})' for path, title in clients[ident]),
                 '', '[Build instructions](../../examples/README.md) · [All calculations](../tutorials/examples.md)', '',
                 *ref, '## Verify and measure', '', entry['acceptance_oracle'], '',
                 '**Boundary check**  ' + item['boundary_check'], '',
                 f'- `make -j1 corpus SPECIALIST={ident}` checks the shared mathematical fixture.',
                 f'- `make -j1 test-specialist SPECIALIST={ident}` runs the specialist test selection.',
                 f'- `make -j1 benchmark-quick SPECIALIST={ident}` runs the quick family comparison.',
                 f'- `make -j1 benchmark-registrations SPECIALIST={ident} OPERATION={case["pin"]}` measures the example pin on prepared inputs. Omit `OPERATION` to measure all registrations in this family.', '',
                 '[Choose a measurement](../performance/index.md) · [Run benchmarks](../performance/benchmarking.md) · [Interpret resource limits](../performance/resource-measurement.md)', '',
                 f'The source checkout has `src/specialists/{files[ident]}` and `tests/{entry["test"]}`. '
                 'See the [implementation map](../development/coverage.md) for related kernels.']
        if 'role' in entry:
            roles = {'V': 'verification', 'K': 'kernel', 'C': 'composition'}
            role = ' and '.join(roles[key] for key in entry['role'].split(','))
            provided = ', '.join(f'`{name}`' for name in entry['capabilities'])
            required = ', '.join(f'`{name}`' for name in entry['dependencies']) or 'none'
            page += ['', '## Build catalogue', '', f'**Role**  {role} · **Catalogue guarantee**  {entry["guarantee"]}', '',
                     f'**Provided capabilities**  {provided} · **Required capabilities**  {required}', '',
                     'Capabilities describe the library build. The operation table shows the caller-facing operands.']
        pages[f'specialists/{ident}.md'] = text(page)
    for group, rows in sorted(groups.items()):
        index += ['## ' + group.capitalize(), '', *table(['Task', 'Specialist', 'ID']), *rows, '']
    pages['specialists/index.md'] = text(index)
    pages['development/coverage.md'] = text(coverage)
    return pages


def header_declarations():
    """Yield parsed public headers for the manual and the functional inventory."""
    for path in sorted((ROOT / 'include/mesh').rglob('*.h')):
        source = path.read_text(encoding='utf-8')
        name = path.relative_to(ROOT / 'include').as_posix()
        declarations = []
        notes = {}
        macros = re.findall(r'^#define (MESH_\w+)\s+([^\n]+)$', source, re.M)
        for symbol, value in macros:
            if symbol != 'MESH_PUBLIC' and not symbol.endswith('_H'):
                declarations.append((symbol, f'#define {symbol} {value}'))
        # Stop at the outer semicolon, preserving nested records and comments.
        for match in re.finditer(r'^typedef\s+', source, re.M):
            level = 0
            for token in re.finditer(r'/\*.*?\*/|//[^\n]*|[{};]', source[match.start():], re.S):
                if token[0] == '{':
                    level += 1
                elif token[0] == '}':
                    level -= 1
                elif token[0] == ';' and not level:
                    decl = source[match.start():match.start() + token.end()]
                    symbol = re.search(r'(Mesh\w+)\s*;$', decl) or re.search(r'\(\*(Mesh\w+)\)', decl)
                    if not symbol:
                        raise ValueError(f'Unrecognized declaration in {path}: {decl}')
                    preceding = source[:match.start()].rstrip()
                    if preceding.endswith('*/'):
                        note = preceding[preceding.rfind('/*') + 2:-2]
                        notes[symbol[1]] = '\n'.join(re.sub(r'^\s*\* ?', '', line) for line in note.splitlines()).strip()
                    declarations.append((symbol[1], decl))
                    break
            else:
                raise ValueError(f'Unterminated declaration in {path}')
        definitions = dict(re.findall(r'^struct (Mesh\w+) (\{.*?^\};)', source, re.M | re.S))
        yield name, declarations, notes, definitions


def type_pages():
    pages = {}
    index = ['# Types and constants', '', 'Declarations come from the public headers. See [configuration fields](configuration.md), [ownership](../../guides/memory-management.md) and [typed imports](../../guides/importing-data.md) for usage. Keep pointers valid during a call and use the matching version of each descriptor.', '']
    for name, declarations, notes, definitions in header_declarations():
        if not declarations:
            continue
        slug = name[5:-2].replace('/', '-') + '.md'
        lines = [f'# {name}', '', '[Types and constants](index.md) · [Public API](../api/index.md)', '']
        index += [f'## [{name}]({slug})', '',
                  ' · '.join(f'[{key}]({slug}#{key.lower()})' for key, _ in declarations), '']
        # Callback descriptors are forward-declared so their signatures can
        # refer to their own types. Keep truly opaque handles opaque.
        for key, decl in declarations:
            if key in definitions:
                decl += f'\n\nstruct {key} {definitions[key]}'
            lines += [f'## {key}', '']
            if key in notes:
                lines.extend([notes[key], ''])
            lines.extend(['```c', decl, '```', ''])
        pages['types/' + slug] = text(lines)
    pages['types/index.md'] = text(index)
    return pages


def import_descriptors(cases):
    """Share typed selector alternatives with the functional input inventory."""
    from mesh_registration_checks import ADDITIONAL_IMPORT_SELECTORS
    typed = {selector: name for case in cases.values() for _, name, selector in case['operands']}
    extra = {selector: name for case in cases.values() for name, selector in case.get('related_inputs', ())}
    extra.update({
        'automata.weighted@1/numeric-input': 'MeshWeightedAutomatonInput',
        'distribution.bernoulli_pgf@1/interval-input': 'MeshBernoulliIntervalPgfInput',
        'distribution.markov@1/enclosed-input': 'MeshMarkovRationalInput',
        'factor.graph@1/observable-input': 'MeshFactorGraphInput',
        'function.cp@1/i64-input': 'MeshCpI64Input',
        'function.dense_constant_certified@1': 'MeshCertifiedConstantI64Input',
        'function.dense_product_certified@1': 'MeshCertifiedProductI64Input',
        'geometry.affine3_instances@1': 'MeshAffine3InstancesInput',
        'graph.dag@1': 'MeshDagInput',
        'linear.csc@1': 'MeshCscInput',
        'linear.dense_diagonal_certified@1': 'MeshCertifiedDiagonalI64Input',
        'map.modular_affine@1': 'MeshModularAffineInput',
        'scalar.i64@1': 'int64_t',
        'scalar.interval@1': 'MeshInterval',
        'sequence.linear_recurrence@1/modular-input': 'MeshModularRecurrenceInput',
        'stats.weighted_summary@1/numeric-input': 'MeshNumericStatsInput',
        'system.woodbury@1/enclosed-input': 'MeshWoodburyInput',
        'vector.u64@1': 'MeshU64VectorInput',
    })
    for domain in ('bigint', 'bool', 'gf2', 'minplus', 'natural'):
        extra[f'scalar.{domain}@1'] = 'MeshNumberInput'
    if set(extra) != ADDITIONAL_IMPORT_SELECTORS:
        raise ValueError(f'Check import selectors: {set(extra) ^ ADDITIONAL_IMPORT_SELECTORS}')
    typed.update(extra)
    variants = {'function.cp@1': 'MeshCpI64Input', 'function.cp_tropical@1': 'MeshTropicalI64Input',
                'field.cp_or_tt@1': 'MeshStructuredVectorFieldInput',
                'function.grouped_product@1': 'MeshGroupedProductI64Input',
                'linear.kronecker_sum@1': 'MeshKroneckerI64Input', 'linear.mpo@1': 'MeshMpoI64Input',
                'function.tt@1': 'MeshTtI64Input', 'sequence.linear_recurrence@1': 'MeshRecurrenceInput'}
    if variants.keys() - typed.keys():
        raise ValueError('Unrecognized selector in import descriptor alternatives')
    return {key: [name, variants[key]] if key in variants else [name] for key, name in typed.items()}


def import_index(cases):
    from mesh_registration_checks import CANONICAL_IMPORT_FORMATS
    typed = import_descriptors(cases)
    types = {key: path for path, data in type_pages().items()
             for key in re.findall(r'^## (Mesh\w+)$', data, re.M)}
    lines = ['# Typed import selectors', '',
             f'The registration suite exercises {len(typed)} selectors. Use the literal selector in the first column with `mesh_value_import`. Pass a pointer to one descriptor and its exact `sizeof`. Follow the type link for the declaration. Different selectors can produce the same stored format.', '',
             'The certified dense imports check the supplied structure against explicit entries. Include that scan when measuring setup. The enclosed Markov and Woodbury selectors take exact rational descriptions even though the resulting computation uses enclosures.', '',
             'For integer CP use the explicit `function.cp@1/i64-input` selector. Tropical `MeshCpInput` requires `MESH_DOMAIN_MINPLUS`. The plain field selector recognizes the vector descriptor by size only when the two C layouts have distinct sizes. For portable code use `field.cp_or_tt@1/vector-input` for a vector field.', '',
             'For [factor inference](../../mathematics/inference.md), the same `MeshInferenceInput` '
             'descriptor can produce three different handles. Tree import includes validation. '
             'Messages import includes validation and preparation. Import the model once and retain '
             'a checked tree or prepared messages for repeated calls.', '',
             '[Import walkthrough](../../guides/importing-data.md) · [Format compatibility](index.md)', '',
             *table(['Selector', 'C input', 'Stored format'])]
    for selector, names in sorted(typed.items()):
        links = [f'[{n}](../{types[n]}#{n.lower()})' if n != 'int64_t' else '`int64_t`' for n in names]
        stored = CANONICAL_IMPORT_FORMATS.get(selector, selector.split('/')[0])
        lines.append(row(f'`{selector}`', ' or '.join(links), f'`{stored}`'))
    return text(lines)
