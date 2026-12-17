# Collaboration Networking {#networking}

This page explains how several people edit one circuit at the same time.
It covers the whole path an edit takes, from a click in one window to the
scene in every other window, and how the program keeps everyone's circuit
the same when two people edit the same thing at once.

The code lives in five places:

| File | Class | Job |
|------|-------|-----|
| `src/network/protocol.h/.cpp` | `proto::` | The binary messages and how they are encoded |
| `src/network/server.h/.cpp` | `CircuitSyncServer` | Orders every edit, relays it, keeps a copy of the circuit for new joiners, hands out locks |
| `src/network/client.h/.cpp` | `CircuitSyncClient` | One WebSocket to the server. Moves bytes; never looks inside them |
| `src/ui/circuitsync/` | `CircuitSync` | Turns scene changes into ops, applies ops from others, resolves conflicts, shares subcircuit library mutations, sends cursors and selections |
| `src/ui/launchwindow/collabdialog/`, `src/ui/mainwindow/` | `CollabDialog`, `MainWindow` | The Host/Join window and starting/ending a session |

`src/core/net.h` is **not** part of this. A `Net` there is a simulated wire
between components.

---

## 1. The big picture

```
          Host's computer                         Another computer
 +-----------------------------------+     +-----------------------------------+
 | MainWindow                        |     | MainWindow                        |
 |   CircuitScene <-> CircuitSync    |     |   CircuitScene <-> CircuitSync    |
 |                         |         |     |                         |         |
 |                CircuitSyncClient  |     |                CircuitSyncClient  |
 |                         |         |     |                         |         |
 |          ws://localhost |         |     +-------------------------|---------+
 |                         v         |                               |
 |                CircuitSyncServer <-------- ws://<host LAN ip>:12345 
 +-----------------------------------+
```

* The session is a **star**. One process runs `CircuitSyncServer`; everyone,
  **including the host**, talks to it through a `CircuitSyncClient`. The
  host's window is just another client that happens to connect to
  `localhost`, so there is one code path for every user.
* The transport is plain WebSockets (`QWebSocketServer` in
  `NonSecureMode`, URL `ws://host:port`). Every message is one binary
  WebSocket frame, so there is no framing code to write: one frame is one
  `proto::Message`.
* The default port is `12345` (`CollabDialog::K_DEFAULT_PORT`). The server
  listens on every interface (`QHostAddress::Any`).
* Nothing is encrypted or authenticated. Anyone who can reach the port can
  join. It is meant for a LAN or a lab.

### Edits are sent, not circuits

The circuit is never resent whole after it changes. Every change is a small
**op**: "add component 42 here", "move 42 to (120, 80)", "wire 42's output 0
to 77's input 1". Ops are tiny, and because every component has a 64-bit id
that is the same on every machine, an op means the same thing everywhere.

The only time a whole circuit is sent is when someone joins: the server
sends them a **snapshot**, which is itself just a list of ops (a `Reset`,
then an `Add` for each component, then a `Connect` for each wire).

---

## 2. Starting and ending a session

All of this is in `MainWindow` (`mainwindow.cpp`, "Collaboration" section).

**Hosting** (`beginSession` with `SessionRole::Host`)

1. Create a `CircuitSyncServer` on the chosen port. If it can't listen
   (port in use, etc.) show the error and stop.
2. Find the first non-loopback IPv4 address and show it in the status bar
   (`Hosting at 192.168.1.20:12345`), so the host knows what to tell others.
3. Join our own server: `syncClient->joinSession("localhost", port)`.
4. When the connection opens (`onSessionJoined`), call
   `CircuitSync::shareCircuit()`. This sends a `Reset` plus `Add`/`Connect`
   ops for everything on the host's canvas. The server's circuit starts
   empty (`has_circuit_ == false`); this is how it learns the host's
   circuit, and it is what later joiners receive.

**Joining** (`SessionRole::Join`)

1. `CollabDialog` accepts `192.168.1.20`, `localhost`, `ws://host`,
   or `host:4000`. A port typed in the address wins over the spin box.
2. `CircuitSyncClient::joinSession` opens `ws://host:port`. A 5 second
   timer (`CircuitSyncClient::K_CONNECT_TIMEOUT_MS`) aborts the attempt if nothing answers,
   because a wrong address can leave the socket "connecting" forever with
   no error.
3. On connect, the server sends the snapshot (if the host has shared yet),
   then a `Welcome` with the joiner's user id, then everyone's last cursor
   and current selection.

**Leaving**

* A joiner just closes its socket. The server tells everyone else with a
  `Left` message, frees the joiner's locks and forgets its cursor.
