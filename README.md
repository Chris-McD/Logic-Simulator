<img width="1914" height="1048" alt="image" src="https://github.com/user-attachments/assets/d41a89a0-dcbb-4538-b0f3-8c980642fc9d" />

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

## Controls

The same reference is available in the app under **Help > Controls**.

### Mouse and keyboard on the canvas

| Action | How |
| --- | --- |
| Zoom | Mouse wheel (zooms around the cursor), or `+` / `-` |
| Pan | Drag with the middle mouse button, or arrow keys |
| Wire two pins | Left-drag from a pin to another pin and release to connect |
| Move components | Drag a selected component; the whole selection moves as one undoable step |
| Toggle a switch | Click the switch body |
| Fit the view | `F`, or the Fit toolbar button |
| Delete the selection | `Delete` or `Backspace`, or the Delete toolbar button |

### Component library

- **Drag** a library entry onto the canvas to place it under the cursor.
- **Double-click** an entry, or select it and press `Enter`, to place it in
  the middle of the view.
- The **filter field** narrows the list of components.
- Right-click a Circuits entry: **Rename**, **Delete** or **Edit definition**.
  Rename rejects a name that already exists; Delete asks for confirmation and
  leaves existing instances untouched; Edit definition opens the library
  definition as a drill-down level.

### Context menus

- Right-click a component: **Rename**, **Properties...**
- Right-click a selection: **Create Subcircuit**
- Right-click a subcircuit instance or its pin: **Edit instance** — opens
  the instance's definition as a drill-down level.
- Right-click a top-level subcircuit whose name is in the library:
  **Edit instance** and **Edit definition** — the definition level edits the
  library entry and fans the edit out to every non-diverged instance.

### Subcircuit drill-down

- **Edit instance** / **Edit definition** open a level scene showing the
  definition's content.
- The **breadcrumb** trail at the top-left shows the path; clicking a crumb
  exits every level above it, applying the edits as one undo step.
- **Esc** exits one level, applying its edits.

### Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+N` | New project |
| `Ctrl+O` | Open project |
| `Ctrl+S` | Save project |
| `Ctrl+Q` | Quit |
| `Ctrl+Z` | Undo |
| `Ctrl+Y` | Redo |
| `Ctrl+A` | Select all |
| `Ctrl+X` | Cut selection |
| `Ctrl+C` | Copy selection |
| `Ctrl+V` | Paste |
| `Ctrl+E` | Toggle AutoRun |
| `F5` | Run the simulation |
| `F10` | Step the simulation |
| `Ctrl+Shift+R` | Reset the simulation; simulation time resets to 0 |
| `Delete` / `Backspace` | Delete the selection |
| `Esc` | Exit the current subcircuit level, applying its edits |
| `F` | Fit the view |
| `+` / `-` | Zoom in / out |
| `← / → / ↑ / ↓` | Pan the view |
| `Alt+L` | Show or hide the Components dock |
| `Alt+Enter` | Show or hide the Properties panel |
| `Enter` (in the library) | Place the selected component |

### Menus, toolbar and panels

- **Menus**: File, Edit, Collaborate, View, Simulator and Help.
- **Toolbar**: Open, Save, buttons for Input, Output and the gates (NOT,
  AND, OR, XOR, NAND, NOR), plus Delete, Clear, Fit and Select All.
  Subcircuits are placed from the Circuits folder in the Components
  dock: double-click or Enter places, dragging onto the canvas drops
  at the cursor.
- **Panels**: the Components and Properties docks can be shown or hidden
  from the View menu (`Alt+L`, `Alt+Enter`); the status bar shows the
  simulation and session state.
- **Launch window**: start a new project, open a saved one, collaborate or
  open the demo circuit; recent projects open with a double-click.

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
├── src/
│   ├── main.cpp
│   ├── core/          # Component, Net, BasicComponent, Circuit, Scheduler, Subcircuit
│   ├── network/       # client, server, protocol
│   ├── save/          # save/load helpers
│   └── ui/            # Qt views/wrappers, launch window, main window, subcircuits
├── tests/             # Catch2 + Qt Test suites
├── doc/               # Doxygen output + networking.md
└── json_creator/      # prototype JSON tooling
```

The UI layer stays deliberately thin: `CircuitScene : Circuit` and
`QtComponent : BasicComponent` derive directly from core types to reuse the
simulation logic, adding only Qt graphics behaviour on top.

Full documentation: https://chris-mcd.github.io/Logic-Simulator/

## Links

- [Collaboration networking](doc/networking.md) — how real-time editing works
  under the hood.
- [Contributing](CONTRIBUTING.md) — how to build, style and lint the project.

> [!NOTE]
> We used AI on this project to generate:
> - Boilerplate
> - Documentation
> - Tests
>
> However, the design and project architecture was created entirely 
> by us (Chris, Landis, Ninjune)
