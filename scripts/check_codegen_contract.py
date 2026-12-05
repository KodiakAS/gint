#!/usr/bin/env python3

"""Validate stable structural properties of compiler-generated hot paths."""

from __future__ import print_function

import argparse
import json
import os
import re
import sys


FUNCTION_LABEL = re.compile(r"^_?(gint_perf_[A-Za-z0-9_]+):(?:\s|$)")
ASSEMBLY_LABEL = re.compile(r"^([.$A-Za-z_0-9]+):(?:\s|$)")
CALL_MNEMONICS = frozenset(("bl", "blr", "call", "calll", "callq"))
INDIRECT_TAIL_BRANCH_MNEMONICS = frozenset(("br", "braa", "braaz", "brab", "brabz"))
ELF_LOCAL_LABEL = re.compile(r"^(?:\.L.*|[0-9]+[fb]?)$")
LOCAL_LABEL = re.compile(r"^(?:\.L.*|LBB.*|Ltmp.*|Lloh.*|[0-9]+[fb]?)$")
MACHO_LOCAL_LABEL = re.compile(r"^L[A-Za-z0-9_$.]+$")
GOT_INDIRECT_SYMBOL = re.compile(
    r"^\*([.$A-Za-z_][.$A-Za-z_0-9]*)@GOT[A-Za-z0-9_]*\([^)]*\)$",
    re.IGNORECASE,
)
CONDITIONAL_BRANCH_MNEMONICS = frozenset(("cbz", "cbnz", "tbz", "tbnz"))
AARCH64_DOTLESS_BRANCHES = frozenset(
    ("beq", "bne", "bhs", "blo", "bcs", "bcc", "bmi", "bpl", "bvs",
     "bvc", "bhi", "bls", "bge", "blt", "bgt", "ble", "bal", "bnv")
)
X86_INSTRUCTION_PREFIXES = frozenset(
    ("notrack", "bnd", "rex64", "rex.w", "cs", "ds", "es", "fs", "gs", "ss",
     "data16", "addr16", "addr32", "lock", "rep", "repe", "repne", "repz", "repnz")
)
X86_PREFIX_TOKEN = re.compile(r"^([A-Za-z0-9_.]+)(?:\s*[;/]\s*|\s+)(.*)$")
TERMINAL_MNEMONICS = frozenset(
    ("br", "braa", "braaz", "brab", "brabz", "brk", "eret", "hlt", "ret", "retq", "retn", "trap", "ud2")
)


def is_macho_target(target):
    """Return whether a target triple uses Mach-O assembly conventions."""
    if not target:
        return False
    lowered = target.lower()
    return "darwin" in lowered or "apple" in lowered


def is_local_label(label, is_macho=False, target=None):
    """Return whether a label is function-local rather than a new symbol."""
    if is_macho:
        return (
            ELF_LOCAL_LABEL.match(label) is not None
            or MACHO_LOCAL_LABEL.match(label) is not None
        )
    if target is not None:
        return ELF_LOCAL_LABEL.match(label) is not None
    return LOCAL_LABEL.match(label) is not None


def split_instruction(instruction):
    """Return the mnemonic and operands after any x86 instruction prefixes."""
    text = instruction.strip()
    while text:
        match = X86_PREFIX_TOKEN.match(text)
        if match and match.group(1).lower() in X86_INSTRUCTION_PREFIXES:
            text = match.group(2).strip()
            continue
        if text.lower() in X86_INSTRUCTION_PREFIXES:
            return "", ""
        parts = text.split(None, 1)
        return parts[0].lower(), parts[1] if len(parts) > 1 else ""
    return "", ""


def split_x86_statements(line):
    """Split semicolon-separated x86 statements while keeping prefix chains attached."""
    code = line.split("#", 1)[0].split("//", 1)[0].strip()
    if ";" not in code:
        return [line]
    statements = []
    pending_prefixes = []
    for part in code.split(";"):
        statement = part.strip()
        if not statement:
            continue
        if statement.lower() in X86_INSTRUCTION_PREFIXES:
            pending_prefixes.append(statement)
            continue
        if pending_prefixes:
            statement = "; ".join(pending_prefixes + [statement])
            pending_prefixes = []
        statements.append(statement)
    if pending_prefixes:
        statements.append("; ".join(pending_prefixes))
    return statements