* If the **host** leaves, the server object is deleted, which disconnects
  everyone. The session is over. `confirmLeaveSession` warns the host first
  if others are still connected.
* `CircuitSync::reset()` throws away all session state on our side (pending
  ops, queued messages, remote cursors, locks). The circuit itself stays.

---

## 3. The wire format (`protocol.h`)

Messages are written with `QDataStream` (Qt 6.0 stream version,
big-endian).

```
message := version:u8  type:u8  body

Ops / Ack := seq:u32  op*
Welcome   := user:u16
Left      := user:u16
Cursor    := user:u16  visible:bool  x:i32  y:i32
Select    := user:u16  nComps:u32  id:u64*  nWires:u32  (comp:u64 pin:u8)*
```

* `version` is `proto::K_VERSION` (currently **6**). A message with any
  other version is rejected, so **bump it whenever the format changes**.
* Messages larger than `proto::K_MAX_MESSAGE_BYTES` (8 MiB) are refused by the socket
  before they are read.
* `decode()` checks every list count against the size of the message, so a
  bad count can't make it allocate a huge list. Truncated or unknown data
  makes it return `std::nullopt`, and the receiver ignores the message.

### Message types

| Type | Direction | Meaning |
|------|-----------|---------|
| `Ops` (1) | both | A batch of edits. From a client it carries a `seq` number |
| `Ack` (2) | server → author | "Your batch `seq` has been ordered." No ops |
| `Welcome` (3) | server → new client | "Your user id is `user`" |
| `Cursor` (4) | both | Where `user`'s mouse is, or that it left the canvas |
| `Select` (5) | both | What `user` has selected. Those items are locked for everyone else |
| `Left` (6) | server → clients | `user` left the session |

Types 3 to 6 are **presence** (`proto::isPresence`). Presence is not part of
the circuit: it is never acked, never put in a snapshot, and is applied the
moment it arrives. Clients send `Cursor` and `Select` with `user = 0`; the
server fills in the real id before relaying, so a client can't pretend to
be someone else.

### Ops

Every op **sets** a value rather than changing it relative to what was
there ("move to (x, y)", not "move by (dx, dy)"). That is what makes
ordering enough to keep everyone in sync: the same ops in the same order
always give the same circuit.

| `OpType` | Fields | Effect |
|----------|--------|--------|
| `Reset` | — | Delete everything |
| `Add` | `id kind nIn nOut x y label on facing negated` | Create a component |
| `Remove` | `id` | Delete a component and its wires |
| `Connect` | `out(comp,pin) in(comp,pin)` | Wire an output to an input, replacing whatever drove that input |
| `Disconnect` | `out in` | Remove that wire |
| `Move` | `id x y` | Set position |
| `SetLabel` | `id label` | Set label (UTF-8) |
| `SetSwitch` | `id on` | Set a switch on/off |
| `SetFacing` | `id facing` | Set rotation (0..3, quarter turns clockwise from East) |
| `SetInputs` | `id nIn negated` | Set input count and which inputs are inverted (bit *i* = input *i*) |
| `SetDefinition` | `id def` | Replace one subcircuit instance's definition |
| `LibrarySet` | `label def` | Add or replace a library definition named `label` |
| `LibraryRename` | `label new_name` | Rename a library definition; a taken `new_name` is overwritten |
| `LibraryDelete` | `label` | Forget a library definition |

A wire is named by the **input pin it drives**, because an input has at
most one driver. That is why `Connect` "replaces" and why `Select` lists
wires as `(comp, pin)` of the input end.

### Component ids

`CircuitScene` gives each new component a `netId()` made of a random
32-bit number picked once per run (high half, low bit forced on so it is
never 0) and a counter (low half). Two people adding components at the same
moment will not pick the same id, so `Add` never needs the server to hand
out ids. Remote components keep the id from the `Add` op (`setNetId`).

---

## 4. Sending an edit

`CircuitSync` listens to the `CircuitScene` signals that fire on every raw
change: `componentAdded`, `componentRemoved`, `wireConnected`,
`wireDisconnected`, `componentMoved`, `labelChanged`, `facingChanged`,
`inputsChanged`, `switchChanged`, `circuitReset`. These fire for normal
edits, undo/redo and file loads alike, so all of them are shared without
any special cases.

```
user action
   -> CircuitScene raw op (doAddComponent, doConnect, ...)
   -> signal
   -> CircuitSync::onXxx() builds a proto::Op
   -> queueOp(): append to `outgoing`, mark its keys pending, start flushTimer (0 ms)
   -> ... the rest of this event-loop pass adds more ops ...
   -> flush(): seq = ++lastSeq, remember keys in inFlight[seq], send one Ops message
```

