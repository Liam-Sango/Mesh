#!/usr/bin/env python3
"""Generate the offline C API reference and require a contract for each public symbol."""
import argparse
from html.parser import HTMLParser
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parent.parent

SECTIONS = {
    'facade': ('Main API', 'A successful handle producer transfers ownership to the caller. Failed output writes leave the caller’s destination unchanged. Invalid required arguments or context mismatches return `MESH_INVALID` unless a stronger documented status applies. Resource admissions can return `MESH_BUDGET` or `MESH_NOMEM`. A context is used serially.'),
    'extensions': ('Extensions', 'Format and operation registrations are local to a context. Metadata views, probe writers, and kernel scopes are callback-local borrows. Use the registration functions for the context’s work model. A failed output write leaves the caller’s destination unchanged.'),
    'adapters': ('Standard adapters', 'Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.'),
    'legacy-core': ('Legacy core', 'A code belongs to its execution. Code producers transfer one owned reference on success, and code outputs remain unchanged on failure. Codec callbacks report `MeshStatus`. Admitted work stays charged. Declared resource limits cover both the reported resident data and tracked allocations.'),
    'legacy-families': ('Legacy family descriptors', 'Family, encoder, operation, and decoder descriptors are static borrowed objects. Pass their addresses to the legacy core API. On success, encode and apply return owned codes and decode writes to caller storage. Family calculations with enclosed results require binary64 round-to-nearest with gradual underflow. Incompatible environments return `MESH_STATUS_UNSUPPORTED_ENVIRONMENT`, and finite arithmetic overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`.'),
}

STATUS = {
    'MESH_OK': 'The requested operation succeeded. Follow the producing function’s output ownership contract.',
    'MESH_INVALID': 'An argument, descriptor, attribute, context, shape, or operation-specific data guard failed. Check the typed header and diagnostic.',
    'MESH_UNSUPPORTED': 'The selector, domain, operation variant, or requested API is unsupported. Registry descriptions use this status for unknown IDs. The v1 extension registration functions return it on a v2 context.',
    'MESH_NO_ROUTE': 'The planner found no eligible route within the permitted search. Inspect the diagnostic for format mismatch, a missing registration, or `search_limit`.',
    'MESH_BUDGET': 'A checked work, live-byte, output, coefficient, rank, term, or other resource bound exceeded the available allowance. Conservative admission can refuse before executing a kernel.',
    'MESH_RANGE': 'A checked extent, arithmetic result, index, or numeric conversion falls outside the supported range. Use the format-specific contract to identify the limit.',
    'MESH_GUARANTEE': 'The requested precision, interval tolerance, or a proof obligation such as a certified nonzero pivot could not be met.',
    'MESH_NOMEM': 'The allocator could not supply storage. Tracked budget admission and allocator success are separate checks.',
    'MESH_STALE_PLAN': 'The registry generation, input signature or identity, or an intermediate result envelope no longer matches the compiled plan. Recompile with representative inputs from the same context.',
    'MESH_BUFFER_SMALL': 'Check the output capacity against `mesh_plan_output_count(plan)` first. A plan with enough slots can still propagate this status from an S59 `circuit.sample` node. For that route or `mesh_sampler_draw`, replay the full bit prefix and append independent fair bits to continue the same draw.',
    'MESH_INTERNAL': 'An internal kernel or library invariant failed. A v2 reservation or callback overrun can report `broken_proof`. Preserve the failing phase, status and diagnostic when reporting it.',
}