def transfer_operand(mnemonic, operand_text):
    """Return the target operand of a transfer."""
    if mnemonic in CONDITIONAL_BRANCH_MNEMONICS:
        operand_text = operand_text.rsplit(",", 1)[-1].strip()
    return operand_text.split(None, 1)[0].rstrip(",") if operand_text else ""


def extract_transfer_target(instruction):
    """Return the callee symbol for a direct or GOT-indirect transfer."""
    mnemonic, operands = split_instruction(instruction)
    operand = transfer_operand(mnemonic, operands)
    if operand.startswith("*"):
        got_match = GOT_INDIRECT_SYMBOL.match(operand)
        return got_match.group(1) if got_match else ""
    return operand.split("@", 1)[0]


def is_direct_branch_mnemonic(mnemonic):
    """Return whether the mnemonic can branch to a label."""
    return (
        mnemonic.startswith(("j", "loop", "b."))
        or mnemonic == "b"
        or mnemonic in CONDITIONAL_BRANCH_MNEMONICS
        or mnemonic in AARCH64_DOTLESS_BRANCHES
    )


def is_unconditional_transfer(mnemonic):
    """Return whether execution cannot fall through to the next instruction."""
    return (
        mnemonic in TERMINAL_MNEMONICS
        or mnemonic in ("b", "bal", "b.al", "bnv", "b.nv", "b.n", "b.w")
        or mnemonic.startswith("jmp")
    )


def resolve_branch_target(labels, branch):
    """Resolve a named or directional numeric local label to an instruction."""
    target = branch["target"]
    source = branch["source_index"]
    if len(target) > 1 and target[-1] in "bf" and target[:-1].isdigit():
        positions = labels.get(target[:-1], [])
        if target[-1] == "b":
            candidates = [position for position in positions if position <= source]
            return candidates[-1] if candidates else None
        candidates = [position for position in positions if position > source]
        return candidates[0] if candidates else None
    positions = labels.get(target, [])
    return positions[0] if positions else None


def build_control_flow_graph(function):
    """Build an instruction-level CFG from direct branches and fallthroughs."""
    instruction_count = len(function["instructions"])
    graph = [set() for _ in range(instruction_count)]
    branch_by_source = {}
    fragment_entries = function["fragment_entries"]

    for branch in function["branches"]:
        target = resolve_branch_target(function["labels"], branch)
        if target is not None and target < instruction_count:
            graph[branch["source_index"]].add(target)
            branch_by_source.setdefault(branch["source_index"], []).append(
                (target, branch)
            )

    for index, instruction in enumerate(function["instructions"]):
        if index + 1 >= instruction_count or index + 1 in fragment_entries:
            continue
        if not is_unconditional_transfer(instruction["mnemonic"]):
            graph[index].add(index + 1)

    return graph, branch_by_source


def reachable_nodes(graph):
    """Return instruction nodes reachable from the function entry."""
    if not graph:
        return set()
    pending = [0]
    reachable = set()
    while pending:
        node = pending.pop()
        if node in reachable:
            continue
        reachable.add(node)
        pending.extend(graph[node] - reachable)
    return reachable


def cyclic_components(graph):
    """Return reachable strongly connected components that contain a cycle."""
    reachable = reachable_nodes(graph)
    indices = {}
    lowlinks = {}
    stack = []
    on_stack = set()
    next_index = [0]
    components = []

    def visit(node):
        indices[node] = next_index[0]
        lowlinks[node] = next_index[0]
        next_index[0] += 1
        stack.append(node)
        on_stack.add(node)

        for successor in graph[node]:
            if successor not in reachable:
                continue
            if successor not in indices:
                visit(successor)
                lowlinks[node] = min(lowlinks[node], lowlinks[successor])
            elif successor in on_stack:
                lowlinks[node] = min(lowlinks[node], indices[successor])

        if lowlinks[node] != indices[node]:
            return
        component = set()
        while True:
            member = stack.pop()
            on_stack.remove(member)
            component.add(member)
            if member == node:
                break
        if len(component) > 1 or node in graph[node]:
            components.append(component)

    for node in sorted(reachable):
        if node not in indices:
            visit(node)
    return components


