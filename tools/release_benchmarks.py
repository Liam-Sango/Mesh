"""Render the same preselected workloads from each verified family capture."""

# All use the checked-trial boundary. Include the complete size series at
# one fixed seed, even where an alternative wins or a budget refuses a call.
SERIES = {
    'S15': 'axes', 'S20': 'n', 'S32': 'axes', 'S48': 'shape',
    'S51': 'axes', 'S73': 'size', 'S100': 'size',
}


def measurement(case, method, metrics, family, index):
    if case[method] != 'ok':
        return case[method]
    name = method + '_us'
    flag = ' †' if metrics[family, index, name]['near_clock_floor'] else ''
    return f"{case[name]['median']:.3f}{flag}"


def summary(report, commit):
    metrics = {(m['id'], m['row'], m['name']): m for m in report['instrumentation']['metrics']}
    lines = ['# Representative family measurements', '',
             f"Revision `{commit}`, {report['mode']} family capture, "
             f"work model `{report['work_model']}`. See `manifest.json` for compiler, "
             "platform and configuration. The complete observations are in `benchmark.json`.", '',
             "Each series uses seed 1 and includes small cases where planning and import can "
             "dominate. Checked trials include fixture setup and verification. Times are medians "
             f"in microseconds over {report['samples']} samples. † marks measurements near the "
             "clock floor. Do not infer speed ratios from those cells, shortcuts or weaker results. "
             "Status names denote refusals. Peak bytes measure Mesh context storage and exclude "
             "host buffers. Work units are model-specific.", '',
             "Host contention and pauses can distort these measurements. They establish "
             "neither a general speed advantage nor performance preservation between builds.", '']
    for family, dimension in SERIES.items():
        group = report['specialists'][family]
        rows = [(i, case) for i, case in enumerate(group['cases']) if case['seed'] == 1]
        if not rows or any(row['timing'] != 'checked_trial' for _, row in rows):
            raise ValueError(f'Expected seed 1 checked trials for {family}')
        contract, = report['contracts'][family]
        lines.extend([f"## {family} · {group['name']}", '', contract['output'], ''])
        names = []
        for ref in contract['references']:
            names.append(ref['name'])
            scope = ref['scope'].replace('_', ' ')
            lines.append(f"- **{ref['name']}** ({scope}) {ref['method']} {ref['assumption']}")
        first, second = names
        lines.extend(['', f'| {dimension} | Work cap | Byte cap | Routed Mesh | Peak bytes | {first} | {second} |',
                      '| --- | ---: | ---: | ---: | ---: | ---: | ---: |'])
        for index, row in rows:
            if row['references'] != names or row['case'] != contract['case']:
                raise ValueError(f'Unexpected reference configuration for {family}')
            peak = row.get('routed_peak_bytes', row.get('routed_peak', '—'))
            routed, a, b = [measurement(row, m, metrics, family, index) for m in ('routed', first, second)]
            lines.append(f"| {row[dimension]} | {row['work_cap']} | {row['byte_cap']} | "
                         f"{routed} | {peak} | {a} | {b} |")
        lines.append('')
    return '\n'.join(lines)