The 0 ms `flushTimer` means everything one user action produces (deleting
ten selected components, pasting, loading a file) goes out as **one**
message with one sequence number.

`queueOp` does nothing when `sending()` is false: when we are not in a
session, or while we are applying someone else's op (`applyingRemote`).
The second case stops remote edits from being echoed back to the server.

---

## 5. What the server does with it

`CircuitSyncServer::onMessageReceived`:

1. Decode. `Cursor`/`Select` go to `onPresence` (section 7). Anything that
   isn't a valid `Ops` message is logged and dropped.
2. Run each op through `apply()`, which updates the server's own copy of the
   circuit. An op that does nothing there (names a deleted component, a pin
   that doesn't exist, an unknown kind, a facing over 3, more than 64
   inputs, a component wired to itself...) is **dropped** and not relayed.
3. Send `Ack(seq)` to the author.
4. Relay the surviving ops, as one `Ops` message, to everyone else.

Because Qt runs all of this on one thread, messages are handled one at a
time. **The order in which the server handles batches is the official
order of the session.** Every client receives other people's batches in
that order, because a WebSocket delivers frames in order.

The server's copy of the circuit holds only what is needed to rebuild it:
each component is stored as the `Add` op that would recreate it (kept up to
date by `Move`, `SetLabel`, ...), the ids in creation order, and a map
from each input pin to the output pin driving it. There is no simulation on
the server.

> **Rule:** `CircuitSyncServer::apply()` and `CircuitSync::applyRemote()`
> must accept exactly the same ops. If the server keeps an op the clients
> ignore (or the other way round), the server's snapshot drifts away from
> what people see, and the next person to join gets a different circuit.
> Change them together. One example already in the code: when `SetInputs`
> removes inputs, clients drop the wires on those inputs without sending a
> `Disconnect`, so the server drops them too.

---

## 6. Receiving edits and resolving conflicts

### The problem

We apply our own edits **immediately**, so the canvas never lags. But the
server hasn't ordered them yet. Suppose Alice and Bob both drag component 42
at the same moment:

```
Alice: Move 42 -> (100, 0)      Bob: Move 42 -> (0, 100)
```

The server gets Bob's first, then Alice's. The official order is
`Bob, Alice`, so the right final answer is **(100, 0)** everywhere.

* Bob's window: he applied his own move, then receives Alice's. Applying it
  gives (100, 0). Correct.
* Alice's window: she applied her own move, then receives **Bob's**, which
  was ordered *before* hers. Applying it would give (0, 100). Wrong.

### The fix: pending keys

Each op writes some pieces of state, called **keys**
(`proto::writes(op)`). A key is `(component id, field, pin)`, for example
"position of 42" or "driver of 77's input 1". `Reset` writes a special
`Everything` key.

`CircuitSync` keeps:

* `pending` — key → how many of our not-yet-acked ops write it.
* `inFlight` — seq → the keys that batch wrote, to undo the count on `Ack`.

When an op from someone else arrives, `isPending()` checks
`proto::touches(op)`: the keys it writes **plus** the keys it depends on
(the components it names must exist, and our own pending `Reset` beats
everything). If any of those keys is pending, **the op is skipped.**

Why that is correct: the server sends our `Ack` before it relays anything
handled after our batch. So any op from someone else that reaches us while
our op is still pending was ordered *before* our op. On every other
machine our op is applied after it and overwrites it. Skipping it here gives
the same result without waiting.

In the example, Alice's "position of 42" key is pending when Bob's move
arrives, so she skips it and stays at (100, 0). When her `Ack` arrives the
key is released and later moves from Bob apply normally.

The same rule handles the harder cases:

| Situation | What happens |
|-----------|--------------|
| Bob moves 42 while Alice deletes it | Bob's `Move` touches "42 exists", which Alice has pending, so she skips it. The server drops Bob's later `Move` if Alice's `Remove` came first, or relays it before the `Remove` if not; either way 42 ends up gone everywhere |
| Both wire different outputs into the same input | Both write "driver of that input". The one ordered last wins on every machine |
| Someone opens a file (`Reset` + `Add`s) while we are adding a component | `applyRemoteReset` keeps components whose "exists" key is pending: on the server our `Add` comes after their `Reset`, so the component survives there too |
| Remote `Add` of an id that already exists, or for an invalid kind | Ignored, same as the server |

### Waiting for the mouse

`processIncoming()` does nothing while any mouse button is held, and
retries every 50 ms (`retryTimer`). Otherwise a remote `Remove` could
delete the component the user is in the middle of dragging. Messages are
queued in `incoming` and applied in arrival order once the button is up.
Presence messages skip this queue.