def find_cycle_branches(function):
    """Return direct branches that participate in reachable CFG cycles."""
    graph, branch_by_source = build_control_flow_graph(function)
    components = cyclic_components(graph)
    cycle_branches = []
    for component in components:
        for source in sorted(component):
            for target, branch in branch_by_source.get(source, []):
                if target in component:
                    cycle_branches.append(
                        {
                            "line": branch["line"],
                            "instruction": branch["instruction"],
                            "target": branch["target"],
                        }
                    )
    return cycle_branches


def parse_assembly(text, target=None):
    """Return instruction mnemonics and call sites for probes and their callees."""
    is_macho = is_macho_target(target)
    is_x86 = bool(target) and target.split("-", 1)[0].lower() in ("amd64", "x86_64")
    functions = {}
    active = None
    in_cold_fragment = False

    for line_number, raw_line in enumerate(text.splitlines(), 1):
        line = raw_line.strip()
        label_match = ASSEMBLY_LABEL.match(line)
        if label_match and not is_local_label(
            label_match.group(1), is_macho=is_macho, target=target
        ):
            symbol = label_match.group(1)
            # GCC emits a second symbol and CFI range when partitioning a function.
            if symbol.endswith(".cold") and symbol[:-5] in functions:
                active = symbol[:-5]
                function = functions[active]
                entry = len(function["instructions"])
                function["labels"][symbol] = [entry]
                function["fragment_entries"].add(entry)
                in_cold_fragment = True
                continue
            match = FUNCTION_LABEL.match(line)
            active = match.group(1) if match else symbol
            in_cold_fragment = False
            functions.setdefault(
                active,
                {
                    "mnemonics": [],
                    "calls": [],
                    "indirect_transfers": [],
                    "labels": {symbol: [0]},
                    "fragment_entries": set(),
                    "branches": [],
                    "instructions": [],
                },
            )
            continue

        if active is None:
            continue
        if line.startswith(".cfi_endproc"):
            active = None
            continue
        if label_match:
            functions[active]["labels"].setdefault(label_match.group(1), []).append(
                len(functions[active]["instructions"])
            )
            continue
        if not line or line[0] in ".#;" or line.startswith("//"):
            continue

        statements = split_x86_statements(line) if is_x86 else [line]
        for statement in statements:
            mnemonic, operands = split_instruction(statement)
            function = functions[active]
            function["mnemonics"].append(mnemonic)
            source_index = len(function["instructions"])
            function["instructions"].append(
                {
                    "line": line_number,
                    "instruction": statement,
                    "mnemonic": mnemonic,
                }
            )
            call_site = {"line": line_number, "instruction": statement}
            if in_cold_fragment:
                call_site["cold"] = True
            if mnemonic in CALL_MNEMONICS:
                function["calls"].append(call_site)
            elif mnemonic in INDIRECT_TAIL_BRANCH_MNEMONICS:
                function["indirect_transfers"].append(call_site)
            elif is_direct_branch_mnemonic(mnemonic):
                operand = transfer_operand(mnemonic, operands)
                if operand.startswith("*"):
                    transfers = "calls" if GOT_INDIRECT_SYMBOL.match(operand) else "indirect_transfers"
                    function[transfers].append(call_site)
                    continue
                function["branches"].append(
                    {
                        "line": line_number,
                        "instruction": statement,
                        "target": operand,
                        "source_index": source_index,
                    }
                )

    for name, function in functions.items():
        local_branches = []
        for branch in function["branches"]:
            if resolve_branch_target(function["labels"], branch) is None:
                function["calls"].append(
                    {"line": branch["line"], "instruction": branch["instruction"]}
                )
            else:
                local_branches.append(branch)
        function["branches"] = local_branches
        function["calls"].sort(key=lambda call: call["line"])
        if name.startswith("gint_perf_"):
            # Keep the report/contract field name for compatibility.
            function["back_edges"] = find_cycle_branches(function)
    return functions


