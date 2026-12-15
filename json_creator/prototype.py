"""Build logisim-save JSON files from a small Python-style circuit description.

Input file:

    subcircuits = {                         # optional
        "Hadder": {
            "inputs":  [("A", (190, 0)), ("B", (190, 70))],
            "outputs": [("Out", (420, 10)), ("Carry", (420, 60))],
            "gates":   [("AND", "and1", (300, 60)), ("XOR", "xor1", (300, 10))],
            "nets":    [("A", "xor1"), ("B", "xor1"), ("xor1", "Out"),
                        ("A", "and1"), ("B", "and1"), ("and1", "Carry")],
        },
    }
    gates = [("SWITCH", "Ain", (160, -50), {"on": True}),
             ("Hadder", "HA1", (280, -40))]
    nets  = [("Ain", "HA1.A")]

Gates are (kind, name, position[, options]). To place a subcircuit, use its
name as the kind. Options override fields of the saved component, e.g.
{"label": "", "facing": "WEST"}; the label defaults to the gate's name.

Nets are (source, destination). Either end can be "name" or "name.pin", where
pin is a number, or a pin label if the gate is a subcircuit. A destination
without a pin gets the next free input. A source without a pin means output 0,
but a subcircuit with several outputs must say which one.
"""
import ast
import json
import sys
from collections import Counter
from itertools import count
from pathlib import Path


def read_circuit(path: str) -> dict:
    circuit = {"subcircuits": {}, "nets": []}
    for node in ast.walk(ast.parse(Path(path).read_text(encoding="utf-8"))):
        if isinstance(node, ast.Assign):
            for target in node.targets:
                if isinstance(target, ast.Name) \
                   and target.id in {"gates", "nets", "subcircuits"}:
                    circuit[target.id] = ast.literal_eval(node.value)

    if "gates" not in circuit:
        raise ValueError(f"No 'gates' list found in {path}")
    return circuit


def build_wires(gates: list, nets: list, subcircuits: dict,
                sub: dict = None) -> list:
    """Resolve nets to wires. sub is the subcircuit being defined, if any."""
    names = Counter(gate[1] for gate in gates)
    index = {gate[1]: i for i, gate in enumerate(gates)}
    ports = {side: [label for label, _ in sub[side]] if sub else []
             for side in ("inputs", "outputs")}
    used = set()     # (gate index, pin) of every gate input already connected
    unpinned = []    # (wire end, pin labels) of destinations without a pin

    def make_end(comp: int, pin: int, side: str, is_port: bool) -> dict:
        end = {"comp": comp, "pin": pin}
        # "output" says which list the pin is in, not which way the wire runs.
        if sub:
            end |= {"output": side == "outputs", "sub_pin": is_port}
        return end

    def resolve(endpoint: str, side: str) -> dict:
        """side is the gate pins to search: a source is a gate *output*, or an
        *input* port of the subcircuit being defined, and vice versa."""
        port_side = "inputs" if side == "outputs" else "outputs"
        if endpoint in ports[port_side]:
            if endpoint in names:
                raise ValueError(f"'{endpoint}' is both an {port_side[:-1]} and a gate")
            return make_end(ports[port_side].index(endpoint), 0, port_side, True)

        # Gate names may contain dots, so try the whole endpoint first.
        name, *pin = [endpoint] if endpoint in names else endpoint.rsplit(".", 1)
        if name not in names:
            raise ValueError(f"Net refers to unknown gate '{endpoint}'")
        if names[name] > 1:
            raise ValueError(f"'{name}' is used in a net but names more than one gate")
        comp = index[name]
        kind = gates[comp][0]
        labels = None    # ordinary gates have numbered pins only
        if kind in subcircuits:
            labels = [label for label, _ in subcircuits[kind][side]]

        if pin:
            pin = pin[0]
            if labels and pin in labels:
                pin = labels.index(pin)
            elif pin.isdecimal() and (labels is None or int(pin) < len(labels)):
                pin = int(pin)
            else:
                expected = "a pin number" if labels is None else f"one of {labels}"
                raise ValueError(f"Bad pin in '{endpoint}': expected {expected}")
            if side == "inputs":
                if (comp, pin) in used:
                    raise ValueError(f"Input '{endpoint}' is connected twice")
                used.add((comp, pin))
            return make_end(comp, pin, side, False)

        if side == "outputs" and labels is not None and len(labels) != 1:
            raise ValueError(f"'{endpoint}' needs an output pin, one of {labels}")
        end = make_end(comp, 0, side, False)
        if side == "inputs":
            unpinned.append((end, labels))
        return end

    wires = [{"from": resolve(source, "outputs"), "to": resolve(destination, "inputs")}
             for source, destination in nets]

    # Explicit pins are all claimed now, so fill in the rest in net order.
    for end, labels in unpinned:
        comp = end["comp"]
        end["pin"] = next(pin for pin in count() if (comp, pin) not in used)
        if labels is not None and end["pin"] >= len(labels):
            raise ValueError(f"Too many nets into '{gates[comp][1]}', "
                             f"it only has inputs {labels}")
        used.add((comp, end["pin"]))

    return wires