# Application-facing details verified at the entry points and shared return sites.
CONTRACT_NOTES = {
    'mesh_context_create': (
        'Selects `mesh.work.v1`. Release this context only after releasing its values, graphs, plans, and blobs.'
    ),
    'mesh_context_create_v2': (
        'Use `MESH_CONTEXT_CONFIG_V2_VERSION`, `MESH_WORK_MODEL_V2`, and an explicit `work_limit` in units of the '
        'selected tariff. The limit replaces `config.budget.work_units`. Successful creation uses some work. '
        'Creation can return `MESH_INVALID`, `MESH_BUDGET`, or `MESH_NOMEM`. See [work accounting]'
        '(../../guides/work-accounting.md).'
    ),
    'mesh_context_work_diagnostic_v2': (
        'Read this allocation-free snapshot immediately after the call of interest. It reports the diagnostic '
        'status in `code` and the schema version in `version`. `requested` and `remaining` are measured in '
        'units of `resource`. Consult [diagnostic fields](../types/configuration.md#meshworkdiagnosticv2).'
    ),
    'mesh_value_export': (
        'Provide an empty `MeshBlob` such as `{0}`. A successful export charges `blob.size` bytes. '
        'A trailing zero on a text export occupies storage outside that count.'
    ),
    'mesh_plan_compile': (
        'Both v1 and guaranteed v2 check available work after planning. Incremental v2 can compile a plan that '
        'later runs out of work. Compilation holds no execution reservation across calls.'
    ),
    'mesh_plan_run': (
        'Provide a nonnull result array with at least `mesh_plan_output_count(plan)` slots. The existing '
        'contents of these slots are the caller’s responsibility. A null or foreign-context input handle '
        'found during signature validation returns `MESH_STALE_PLAN`. A failed incremental run releases its '
        'unused reservation capacity and keeps the work already spent.'
    ),
    'mesh_plan_explain': (
        'Use an empty `MeshBlob`. An explanation can consume work, live storage, and output allowance. Capture '
        'it before a deliberate work-exhaustion test or in a fresh representative context.'
    ),
    'mesh_sampler_draw': (
        'On success release the returned vector with `mesh_value_release`. The bit callback must write 0 or '
        '1 on `MESH_OK`. Other callback statuses stop the draw and propagate. Before the first read, v1 '
        'prepays the draw bound and both v2 policies reserve it. The `circuit.sample` operation '
        'can also return `MESH_BUFFER_SMALL` when its finite `bits` list runs out.'
    ),
    'mesh_registry_describe': (
        'Use an empty `MeshBlob`. The description can consume work, live storage, and output allowance. '
        'Listing routes does not invoke extension callbacks.'
    ),
    'mesh_register_format': (
        'On a v2 context this entry point returns `MESH_UNSUPPORTED`. Use `mesh_register_format_v2` with an '
        'explicit callback contract.'
    ),
    'mesh_register_operation': (
        'On a v2 context this entry point returns `MESH_UNSUPPORTED`. Use `mesh_register_operation_v2` with an '
        'explicit callback contract.'
    ),
    'mesh_register_format_v2': (
        'Requires a v2 context. Set the contract’s `version` to 2, choose its probe pricing, and supply a positive '
        '`probe_limit`. A wrong context model, missing or invalid contract, or nonzero `probe_work_upper` returns '
        '`MESH_INVALID`. Successful registration invalidates existing plans.'
    ),
    'mesh_register_operation_v2': (
        'Set the contract’s `version` to 2, choose its probe pricing, and supply a positive `probe_limit`. '
        'A wrong context model, missing or invalid contract, or nonzero `probe_work_upper` returns '
        '`MESH_INVALID`. Unregistered extension formats return `MESH_UNSUPPORTED`.'
    ),
    'mesh_meta_charge_v2': (
        'Call only from a metered v2 probe. A null or unmetered writer returns `MESH_INVALID`. A debit beyond '
        'the declared probe limit returns `MESH_INTERNAL`. If the probe is outside an admitted scope and the '
        'context lacks work for a debit within that limit, the debit returns `MESH_BUDGET`.'
    ),
    'mesh_fields_project': (
        'Pass the CP or TT function directly. To project a component of `field.cp_or_tt@1`, supply its '
        '`component` label in an explicit `field.project` request.'
    ),
    'mesh_fields_tile': (
        'Pass a CP or TT function and one start and size per axis. The TT route requires `allow_dense = true` '
        'and `compact_only = false`. To tile a component of `field.cp_or_tt@1`, supply its `component` label '
        'in an explicit `field.materialize_tile` request.'
    ),
    'mesh_code_destroy': 'Destroy each owned reference once. A result from `mesh_execute` can alias an input code.',
}

