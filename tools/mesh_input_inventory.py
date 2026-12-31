"""Join public headers, typed transfers and compiled registrations by format.

The format index records nominal connections only. It cannot tell whether
two calls compose at a particular domain, shape or budget. The surrounding
registration checker validates and attributes the actual replay records.
"""

from mesh_api_docs import public_inventory
from mesh_manual import header_declarations, import_descriptors
from mesh_registry_docs import REFERENCE_CASES
from mesh_request_schemas import ATTRIBUTE_ROUTES, NO_ATTRIBUTES, SCHEMAS, registry_schemas


def header_inventory():
    """Preserve API sections independently of similarly named kernel families."""
    headers = {header: [key for key, _ in types if key.startswith("Mesh")]
               for header, types, _, _ in header_declarations()}
    declarations, _ = public_inventory()
    api = {name: {"section": section, "header": header, "signature": signature}
           for section, paths in declarations.items()
           for header, symbols in paths.items() for name, signature in symbols}
    return headers, api


def selector_inventory(headers, imports):
    from mesh_registration_checks import CANONICAL_IMPORT_FORMATS

    descriptors = import_descriptors(REFERENCE_CASES)
    if descriptors.keys() != imports.keys():
        raise ValueError(f"Import selector mismatch: {sorted(descriptors.keys() ^ imports.keys())}")
    origins = {name: path for path, names in headers.items() for name in names}
    origins["int64_t"] = "stdint.h"
    selectors = {}
    for key, names in sorted(descriptors.items()):
        expected = CANONICAL_IMPORT_FORMATS.get(key, key.split("/")[0])
        if imports[key]["format"] != expected or not imports[key]["fixtures"]:
            raise ValueError(f"Missing or mismatched import replay for {key}")
        unknown = set(names) - origins.keys()
        if unknown:
            raise ValueError(f"Undeclared descriptor for {key}: {sorted(unknown)}")
        # Size alone is ambiguous on some ABIs. Never assign import receipts
        # to particular C types when a selector has multiple alternatives.
        selectors[key] = {"format": expected, "descriptors": {name: origins[name] for name in names},
                          "fixtures": len(imports[key]["fixtures"])}
    return selectors


def build_inventory(registrations, imports, exports):
    """Consume a checked matrix and transfer evidence from the same test run."""
    from mesh_registration_checks import REQUIRED_EXPORT_FORMATS, ordered_inputs

    headers, api = header_inventory()
    selectors = selector_inventory(headers, imports)
    registry_schemas(registrations.keys())
    schema_names = {pin: key for key, pins in {"none": NO_ATTRIBUTES, **ATTRIBUTE_ROUTES}.items()
                    for pin in pins}
    routes, formats = {}, {}
    owners = set()
    operations = set()

    def link(format_id, section, value):
        record = formats.setdefault(format_id, {"selectors": [], "consumers": [],
                                                "nominal_producers": [], "export_targets": []})
        record[section].append(value)

    for key, item in selectors.items():
        link(item["format"], "selectors", key)
    for pin, row in sorted(registrations.items()):
        owners.add(row["specialist"])
        operations.add(row["operation"])
        operands = list(ordered_inputs(row["inputs"]))
        routes[pin] = {"specialist": row["specialist"], "operation": row["operation"],
                       "inputs": operands, "output": row["output"], "request_schema": schema_names[pin],
                       "status": row["status"], "reason": row["reason"], "guarantee": row["guarantee"]}
        # Preserve arity and operand order above. Count a consuming pin once
        # even if multiple positions accept the same representation.
        for operand in dict.fromkeys(operands):
            link(operand, "consumers", pin)
        link(row["output"], "nominal_producers", pin)
    expected = {*REFERENCE_CASES, "core"}
    if owners != expected:
        raise ValueError(f"Registration owner mismatch: {sorted(owners ^ expected)}")
    if exports.keys() != REQUIRED_EXPORT_FORMATS.keys():
        raise ValueError("Export targets differ from the built-in inventory")
    transfers = {}
    for target, sources in sorted(exports.items()):
        if REQUIRED_EXPORT_FORMATS[target] - sources.keys():
            raise ValueError(f"Missing required export formats for {target}")
        transfers[target] = {}
        for source, fixtures in sorted(sources.items()):
            if not fixtures:
                raise ValueError(f"Missing export evidence for {target} from {source}")
            link(source, "export_targets", target)
            transfers[target][source] = len(fixtures)
    for name, record in formats.items():
        if record["consumers"] and not (record["selectors"] or record["nominal_producers"]):
            raise ValueError(f"No known input source for {name}")

    return {
        "schema_version": 1,
        "scope": ("Headers and nominal route connections describe interfaces, not execution. "
                  "Import counts apply to selectors, not individual descriptor alternatives. "
                  "Export counts describe observed pairs only. See the matrix for actual replays."),
        "counts": {"headers": len(headers), "public_functions": len(api),
                   "selectors": len(selectors), "descriptor_alternatives": sum(
                       len(item["descriptors"]) for item in selectors.values()),
                   "stored_import_formats": len({item["format"] for item in selectors.values()}),
                   "operand_formats": sum(bool(item["consumers"]) for item in formats.values()),
                   "export_targets": len(exports), "request_schemas": len(SCHEMAS),
                   "specialists": len(owners - {"core"}), "operations": len(operations),
                   "registrations": len(routes)},
        "headers": headers, "public_api": api, "selectors": selectors, "exports": transfers,
        "request_schemas": {name: schema.describe() for name, schema in sorted(SCHEMAS.items())},
        "formats": dict(sorted(formats.items())), "registrations": routes,
    }