def normalize_architecture(target):
    architecture = target.split("-", 1)[0].lower()
    if architecture in ("aarch64", "arm64"):
        return "aarch64"
    if architecture in ("amd64", "x86_64"):
        return "x86_64"
    raise ValueError("unsupported code-generation target: {0}".format(target))


def inspect_call_tree(name, functions, external_budget, violations, is_macho=False):
    """Inspect each emitted body once and check every external call site."""
    bodies = {}
    external_calls = []
    counts = {}
    pending = [name]
    while pending:
        symbol = pending.pop()
        if symbol in bodies:
            continue

        function = functions[symbol]
        bodies[symbol] = len(function["mnemonics"])
        indirect_transfers = function.get("indirect_transfers", [])
        if not function["calls"] and not indirect_transfers:
            continue
        graph, _ = build_control_flow_graph(function)
        cycle_lines = {
            function["instructions"][index]["line"]
            for component in cyclic_components(graph)
            for index in component
        }
        for call in function["calls"]:
            instruction = call["instruction"]
            line = call["line"]
            target = extract_transfer_target(instruction)
            if target.startswith("_gint_perf_"):
                target = target[1:]
            location = "{0}: {1} at line {2}".format(name, symbol, line)
            if line in cycle_lines:
                violations.append("{0}: call inside a loop: {1}".format(location, instruction))
            if target in functions and functions[target]["mnemonics"]:
                pending.append(target)
                continue

            # Mach-O adds one leading underscore to C symbols.
            if is_macho and target.startswith("_"):
                target = target[1:]
            external_calls.append({"function": symbol, "line": line, "instruction": instruction})
            counts[target] = counts.get(target, 0) + 1
            if counts[target] > external_budget.get(target, 0):
                violations.append("{0}: unexpected external call: {1}".format(location, instruction))
        for transfer in indirect_transfers:
            instruction = transfer["instruction"]
            line = transfer["line"]
            location = "{0}: {1} at line {2}".format(name, symbol, line)
            if line in cycle_lines:
                violations.append("{0}: call inside a loop: {1}".format(location, instruction))
            external_calls.append({"function": symbol, "line": line, "instruction": instruction})
            violations.append("{0}: unresolved indirect transfer: {1}".format(location, instruction))
    return bodies, external_calls


def count_disallowed_calls(calls, cold_call_budget):
    """Count calls that lack a matching allowance in the cold partition."""
    remaining = dict(cold_call_budget)
    disallowed = 0
    for call in calls:
        if call.get("cold") and remaining:
            instruction = call["instruction"]
            mnemonic, _ = split_instruction(instruction)
            target = extract_transfer_target(instruction)
            if mnemonic in CALL_MNEMONICS and remaining.get(target, 0) > 0:
                remaining[target] -= 1
                continue
        disallowed += 1
    return disallowed


X86_STACK_SLOT = re.compile(r"\(%(rsp|rbp)\)$")
X86_FRAME_SETUP = re.compile(r"movq?\s+%rsp,\s*%rbp(?:\s|$)")
X86_VECTOR_REGISTER = re.compile(r"%([xyz])mm\d+\b")
X86_STORE_WIDTHS = {
    "movb": 1, "movw": 2, "movl": 4, "movq": 8,
    "movd": 4, "movss": 4, "movsd": 8, "movabsq": 8,
}
ARM_STACK_SLOT = re.compile(r"\[(sp|x29)(?:\s*,|\])")
ARM_REGISTER_WIDTHS = {"b": 1, "h": 2, "s": 4, "w": 4, "d": 8, "x": 8, "q": 16}