# Each routed bridge names the compiled registrations that establish its formats.
# The remaining two bridges are exercised through import/export selectors and tile routes.
BRIDGES = {
    'B01': (('B01.affine.modular.v1',), 'Supply `bits` as U64 to bind the legacy coefficients to arithmetic modulo 2^bits. The legacy coefficients have checked signed 64-bit composition.'),
    'B02': (('B02.legacy.control.v1',), 'Supply `bits` as U64 with width at least four. The four shared parities and their masks are stored at that explicit width. The context-bit and packed storage caps apply.'),
    'B03': (('B03.unary.affine.v1',), 'The coordinate truth tables become a labelled diagonal GF(2) map. Pass an empty attribute list. Check packed storage for the resulting square map.'),
    'B04': (('B04.product.indicator.v1',), 'The factors become one Boolean indicator term. Pass an empty attribute list. Request `set.count` on the product set for an exact count.'),
    'B05': (('B05.cp_to_tt.v1',), 'The term index becomes the TT bond. Pass an empty attribute list. Supported domains are Boolean, natural, Z, Q, and interval. Core storage and bond ranks are checked.'),
    'B06': (('B06.kronecker_to_mpo.v1',), 'Each local output/input pair becomes an MPO coordinate. Pass an empty attribute list. The paired local dimensions and bond ranks determine storage.'),
    'B07': (('B07.boolean.walsh.v1',), 'Expand Z or Q monomials into exact Q Walsh coefficients and merge supports. Pass an empty attribute list. Subset expansion must fit the term and coefficient caps.'),
    'B08': (('B08.walsh.boolean.v1',), 'Expand Z or Q characters into monomials in the input domain. Pass an empty attribute list. The subset expansion is bounded before execution.'),
    'B09': (('B09.boolean.cp.v1',), 'Encode each Z or Q monomial by its local Boolean-coordinate factors, including a scalar for an axisless constant. Pass an empty attribute list.'),
    'B10': (('B10.separable.cp.v1', 'S49.field.from_cp.v1', 'S49.field.from_tt.v1', 'S49.field.to_cp.v1', 'S49.field.to_tt.v1'), 'The S48 separable-field route takes no attributes. The S49 routes take a U64 `component` label. Wrapping retains the supplied function, and extraction returns a retained reference in its original representation. A missing component is invalid.'),
    'B11': (('B11.grid.kronecker.v1',), 'One local stencil term per axis is combined with identity factors on the other axes. Pass an empty attribute list. Checked local matrix sizes, rank and interval policy still apply. This route is also eligible for automatic input conversion.'),
    'B12': (('S08.rational.bigint.v1', 'S08.rational.i64.v1', 'S08.rational.natural.v1'), 'Embed integral scalars in Q with denominator one. Pass an empty attribute list.'),
    'B13': (('S08.interval.bigint.v1', 'S08.interval.i64.v1', 'S08.interval.rational.v1', 'S08.interval.natural.v1'), 'Use an enclosed policy and an empty attribute list. The finite binary64 result encloses the exact scalar. Finite-range overflow returns `MESH_RANGE`, and an unsupported rounding environment returns `MESH_GUARANTEE`.'),
    'B14': ((), 'Use `mesh_value_import` with `function.dense_constant_certified@1` (`MeshCertifiedConstantI64Input`), `function.dense_product_certified@1` (`MeshCertifiedProductI64Input`), or `linear.dense_diagonal_certified@1` (`MeshCertifiedDiagonalI64Input`). Mesh checks every supplied signed 64-bit entry against the constant, supplied rank-one factors, or diagonal certificate. A mismatched certificate is invalid, and validation consumes work.'),
    'B15': (('S49.field.cp.tile.v1', 'S49.field.tt.tile.v1', 'S49.field.component.tile.v1'), 'For CP export use `array/row-major-i64` or `array/row-major-f64` with U64 `offset` and `length`. Binary64 export also takes the string `rounding="nearest-even"`. Field tiles use `starts` and `sizes` U64 lists in axis order. Direct TT tiles require explicit dense permission. Labelled field wrappers take a U64 `component`. The tile returns a numeric-vector handle. Export or read the entries separately to obtain native bytes.'),
}

ROUTER_GUIDE = (
    'Look up an operation in the specialist registry, then use the ordered format IDs, typed headers, request attribute table and declared precision to form a `MeshRequest`. The attribute schema applies to the named implementation. Runtime metadata and the chosen policy still determine applicability. `mesh_registry_describe` accepts either an implementation ID or a specialist ID.',
    'Unpinned calls and graph compilation may insert bounded unary conversions for compatible operands. Inserted steps get an empty attribute list, so a bridge that needs `bits` or `component` must be called explicitly. Set `max_conversion_depth` to zero to require direct edges. Pins and requests with a `convert.` operation ID use direct input format matches. Only pins bypass the automatic candidate and state limits.',
    'Set `result_format` to constrain the requested output format. Precision applies to the whole route. Enclosed extensions reject either enabled tolerance even at intermediate nodes. Use `compact_only = false` and `allow_dense = true` to permit routes marked as materialized. Explicit `mesh_value_export` uses the exporter’s own target, attributes and budget checks.',
    'Fusions F01–F06 are bounded alternatives for matching graph operations. An observed intermediate can require the separate operations, and `disable_fusion` requests the unfused computation. `mesh_plan_explain` reports selected conversions, routes, fusions, and admission bounds. Inspect `mesh_context_diagnostic` after a failing call before making other diagnostic-changing calls.',
)

