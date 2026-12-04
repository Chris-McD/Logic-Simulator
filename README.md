# Logic Simulator

Logic Simulator is a Qt/C++ desktop application for drawing and simulating
digital logic circuits. You can build circuits from gates and reusable
subcircuits, run a timed simulation that respects gate delays, save your work
to disk and load it again, and edit the same circuit together with other
people in real time. The whole thing is driven by a Qt graphical user
interface, so editing and simulation happen in one window.

## Features

- **Gate and subcircuit editing** — place basic gates, define subcircuits and
  instantiate them in larger designs.
- **Timed, event-driven simulation** — a shared scheduler evaluates components
  and honours per-component delays as signals propagate through nets.
- **Save and load** — persist a circuit to disk and reopen it later.
- **Real-time collaboration** — several people can edit one circuit at once,
  with edits ordered by a server so every window converges on the same circuit.
- **Qt graphical UI** — a drag-and-drop canvas with switches, wires, labels,
  remote cursors and selection locks.

## Install

To be added.

## Architecture

The code is organised into four layers:

- **core** (`src/core/`) — the simulation engine: `Component` and its
  subclasses `Net`, `BasicComponent` and `Circuit`, driven by a `Scheduler`.
- **subcircuit** (`src/core/subcircuit.h`) — a header-only layer for extracting,
  instantiating and cloning subcircuit definitions.
- **network** (`src/network/`) — the collaboration layer: a server that orders
  edits, clients that carry the messages, and the binary wire protocol.
- **UI** (`src/ui/`) — the Qt views, windows and thin wrappers over core types.

The diagram below shows the simulation core and its key relationships:

```mermaid
classDiagram
    class Component {
        +inputs()
        +outputs()
        +evaluate()
        +set(state)
        +reset()
    }
    class Net {
        +drive(index, state)
        +commit()
        +add_driver(component)
        +add_load(component)
    }
    class BasicComponent {
        +evaluate()
        +evaluate_delay(steps)
    }
    class Circuit {
        +add_net()
        +add_input()
        +step()
        +settle()
        +evaluate()
    }
    class Scheduler {
        +step()
        +schedule_eval()
        +schedule_delay()
        +drive()
        +commit_now()
    }
    class Subcircuit {
        +extract()
        +instantiate()
        +clone()
    }
    Component <|-- Net
    Component <|-- BasicComponent
    Component <|-- Circuit
    Circuit "1" *-- "*" Net : owns nets
    Circuit "1" *-- "*" BasicComponent : owns gates
    Circuit "1" *-- "1" Scheduler : shared scheduler
    Circuit "1" *-- "*" Circuit : nested circuits
    Scheduler ..> BasicComponent : evaluates
    Scheduler ..> Net : commits
    Subcircuit ..> Circuit : instantiates into
```

Repository layout:

```
.
├── CMakeLists.txt     # build definition (C++17, Qt6, Catch2)
├── Makefile           # thin CMake/Ninja wrapper
├── Doxyfile           # Doxygen config, output in doc/
├── .clang-format      # clang-format style
├── .clang-tidy        # clang-tidy checks
├── README.md
├── CONTRIBUTING.md
├── NINTODO.md         # pending-task list
├── src/
│   ├── main.cpp
│   ├── core/          # Component, Net, BasicComponent, Circuit, Scheduler, Subcircuit
│   ├── network/       # client, server, protocol
│   ├── save/          # save/load helpers
│   └── ui/            # Qt views/wrappers, launch window, main window, subcircuits
├── tests/             # Catch2 + Qt Test suites
├── doc/               # Doxygen output + networking.md
├── json_creator/      # prototype JSON tooling
└── build/             # generated CMake/Ninja output
```

The UI layer stays deliberately thin: `CircuitScene : Circuit` and
`QtComponent : BasicComponent` derive directly from core types to reuse the
simulation logic, adding only Qt graphics behaviour on top.

## Links

- [Collaboration networking](doc/networking.md) — how real-time editing works
  under the hood.
- [Contributing](CONTRIBUTING.md) — how to build, style and lint the project.