def stack_store_bytes(instructions, architecture):
    """Count bytes in explicit, direct stack stores in an optimized probe."""
    total = 0
    if architecture == "aarch64":
        frame_pointer = any(
            re.match(r"(?:mov|add)\s+x29,\s*sp\b", item["instruction"])
            for item in instructions
        )
        for item in instructions:
            mnemonic, operands = split_instruction(item["instruction"])
            if not mnemonic.startswith(("str", "stur", "stp", "stnp")):
                continue
            slot = ARM_STACK_SLOT.search(operands)
            if not slot or (slot.group(1) == "x29" and not frame_pointer):
                continue
            registers = operands[:slot.start()].strip().rstrip(",").split(",")
            width = {"b": 1, "h": 2}.get(mnemonic[-1])
            total += sum(width or ARM_REGISTER_WIDTHS.get(register.strip()[:1], 0) for register in registers)
        return total

    frame_pointer = any(X86_FRAME_SETUP.match(item["instruction"]) for item in instructions)
    for item in instructions:
        instruction = item["instruction"].split("#", 1)[0].split("//", 1)[0].strip()
        mnemonic, operands = split_instruction(instruction)
        mnemonic = mnemonic.lstrip("v")
        if not mnemonic.startswith("mov") or "," not in operands:
            continue
        rhs, destination = operands.rsplit(",", 1)
        slot = X86_STACK_SLOT.search(destination.strip())
        if not slot or (slot.group(1) == "rbp" and not frame_pointer):
            continue
        width = X86_STORE_WIDTHS.get(mnemonic)
        if width is None:
            vector = X86_VECTOR_REGISTER.search(rhs)
            width = {"x": 16, "y": 32, "z": 64}.get(vector.group(1), 0) if vector else 0
        total += width
    return total


def evaluate_contract(functions, contract, architecture, target=None):
    """Build a machine-readable report and return all violations."""
    is_macho = is_macho_target(target)
    results = {}
    violations = []

    for name, requirements in contract["functions"].items():
        maximum = requirements["max_instructions"][architecture]
        parsed = functions.get(name)
        if parsed is None:
            violations.append("missing function: {0}".format(name))
            results[name] = {
                "present": False,
                "instruction_count": 0,
                "max_instructions": maximum,
                "calls": [],
                "back_edges": [],
            }
            continue

        count = len(parsed["mnemonics"])
        calls = parsed["calls"]
        back_edges = parsed.get("back_edges", [])
        results[name] = {
            "present": True,
            "instruction_count": count,
            "max_instructions": maximum,
            "calls": calls,
            "back_edges": back_edges,
        }

        if "max_stack_store_bytes" in requirements:
            stack_limit = requirements["max_stack_store_bytes"]
            stored = stack_store_bytes(parsed["instructions"], architecture)
            results[name].update(stack_store_bytes=stored, max_stack_store_bytes=stack_limit)
            if stored > stack_limit:
                violations.append(
                    "{0}: {1} stack store bytes exceeds budget {2}".format(name, stored, stack_limit)
                )

        if count == 0:
            violations.append("{0}: no instructions parsed".format(name))
        if count > maximum:
            violations.append(
                "{0}: {1} instructions exceeds budget {2}".format(
                    name, count, maximum
                )
            )
        if requirements.get("forbid_calls", False):
            cold_call_budget = requirements.get("allowed_cold_calls", {}).get(architecture, {})
            disallowed = count_disallowed_calls(calls, cold_call_budget)
            if disallowed:
                violations.append(
                    "{0}: contains {1} out-of-line call/transfer(s)".format(
                        name, disallowed
                    )
                )
        if "max_calls" in requirements and len(calls) > requirements["max_calls"]:
            violations.append(
                "{0}: {1} out-of-line calls exceeds budget {2}".format(
                    name, len(calls), requirements["max_calls"]
                )
            )
        # Call tree inspection already rejects unresolved transfers when enabled.
        if "max_total_instructions" not in requirements and (
            requirements.get("forbid_calls", False) or "max_calls" in requirements
        ):
            for transfer in parsed.get("indirect_transfers", []):
                violations.append(
                    "{0} at line {1}: unresolved indirect transfer: {2}".format(
                        name, transfer["line"], transfer["instruction"]
                    )
                )
        if "max_back_edges" in requirements and len(back_edges) > requirements["max_back_edges"]:
            violations.append(
                "{0}: {1} back edge(s) exceeds budget {2}".format(
                    name, len(back_edges), requirements["max_back_edges"]
                )
            )
        allowed_calls = requirements.get("allowed_call_substrings", [])
        for call in calls:
            if allowed_calls and not any(
                allowed in call["instruction"] for allowed in allowed_calls
            ):
                violations.append(
                    "{0}: unexpected call at line {1}: {2}".format(
                        name, call["line"], call["instruction"]
                    )
                )
        bodies = None
        if "max_total_instructions" in requirements:
            total_maximum = requirements["max_total_instructions"][architecture]
            external_budget = requirements["external_call_budget"][architecture]
            bodies, external_calls = inspect_call_tree(
                name, functions, external_budget, violations, is_macho=is_macho
            )
            total_count = sum(bodies.values())
            results[name].update(
                total_instruction_count=total_count,
                max_total_instructions=total_maximum,
                callee_instruction_counts={symbol: size for symbol, size in bodies.items() if symbol != name},
                external_calls=external_calls,
            )
            if total_count > total_maximum:
                violations.append(
                    "{0}: {1} total instructions exceeds budget {2}".format(name, total_count, total_maximum)
                )
        forbidden = {
            mnemonic.lower()
            for mnemonic in requirements.get("forbidden_mnemonics", {}).get(architecture, [])
        }
        if forbidden:
            checked_symbols = sorted(bodies) if bodies is not None else [name]
            for symbol in checked_symbols:
                for instruction in functions[symbol]["instructions"]:
                    if instruction["mnemonic"] in forbidden:
                        violations.append(
                            "{0}: {1} at line {2}: forbidden instruction: {3}".format(
                                name, symbol, instruction["line"], instruction["instruction"]
                            )
                        )
        forbidden_caller = {
            mnemonic.lower()
            for mnemonic in requirements.get("forbidden_caller_mnemonics", {}).get(architecture, [])
        }
        if forbidden_caller and bodies is not None and len(bodies) > 1:
            for instruction in parsed["instructions"]:
                if instruction["mnemonic"] in forbidden_caller:
                    violations.append(
                        "{0}: {1} at line {2}: forbidden caller instruction: {3}".format(
                            name, name, instruction["line"], instruction["instruction"]
                        )
                    )

    return results, violations