FUSION_RESULTS = {
    'F01': '`function.contract` on a pair of CP functions or tensor trains with compatible ordered axes.',
    'F02': '`linear.contract_applied` with operands in the order observation, operator, input. Supported pairs are CP and Kronecker or TT and MPO.',
    'F03': '`function.sum_conditioned` using the `axes` and `indices` U64 lists from the condition request.',
    'F04': '`map.compare_composed` on two composable shared-control XOR maps and the comparison map.',
    'F05': '`distribution.expectation` over compatible CP, TT or factor-graph weights and an observable. The weight total must be positive. Multiple consumers can reuse a normalized value when its metadata certifies unit mass.',
    'F06': '`field.materialize_projected_tile` using the projection axes and the tile starts and sizes. The tile remains subject to explicit-output policy and limits.',
}

CROSS_FAMILY = (
    'For `function.pullback`, supply the observable first and the map second. Use a Walsh spectrum with a GF(2) affine map. For a bounded shared-control XOR map, supply a CP observable with matching ordered binary axes and N, Z, or Q coefficients. That CP pullback returns exact Q.',
    'For `function.contract`, use two CP functions or two tensor trains with identical ordered axis IDs, arities and arithmetic. For `distribution.expectation`, pass compatible weights first and the observable second. Normalization and expectation require verified nonnegative weights and a positive total.',
    'For an interaction response, `system.solve_family` on a nilpotent family returns a sparse Boolean-polynomial vector. `distribution.expectation` on that vector takes ordered U64 lists `numerators` and `denominators` for independent Bernoulli probabilities.',
    'For a rank-one response, use `system.observe` or `system.energy` with the observation vector or the row-major quadratic form. Request `function.extrema` on the resulting observable. The endpoint choice needs a certified denominator, and the energy maximum needs a positive semidefinite form.',
)

OWNERSHIP = (
    ('Value', '`mesh_value_import`, `mesh_call`, `mesh_call_specialist`, `mesh_sampler_draw`, `mesh_tuple_get`, `mesh_value_retain`, adapters and plan output slots acquire one reference. Call `mesh_value_release` once for each reference. A successful alias can have the same pointer as an input, and repeated plan output nodes still acquire one reference per slot.'),
    ('Graph and plan', 'Release graphs with `mesh_graph_release` and plans with `mesh_plan_release`. Graphs copy request attributes and output node lists. Plans own their compiled metadata and can outlive the graph. Run a plan with inputs belonging to its creating context.'),
    ('Blob and native output', 'Start a blob at `{0}`. `mesh_plan_explain`, `mesh_registry_describe`, and `mesh_value_export` return blobs released by `mesh_blob_release` on the creating context. These calls charge emitted bytes. `mesh_value_get_i64` and `mesh_value_get_interval` write caller storage and charge emitted bytes.'),
    ('Borrowed data', 'Registry IDs and value metadata strings are borrowed. Keep the owning context or value live. Treat diagnostic strings as valid until replaced by another call. `mesh_status_string` and `mesh_version` return static strings.'),
    ('Context and callbacks', 'Release values, graphs, plans and blobs before context destruction. The context borrows allocator and extension user data, plus extension signature and documentation strings, through destruction. A sampler borrows its bit callback and user data for the draw. Use extension metadata views, scratch storage and payload destinations only within their documented callback lifetimes.'),
    ('Failure and accounting', 'A failed handle-producing call leaves the caller’s destination intact. Release a pre-existing output before reusing its storage, or hold its reference separately until replacement succeeds. Failed plan runs publish no result slots. Planning and admitted work can remain charged. Releasing a value or blob reduces live storage without refunding emitted bytes.'),
)

