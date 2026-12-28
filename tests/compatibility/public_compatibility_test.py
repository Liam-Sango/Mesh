"""Compare the current public C declarations and compiled registry to Mesh 1.0."""

import argparse
import json
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parents[2]
BASELINE = Path(__file__).with_name('baseline_8da0dcd.json')
MARKED_SYMBOL = re.compile(r'^(?:extern\s+)?MESH_PUBLIC\s+([^;]*);', re.M)
TYPE_START = re.compile(r'^typedef\s+|^(?:struct|union)\s+\w+\s*\{|^enum\s*\{', re.M)
CALLBACK = re.compile(r'\(\s*\*\s*(\w+)\s*\)\s*\(([^()]*)\)')
ENUMERATOR = re.compile(r'(\w+)(?:\s*=\s*(.*))?')
C_TYPE_WORDS = {'const', 'volatile', 'restrict', 'signed', 'unsigned', 'long', 'short',
                'int', 'double', 'float', 'char', 'void', '_Bool', 'struct', 'union', 'enum'}


def canonical(text):
    return re.sub(r'\s*([^\w\s])\s*', r'\1', ' '.join(text.split()))


def parameters(args):
    """Ignore parameter names in the project's ordinary C prototypes."""
    normalized = []
    for arg in args.split(','):
        words = re.findall(r'\w+|[^\s]', arg)
        if (len(words) > 1 and words[-1].isidentifier() and words[-1] not in C_TYPE_WORDS
                and words[-2] not in {'const', 'volatile', 'restrict', 'struct', 'union', 'enum'}):
            words.pop()
        normalized.append(canonical(' '.join(words)))
    return ','.join(normalized)


def declarations(source):
    for match in TYPE_START.finditer(source):
        start = match.start()
        depth = 0
        for end in range(start, len(source)):
            token = source[end]
            if token == '{':
                depth += 1
            elif token == '}':
                depth -= 1
            elif token == ';' and depth == 0:
                yield source[start:end + 1]
                break


def enum_values(body):
    value = -1
    for spec in body.strip().rstrip(',').split(','):
        member = ENUMERATOR.fullmatch(spec.strip())
        if member is None:
            raise ValueError(f'Invalid public enum member {spec!r}')
        name, explicit = member.groups()
        if explicit is not None:
            try:
                value = int(explicit, 0)
            except ValueError:
                # Preserve an unfamiliar expression as text. A value defined
                # after it can still be checked if it has an explicit number.
                value = canonical(explicit)
        elif isinstance(value, int):
            value += 1
        else:
            value = f'{value}+1'
        yield name, value


def public_declarations(headers):
    result = {}
    for header, raw in headers.items():
        source = re.sub(r'/\*.*?\*/|//[^\n]*', ' ', raw, flags=re.S)
        found = {}
        for item in MARKED_SYMBOL.finditer(source):
            prototype = re.fullmatch(r'(.*?)\b(mesh_\w+)\s*(?:\((.*)\))?', item[1], re.S)
            if prototype is None:
                continue
            result_type, name, args = prototype.groups()
            signature = canonical(result_type)
            if args is not None:
                signature += f'({parameters(args)})'
            found[name] = signature
        for declaration in declarations(source):
            enum = re.fullmatch(r'(?:typedef\s+)?enum\s*\{([^}]*)\}\s*(\w*)\s*;', declaration, re.S)
            if enum:
                body, name = enum.groups()
                if name:
                    found[name] = 'enum'
                for member, value in enum_values(body):
                    found[f'{name}.{member}' if name else member] = value
                continue
            callback = CALLBACK.search(declaration)
            if callback and '{' not in declaration:
                name = callback[1]
            elif declaration.startswith('typedef'):
                alias = re.search(r'(\w+)\s*(?:\[[^\]]*\]\s*)*;$', declaration)
                if alias is None:
                    continue
                name = alias[1]
            else:
                name = re.match(r'(struct|union)\s+(\w+)', declaration)[0]
            declared = CALLBACK.sub(lambda m: f'(*{m[1]})({parameters(m[2])})', declaration)
            found[name] = canonical(declared)
        for macro in ('MESH_API_VERSION', 'MESH_VERSION_MAJOR'):
            constant = re.search(rf'^#\s*define\s+{macro}\s+(.+)$', source, re.M)
            if constant:
                found[macro] = canonical(constant[1])
        if found:
            result[header] = found
    return result


def registry_contract(dump):
    families = []
    routes = {}
    for row in dump.splitlines():
        if row.startswith('@@ '):
            families.append(row[3:])
            continue
        declaration, delimiter, availability = row.partition(' status=')
        family, implementation, operation, inputs, arrow, output, precision = declaration.split()
        if (not families or family != families[-1] or arrow != '->' or not delimiter
                or implementation in routes):
            raise ValueError(f'Invalid or duplicate registry row for {implementation}')
        # Rounded-enclosure routes can be unavailable in the host FP environment.
        signature = f'{family} {operation} {inputs} -> {output} {precision}'
        if (not availability.startswith('available ')
                and not (precision == 'enclosed' and availability.startswith('unavailable reason=fp-environment '))):
            signature += f' status={availability.split()[0]}'
        routes[implementation] = signature
    return sorted(set(families)), routes


def differences(expected, actual, prefix):
    for name, value in expected.items():
        current = actual.get(name)
        label = f'{prefix} {name}'
        if current is None:
            yield f'{label} is missing'
        elif current != value:
            yield f'{label} changed from {value!r} to {current!r}'


def check(expected, headers, dump):
    actual_headers = public_declarations(headers)
    actual_families, actual_routes = registry_contract(dump)
    for header, declarations in expected['headers'].items():
        yield from differences(declarations, actual_headers.get(header, {}), header)
    for family in sorted(set(expected['families']) - set(actual_families)):
        yield f'Registry family {family} is missing'
    yield from differences(expected['routes'], actual_routes, 'Registry route')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('registry_dump', type=Path)
    args = parser.parse_args()
    expected = json.loads(BASELINE.read_text(encoding='utf-8'))
    headers = {path.relative_to(ROOT / 'include').as_posix(): path.read_text(encoding='utf-8')
               for path in (ROOT / 'include/mesh').rglob('*.h')}
    dump = subprocess.check_output([str(args.registry_dump.resolve())], encoding='utf-8')
    failures = list(check(expected, headers, dump))
    if failures:
        parser.exit(1, '\n'.join(failures) + '\n')
    print(f"Preserved the {expected['revision']} public declarations and {len(expected['routes'])} registry routes")


if __name__ == '__main__':
    main()
