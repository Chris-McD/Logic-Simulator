import ast
import json
import sys
from pathlib import Path

def get_raw_data(input_file_name: str) -> dict:
    ret = {}
    file_path = Path(input_file_name)
    if not file_path.exists():
        raise FileNotFoundError(f"Input file not found at: {input_file_name}")

    tree = ast.parse(file_path.read_text(encoding="utf-8"))
    for node in ast.walk(tree):
        if isinstance(node, ast.Assign):
            for target in node.targets:
                if isinstance(target, ast.Name) \
                   and target.id in {"gates", "nets"}:
                    ret[target.id] = ast.literal_eval(node.value)
                    
    return ret


def create_pin_dict(gates: list) -> dict:
    ret = {}
    for gate in gates:
        ret[gate[1]] = 0

    return ret


def get_gate_pos(gates: list, gate_label: str) -> int:
    for i, gate in enumerate(gates):
        if gate_label == gate[1]: return i
        
    return -1


def build_net_data(components: dict) -> list:
    current_pin = create_pin_dict(components["gates"])
    ret = []
    
    for net in components["nets"]:
        ret.append({"from": {"comp": get_gate_pos(components["gates"], net[0]),
                             "pin": 0},
                    "to": {"comp": get_gate_pos(components["gates"], net[1]),
                           "pin": current_pin[net[1]]}
                    })
        current_pin[net[1]] += 1

    return ret


def build_gate_data(gates: list) -> list:
    ret = []
    for gate in gates:
        ret.append({"kind": gate[0],
                    "label": gate[1],
                    "on": False,
                    "pos": gate[2]})

    return ret


if __name__ == '__main__':
    if len(sys.argv) < 3:
        print("Usage: python prototype.py <input_file> <output_file>")
        sys.exit(1)

    input_file_name = sys.argv[1]
    output_file_name = sys.argv[2]

    components = get_raw_data(input_file_name)
    
    data = {"components": build_gate_data(components["gates"]),
            "format": "logisim-save",
            "name": "main",
            "version": 1,
            "wires" : build_net_data(components)}
    
    with open(output_file_name, "w") as file:
        json.dump(data, file, indent=4)