REFERENCE_SECTIONS = ('Status codes and ownership', 'Routes, bridges and fusions')

PUBLIC_DECLARATION = re.compile(
    r'^(?P<signature>[A-Za-z_]\w*(?:[ \t]+[A-Za-z_]\w*)*[ \t]+\**[ \t]*'
    r'(?P<name>mesh_\w+)(?:\([^;{}]*\))?;)[ \t]*$', re.M)


def leading_contract(raw, offset, path, name, *, type_note=False):
    """Read only the adjacent block. Format headers also use plain C comments for types."""
    prefix = raw[:offset].rstrip()
    start = prefix.rfind('/*')
    marker = '/*' if type_note else '/**'
    if start < 0 or not prefix.startswith(marker, start) or not prefix.endswith('*/'):
        raise ValueError(f'Missing public contract for {name} in {path}')
    body = re.sub(r'^\s*\* ?', '', prefix[start + 2:-2], flags=re.M)
    contract = ' '.join(body.split())
    if not contract or '*/' in contract:
        raise ValueError(f'Invalid public contract for {name} in {path}')
    return contract


def public_inventory():
    headers = {section: {} for section in SECTIONS}
    names = set()
    contracts = {}
    for path in sorted((ROOT / 'include/mesh').rglob('*.h')):
        raw = path.read_text(encoding='utf-8')
        # Preserve offsets so a declaration can only use its own leading comment.
        source = re.sub(r'/\*.*?\*/|//[^\n]*|^\s*#[^\n]*',
                        lambda m: re.sub(r'[^\n]', ' ', m[0]), raw, flags=re.S | re.M)
        for match in re.finditer(r'^typedef\s+', source, re.M):
            line = raw.count('\n', 0, match.start()) + 1
            leading_contract(raw, match.start(), path, f'typedef on line {line}', type_note=True)
        declarations = []
        for match in PUBLIC_DECLARATION.finditer(source):
            name = match['name']
            contracts[name] = leading_contract(raw, match.start(), path, name)
            signature = match['signature']
            if 'MESH_PUBLIC ' not in signature:
                raise ValueError(f'Missing MESH_PUBLIC on {path.name}: {name}')
            declarations.append((name, signature.replace('MESH_PUBLIC ', '')))
        discovered = [name for name, _ in declarations]
        unparsed = set(re.findall(r'\bmesh_\w+\b', source)) - set(discovered)
        if unparsed or len(discovered) != len(set(discovered)) or names.intersection(discovered):
            raise ValueError(f'Unparsed or duplicate public declarations in {path.name}: {sorted(unparsed)}')
        if not declarations:
            continue
        names.update(discovered)
        header = path.relative_to(ROOT / 'include').as_posix()
        section = {'mesh.h': 'facade', 'mesh_extension.h': 'extensions', 'adapters': 'adapters',
                   'core': 'legacy-core', 'families': 'legacy-families'}[header.split('/')[1]]
        headers[section][header] = declarations
    return headers, contracts


def verified_statuses():
    header = (ROOT / 'include/mesh/mesh.h').read_text(encoding='utf-8')
    declaration = re.search(r'typedef enum \{\s*MESH_OK\b[^}]+\}\s*MeshApiStatus;', header)
    names = tuple(re.findall(r'\bMESH_[A-Z_]+\b', declaration[0])) if declaration else ()
    if names != tuple(STATUS):
        raise ValueError('Status reference must match MeshApiStatus in the public header')
    return STATUS.items()


def bridge_rows():
    routes = {}
    for path in (ROOT / 'docs/reference/operations').glob('*.md'):
        for pin, specialist in re.findall(r'^## (\S+)\n\n\[(S\d+)\]', path.read_text(encoding='utf-8'), re.M):
            routes[pin] = specialist, path.stem
    for bridge, (pins, guard) in BRIDGES.items():
        missing = set(pins) - routes.keys()
        if missing:
            raise ValueError(f'Missing registry routes for {bridge}: {sorted(missing)}')
        operations = list(dict.fromkeys(routes[pin][1] for pin in pins))
        specialists = tuple(dict.fromkeys(routes[pin][0] for pin in pins))
        if bridge == 'B14':
            operations.append('mesh_value_import')
            specialists = ('S15', 'S22')
        if bridge == 'B15':
            operations.append('mesh_value_export')
            specialists = ('S15', 'S49')
        yield bridge, ', '.join(f'`{name}`' for name in operations), specialists, guard