def build_component(gate: tuple, **fields) -> dict:
    component = {"kind": gate[0], "label": gate[1], **fields}
    for key, value in (gate[3] if len(gate) > 3 else {}).items():
        if key not in component or key in {"kind", "definition"}:
            raise ValueError(f"Gate '{gate[1]}' has no option '{key}'")
        component[key] = value
    return component


def build_gate(gate: tuple, definitions: dict) -> dict:
    fields = {"facing": "EAST", "pos": gate[2]}
    if gate[0] in definitions:
        fields |= {"definition": definitions[gate[0]]}
        return build_component(gate, **fields) | {"kind": "QTCIRCUIT"}
    if gate[0] == "SWITCH":
        fields["on"] = False
    return build_component(gate, **fields)


def build_definition(name: str, sub: dict, subcircuits: dict) -> dict:
    """Build one subcircuit. Its layout differs from the top level's."""
    components = []
    for gate in sub["gates"]:
        if gate[0] in subcircuits:
            raise ValueError(f"'{gate[1]}' is a subcircuit; subcircuits inside "
                             "subcircuits are not supported")
        x, y = gate[2]
        components.append(build_component(gate, state="OFF", x=x, y=y))

    for side in ("inputs", "outputs"):
        labels = [label for label, _ in sub[side]]
        if len(set(labels)) != len(labels):
            raise ValueError(f"Duplicate pin labels in {labels}")

    return {"name": name,
            "components": components,
            **{side: [{"label": label, "x": x, "y": y} for label, (x, y) in sub[side]]
               for side in ("inputs", "outputs")},
            "wires": build_wires(sub["gates"], sub["nets"], {}, sub)}


def build_save_data(circuit: dict) -> dict:
    subcircuits = circuit["subcircuits"]
    definitions = {}
    for name, sub in subcircuits.items():
        if missing := {"inputs", "outputs", "gates", "nets"} - sub.keys():
            raise ValueError(f"Subcircuit '{name}' is missing {sorted(missing)}")
        try:
            definitions[name] = build_definition(name, sub, subcircuits)
        except ValueError as error:
            raise ValueError(f"In subcircuit '{name}': {error}") from error

    return {"components": [build_gate(gate, definitions) for gate in circuit["gates"]],
            "format": "logisim-save",
            "name": "main",
            "subcircuits": list(definitions.values()),
            "version": 1,
            "wires": build_wires(circuit["gates"], circuit["nets"], subcircuits)}


if __name__ == "__main__":
    if len(sys.argv) < 3:
        print("Usage: python prototype.py <input_file> <output_file>")
        sys.exit(1)

    try:
        # Serialize before opening the output, so a failure can't truncate it.
        text = json.dumps(build_save_data(read_circuit(sys.argv[1])),
                          indent=4, sort_keys=True)
    except (OSError, SyntaxError, ValueError) as error:
        sys.exit(f"Error: {error}")

    Path(sys.argv[2]).write_text(text, encoding="utf-8")