### Applying

`applyRemote()` calls the same raw scene operations local edits use
(`doAddComponent`, `doConnect`, `doDragComponent`, ...), with
`applyingRemote` set so nothing is sent back. Afterwards
`remoteEditsApplied` is emitted, which `MainWindow` uses to recount labels.

When a remote edit deletes components, **our undo history is cleared**
(`removeRemote`). Undo commands may point at the deleted objects, and the
remote user's own undo will re-add them under the same id, so our history
can't safely keep them. Loading a file clears history for the same reason.

---

## 7. Presence: user ids, cursors and selection locks

### User ids and colors

The server gives each connection a `quint16` id, counting up from 1, and
never reuses one within a session (so a late message about someone who left
can't be mistaken for a newcomer). `0` means "not set".

`CircuitSync::userColor(user)` turns an id into a color by stepping around
the hue wheel by the golden ratio. It needs no coordination: every machine
computes the same color for the same user, and consecutive ids are far
apart. The status bar shows `You are User N` once the `Welcome` arrives.

### Cursors

`CircuitView` reports `cursorMoved` / `cursorLeft`. `CircuitSync`:

* rounds the position to whole scene units and ignores moves smaller than
  that;
* sends the first change at once, then at most one `Cursor` every 33 ms
  (`kCursorIntervalMs`, about 30 a second), always with the latest position.

The server remembers each user's last `Cursor` message so it can send it to
newcomers, and relays it to the others. Remote cursors are drawn by
`CircuitView::setRemoteCursor`. `Cursor` messages are left out of the debug
log because there are so many of them.

### Selection locks

Whatever another user has selected is **locked** for you: drawn in their
color and impossible to select or move.

1. Whenever our selection changes, a 0 ms `selectTimer` sends one `Select`
   with where the selection ended up (a rubber band changes the selection
   many times in one pass).
2. The server releases everything that user held, then grants each
   requested component/wire **that nobody else holds** (`comp_owner_`,
   `wire_owner_`). First `Select` to arrive wins.
3. It relays only the **granted** part to the others. It does not reply to
   the sender.
4. Every receiver calls `CircuitScene::setRemoteSelection(user, color,
   comps, wires)`. If we had something selected that another user now
   holds, it is deselected on our side.

If two people select the same gate at once, the loser finds out when the
winner's `Select` arrives and the gate is deselected on their screen.

Locks are stored **by id**, not by graphics item, so they still apply to
components and wires created later by remote edits or undo/redo. A `Left`
message (or the session ending) unlocks everything that user held.

---

## 8. A full example

Alice hosts, Bob joins, Bob adds an AND gate and wires a switch to it.

```
Alice (host)                    Server                          Bob
------------                    ------                          ---
joinSession(localhost) ----->   user 1
<- Welcome(1)
shareCircuit():
Ops seq=1 [Reset, Add sw#A] ->  apply, has_circuit_ = true
<- Ack(1)
                                <-----  connect                 joinSession(192.168.1.20)
                                user 2
                                Ops [Reset, Add sw#A]  ------>  applied (snapshot)
                                Welcome(2)             ------>  "You are User 2"
                                Cursor(1), Select(1)   ------>  Alice's cursor shown
                                                                adds gate #B, wires #A->#B
                                <------  Ops seq=1 [Add #B, Connect A:0->B:0]
                                apply both
                                Ack(1)                 ------>  pending keys released
<- Ops [Add #B, Connect A:0->B:0]
applied, labels recounted
```

---

## 9. Debugging

`proto::logWire` logs every message crossing the network (except
`Cursor`) under the logging category **`logicsim.proto`**, as decoded ops:

```
client -> 127.0.0.1 41 B: Ops seq=3 (1 ops)
     Move id=13035804012345 pos=QPointF(120,80)
```

Undecodable messages are logged as hex. To turn it off, set the
environment variable:

```
QT_LOGGING_RULES="logicsim.proto.debug=false"
```

Connection events (`Collaborator joined/left`, `Rejected invalid message`)
use plain `qDebug()`.

Things to check when two windows disagree:

* Do `CircuitSyncServer::apply()` and `CircuitSync::applyRemote()` still
  accept the same ops? (section 5)
* Does a new scene change fire one of the signals `CircuitSync` listens to?
  If a change bypasses the `do...` raw operations, it is never sent.
* Is the new op "set", not "change by"? Relative ops break the ordering
  argument.
* Do `proto::writes()` / `proto::touches()` list every piece of state the
  op writes or needs? A missing key means a conflict that is not detected.

---

## 10. Adding a new kind of edit

1. Add a value to the **end** of `proto::OpType` and document its fields.
2. Write and read it in `writeOp()` / `readOp()`, and update the
   `type > quint8(OpType::...)` bound in `readOp()`.
3. Add its keys to `proto::writes()` (and dependencies to `touches()`). Add
   a `Field` if needed.
4. Handle it in `CircuitSyncServer::apply()`, and in `snapshot()` if it is
   state a newcomer needs (usually by storing it on the component's `Add`
   op).
5. Handle it in `CircuitSync::applyRemote()`, using a `CircuitScene` raw
   operation.
6. Emit a scene signal from that raw operation and connect it to a new
   `CircuitSync::onXxx()` that calls `queueOp()`.
7. Add it to `operator<<(QDebug, const Op &)`.
8. **Bump `proto::K_VERSION`**, so old and new builds refuse each other
   instead of misreading each other.

---

## 11. Subcircuit library sync

The library of named subcircuits (the Circuits folder) lives on every
machine, but its mutations travel with the session, so collaborators end
up with the same entries.

### The library ops

Three more `OpType`s ride the `Ops` channel, so they inherit its
ordering, acks and conflict keys for free:

| `OpType` | Fields | Effect on the receiver |
|----------|--------|--------|
| `LibrarySet` | `label def` | Upsert the definition named `label` with the bytes in `def` |
| `LibraryRename` | `label new_name` | Rename the definition; if `new_name` is taken it is overwritten (last-writer-wins) |
| `LibraryDelete` | `label` | Forget the definition |

Their conflict keys are keyed by `qHash` of the definition name: a new
`Field::LIBRARY` in the component-id slot of the key (`proto::writes()`),
so two definitions' conflicts stay apart and a pending local mutation
protects the same name from an earlier-ordered remote one.

`CircuitSync` applies them through its `SubcircuitLibrary`: every
mutation goes through the library API, which fires `on_change`, so the
Circuits dock refills through the existing refresh path. A `CircuitSync`
without a library ignores them. The server keeps no library of its own
to simulate with, but it tracks every ordered mutation in relay order —
a `LibrarySet` upserts the definition it checked parses, a
`LibraryRename` moves the tracked entry under the new name (the
definition follows), a `LibraryDelete` forgets it — and relays all three
unchanged.

Who sends them: the code that initiates a library mutation, after the
local mutation succeeded. The dock's rename and delete handlers in
`MainWindow` call `CircuitSync::sendLibraryRename()` /
`sendLibraryDelete()`; the definition fan-out command
(`ApplySubcircuitEdit`, fed the scene's sync by `CircuitScene`) calls
`CircuitSync::sendLibrarySet()` when its redo replaces the library
entry. `MainWindow` hands `CircuitSync` the view's library, so remote
ops land in the same entries the dock shows. Adding the ops bumped
`K_VERSION` (section 10, step 8): an old peer would drop the whole
batch, not just the unknown ops.

### Replay on join and the session-start push

The join snapshot ends with the tracked entries as `LibrarySet` ops,
after the circuit ops, so a late joiner adopts the library the same way
it adopts the circuit. The snapshot's `Reset` only clears the scene, so
the upserts survive it, and an upsert never removes unknown names:
peer-local entries are left alone. The replay reaches the joiner only,
so existing peers see no churn.

Library work predating a session is invisible to the server — the op
queue drops while a client is not in a session — so the host pushes its
whole library (every `definitions()` entry as a `LibrarySet`) right
after its own session starts. Ordering converges either way: a push
ordered before a join is in that joiner's snapshot; one ordered after
is relayed live to the joiner, now registered.

No new message type is involved: the snapshot stays a list of ops
carrying existing op types, so the wire format does not change and
`K_VERSION` stays (section 10, step 8 bumps it only for format
changes).

### Divergence policy

Instance edits and library edits sync differently, and the two policies
meet in the instance:

* An **instance edit** is a per-instance `SetDefinition`. A peer applies
  a remote one unconditionally — even over an instance that is locally
  diverged — and marks the instance diverged, so the peer's own later
  fan-outs keep what arrived.
* A **definition fan-out** (`LibrarySet` plus one `SetDefinition` per
  rebuilt instance, through the existing `definitionChanged` signal)
  rebuilds the non-diverged instances of the name on each peer; there is
  no separate instance-level protocol for it.
* **Peers may temporarily disagree**: concurrent edits of the same
  definition name, or a rename racing a delete of the same name, can
  leave machines different — a rename is relative to the name it was
  made under, so it cannot be re-ordered like a set. The next mutation
  of the name converges them again.