def supplemental_reference(md):
    title = REFERENCE_SECTIONS[0]
    md.extend([f'## {title}', '', '| Status or object | Contract |', '| --- | --- |'])
    for item, detail in (*verified_statuses(), *OWNERSHIP):
        label = f'`{item}`' if item in STATUS else item
        md.append(f'| {label} | {detail} |')
    md.extend(['', '## Retry and cleanup', '',
               'A failed call or plan run leaves result handles untouched. A failed plan run restores emitted bytes, '
               'while charged work and historical peak storage persist. A successful run transfers one reference per '
               'output position, including duplicate outputs. See [recovery by status](../guides/error-recovery.md), '
               '[work accounting](../guides/work-accounting.md) '
               'and [planner refusals](../guides/graphs-and-plans.md#diagnose-a-search-refusal).', ''])

    title = REFERENCE_SECTIONS[1]
    sources = (('Specialist registry', '../specialists/index.md'), ('Router and plans', '../guides/graphs-and-plans.md'),
               ('Composed operations', '../guides/combining-specialists.md'))
    md.extend([f'## {title}', ''])
    for paragraph in ROUTER_GUIDE:
        md.extend([paragraph, ''])
    md.extend([' · '.join(f'[{label}]({link})' for label, link in sources), '',
               '| Bridge | Request or entry point | Registry | Guard and result |', '| --- | --- | --- | --- |'])
    for bridge, operations, specialists, guard in bridge_rows():
        links = ', '.join(f'[{identifier}](../specialists/{identifier}.md)' for identifier in specialists)
        md.append(f'| {bridge} | {operations} | {links} | {guard} |')
    md.append('')

    groups = re.findall(r'\{"(F\d{2})", "([\w.]+)", "([\w.]+)",',
                        (ROOT / 'src/planner/fusion.c').read_text(encoding='utf-8'))
    if tuple(group[0] for group in groups) != tuple(FUSION_RESULTS):
        raise ValueError('Fusion reference must match the built-in planner pattern table')
    md.extend(['### Graph fusion patterns', ''])
    for identifier, producer, consumer in groups:
        description = f'{identifier} matches `{producer}` followed by `{consumer}`. {FUSION_RESULTS[identifier]}'
        md.append(f'- {description}')
    md.append('')
    md.extend(['### Cross-family operations', ''])
    for description in CROSS_FAMILY:
        md.append(f'- {description}')
    md.append('')


def render(headers, contracts):
    count = len(contracts)
    missing = CONTRACT_NOTES.keys() - contracts.keys()
    if missing:
        raise ValueError(f'Contract notes for missing public API entries: {sorted(missing)}')
    from mesh_manual import text, type_pages
    pages = type_pages()
    index = ['# C API', '', f'{count} public functions and static descriptors, grouped by header. Start with the main API for contexts, values, calls and plans. Use the adapters when a typed wrapper already expresses the calculation.', '',
             '[Types](../types/index.md) · [Status and ownership](../errors.md) · [Operations](../operations/index.md) · [Conversions](../conversions.md)', '']
    related = {
        'facade': '[Configuration](../types/configuration.md) · [Ownership](../../guides/memory-management.md) · [Plans](../../guides/graphs-and-plans.md) · [Result access](../../guides/extracting-results.md)',
        'adapters': '[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)',
        'extensions': '[Registration and callbacks](../../guides/extensions.md) · [Tolerance checks](../../guides/precision.md)',
        'legacy-core': '[Legacy mathematics](../../mathematics/legacy.md)',
        'legacy-families': '[Legacy mathematics](../../mathematics/legacy.md)',
    }
    for section, (title, overview) in SECTIONS.items():
        overview += '\n\n' + related[section]
        index.extend([f'## {title}', '', overview, ''])
        for header, entries in headers[section].items():
            filename = header[5:-2].replace('/', '-') + '.md'
            index.extend([f'### [{header}]({filename})', '',
                          ' · '.join(f'[{name}]({filename}#{name.lower()})' for name, _ in entries), ''])
            lines = [f'# {header}', '', '[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)', '', overview, '']
            for name, signature in entries:
                lines.extend([f'## {name}', '', '```c', signature, '```', '', contracts[name], ''])
                if name in CONTRACT_NOTES:
                    lines.extend([CONTRACT_NOTES[name], ''])
            pages['api/' + filename] = text(lines)
    pages['api/index.md'] = text(index)
    md = []
    supplemental_reference(md)
    split = md.index('## Routes, bridges and fusions')
    pages['errors.md'] = text(['# Status codes and ownership', '', '[Recovery guide](../guides/error-recovery.md) · [Memory management](../guides/memory-management.md)', '', *md[1:split]])
    pages['conversions.md'] = text(['# Routes, bridges and fusions', *md[split + 1:]])
    return pages