def parse_args(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assembly", required=True, help="compiler-generated assembly")
    parser.add_argument("--contract", required=True, help="JSON contract")
    parser.add_argument("--compiler", required=True, help="compiler version string")
    parser.add_argument("--target", required=True, help="compiler target triple")
    parser.add_argument("--output", required=True, help="machine-readable JSON report")
    return parser.parse_args(argv)


def main(argv=None):
    args = parse_args(argv)
    with open(args.assembly, "r") as assembly_file:
        functions = parse_assembly(assembly_file.read(), target=args.target)
    with open(args.contract, "r") as contract_file:
        contract = json.load(contract_file)

    architecture = normalize_architecture(args.target)
    results, violations = evaluate_contract(
        functions, contract, architecture, target=args.target
    )
    report = {
        "schema_version": 1,
        "status": "fail" if violations else "pass",
        "language_standard": contract["language_standard"],
        "architecture": architecture,
        "compiler": args.compiler,
        "target": args.target,
        "assembly": os.path.basename(args.assembly),
        "functions": results,
        "violations": violations,
    }

    output_dir = os.path.dirname(args.output)
    if output_dir and not os.path.isdir(output_dir):
        os.makedirs(output_dir)
    with open(args.output, "w") as output_file:
        json.dump(report, output_file, indent=2, sort_keys=True)
        output_file.write("\n")

    print("compiler: {0}".format(args.compiler))
    print("target: {0}".format(args.target))
    for name in sorted(results):
        result = results[name]
        summary = "{0}: {1}/{2} instructions, calls={3}, back_edges={4}".format(
            name,
            result["instruction_count"],
            result["max_instructions"],
            len(result["calls"]),
            len(result["back_edges"]),
        )
        if "total_instruction_count" in result:
            summary += ", {0}/{1} total instructions, external calls={2}".format(
                result["total_instruction_count"], result["max_total_instructions"], len(result["external_calls"])
            )
        print(summary)
    if violations:
        for violation in violations:
            print("error: {0}".format(violation), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