class HtmlReferences(HTMLParser):
    def __init__(self):
        super().__init__()
        self.anchors = set()
        self.links = []

    def handle_starttag(self, tag, attrs):
        for key, value in attrs:
            if key == 'id' or (tag == 'a' and key == 'name'):
                self.anchors.add(value)
            if key in ('href', 'src') and value:
                self.links.append(value)


def document_references(path):
    contents = path.read_text(encoding='utf-8')
    if path.suffix == '.html':
        parser = HtmlReferences()
        parser.feed(contents)
        return parser.anchors, parser.links
    contents = re.sub(r'^(`{3,}|~{3,})[^\n]*\n.*?^\1[ \t]*$', '', contents, flags=re.M | re.S)
    anchors = set()
    for heading in re.findall(r'^#{1,6} ([^\n]+)', contents, flags=re.M):
        slug = re.sub(r'[^\w\- ]', '', heading.lower()).replace(' ', '-')
        unique, duplicate = slug, 0
        while unique in anchors:
            duplicate += 1
            unique = f'{slug}-{duplicate}'
        anchors.add(unique)
    links = re.findall(r'(?<!\\)\[[^\]\n]+\]\(([^\s()]+)\)', contents)
    # Local paths and fragments in the offline Markdown use extensions or a directory slash.
    links = [link for link in links if link.startswith('#') or re.search(r'[./:#]', link)]
    return anchors, links


def check_installed(root):
    root = root.resolve()
    paths = [path for path in (root / 'docs').rglob('*')
             if path.suffix in ('.md', '.html')]
    paths.extend(root.glob("*.md"))
    paths.append(root / "examples/README.md")
    if not (root / 'docs/index.md').is_file():
        raise ValueError(f'Missing installed guide under {root}')
    documents = {path: document_references(path) for path in paths}
    mismatches = []
    checked = 0
    edges = {path: set() for path in documents}
    for path, (_, links) in documents.items():
        for link in links:
            url = urlsplit(link)
            if url.scheme or url.netloc:
                continue
            target = (path.parent / unquote(url.path)).resolve() if url.path else path
            checked += 1
            if target in documents:
                edges[path].add(target)
            if (root not in target.parents and target != root) or not target.exists() or (
                    url.fragment and unquote(url.fragment) not in documents.get(target, ((), ()))[0]):
                mismatches.append(f'{path.relative_to(root)}: {link}')
    # A page can have valid outgoing links and still be invisible from the manual.
    pending = [root / 'docs/index.md']
    visited = set()
    while pending:
        page = pending.pop()
        if page not in visited:
            visited.add(page)
            pending.extend(edges[page] - visited)
    for page in sorted(set(documents) - visited):
        if page.suffix == '.md' and root / 'docs' in page.parents:
            mismatches.append(f'{page.relative_to(root)}: unreachable from docs/index.md')
    if mismatches:
        print('Unresolved installed documentation links:\n' + '\n'.join(mismatches), file=sys.stderr)
        return 1
    print(f'Checked {checked} local links and anchors in {len(documents)} installed documents')
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--check', action='store_true', help='verify the generated reference without rewriting it')
    mode.add_argument('--check-installed', metavar='DOCDIR', type=Path, help='check local links and anchors under the installed documentation directory')
    args = parser.parse_args()
    if args.check_installed:
        return check_installed(args.check_installed)
    headers, contracts = public_inventory()
    stale = False
    for name, data in render(headers, contracts).items():
        target = ROOT / 'docs/reference' / name
        if args.check:
            if not target.exists() or target.read_text(encoding='utf-8') != data:
                print(f'out of date: docs/reference/{name}', file=sys.stderr)
                stale = True
        else:
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(data, encoding='utf-8')
            print(f'wrote docs/reference/{name}')
    return int(stale)


if __name__ == '__main__':
    sys.exit(main())
