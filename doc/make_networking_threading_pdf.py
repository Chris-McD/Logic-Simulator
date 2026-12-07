"""Builds doc/networking-and-threading.pdf for the Logic Simulator."""
import sys
from reportlab.lib import colors
from reportlab.lib.enums import TA_CENTER
from reportlab.lib.pagesizes import letter
from reportlab.lib.styles import ParagraphStyle, getSampleStyleSheet
from reportlab.lib.units import inch
from reportlab.graphics.shapes import Drawing, Rect, String, Line, Polygon
from reportlab.platypus import (
    SimpleDocTemplate, Paragraph, Spacer, PageBreak, Table, TableStyle,
    Preformatted, KeepTogether, ListFlowable, ListItem,
)

OUT = sys.argv[1]

INK = colors.HexColor("#1F2933")
MUTED = colors.HexColor("#52606D")
ACCENT = colors.HexColor("#2F6FB3")
ACCENT_LIGHT = colors.HexColor("#E6EFF8")
GREEN = colors.HexColor("#2E7D5B")
GREEN_LIGHT = colors.HexColor("#E5F3EC")
AMBER = colors.HexColor("#B7791F")
AMBER_LIGHT = colors.HexColor("#FBF1DE")
GREY_LIGHT = colors.HexColor("#F2F4F6")
RULE = colors.HexColor("#CBD2D9")

ss = getSampleStyleSheet()
body = ParagraphStyle("body", parent=ss["BodyText"], fontName="Helvetica",
                      fontSize=10, leading=14.2, textColor=INK, spaceAfter=6)
small = ParagraphStyle("small", parent=body, fontSize=8.6, leading=11.5,
                       textColor=MUTED)
cell = ParagraphStyle("cell", parent=body, fontSize=8.8, leading=11.6,
                      spaceAfter=0)
cellb = ParagraphStyle("cellb", parent=cell, fontName="Helvetica-Bold")
h1 = ParagraphStyle("h1", parent=body, fontName="Helvetica-Bold",
                    fontSize=19, leading=24, spaceBefore=4, spaceAfter=10,
                    textColor=INK)
h2 = ParagraphStyle("h2", parent=body, fontName="Helvetica-Bold",
                    fontSize=13.5, leading=18, spaceBefore=14, spaceAfter=6,
                    textColor=ACCENT)
h3 = ParagraphStyle("h3", parent=body, fontName="Helvetica-Bold",
                    fontSize=10.8, leading=14, spaceBefore=9, spaceAfter=4,
                    textColor=INK)
code = ParagraphStyle("code", fontName="Courier", fontSize=8.3, leading=10.6,
                      textColor=INK, backColor=GREY_LIGHT, borderPadding=6,
                      leftIndent=6, rightIndent=6, spaceBefore=4,
                      spaceAfter=10)
caption = ParagraphStyle("cap", parent=small, alignment=TA_CENTER,
                         spaceBefore=2, spaceAfter=10)


def P(t, s=body):
    return Paragraph(t, s)


def C(t):
    return f'<font name="Courier" size="9">{t}</font>'


def bullets(items, style=body):
    return ListFlowable(
        [ListItem(P(i, style), leftIndent=12, value="circle") for i in items],
        bulletType="bullet", start="•", leftIndent=12, bulletFontSize=8,
        spaceAfter=6)


def code_block(text):
    return KeepTogether([Preformatted(text.strip("\n"), code)])


def table(rows, widths, header=True, zebra=True):
    data = [[P(c, cellb if (header and r == 0) else cell) for c in row]
            for r, row in enumerate(rows)]
    t = Table(data, colWidths=widths, repeatRows=1 if header else 0)
    st = [
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LINEBELOW", (0, 0), (-1, -1), 0.4, RULE),
        ("TOPPADDING", (0, 0), (-1, -1), 4),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 4),
        ("LEFTPADDING", (0, 0), (-1, -1), 5),
        ("RIGHTPADDING", (0, 0), (-1, -1), 5),
    ]
    if header:
        st += [("BACKGROUND", (0, 0), (-1, 0), ACCENT_LIGHT),
               ("LINEBELOW", (0, 0), (-1, 0), 0.8, ACCENT)]
    t.setStyle(TableStyle(st))
    return t


def callout(title, text, fill=AMBER_LIGHT, edge=AMBER):
    t = Table([[P(f"<b>{title}</b>", cell)], [P(text, cell)]],
              colWidths=[6.5 * inch])
    t.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, -1), fill),
        ("LINEBEFORE", (0, 0), (0, -1), 3, edge),
        ("LEFTPADDING", (0, 0), (-1, -1), 10),
        ("TOPPADDING", (0, 0), (-1, -1), 4),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 4),
    ]))
    return KeepTogether([Spacer(1, 4), t, Spacer(1, 8)])


# --------------------------------------------------------------------------
# Diagrams
# --------------------------------------------------------------------------
def box(d, x, y, w, h, title, sub=None, fill=ACCENT_LIGHT, edge=ACCENT):
    d.add(Rect(x, y, w, h, rx=6, ry=6, fillColor=fill, strokeColor=edge,
               strokeWidth=1))
    ty = y + h / 2 + (4 if sub else -3)
    d.add(String(x + w / 2, ty, title, fontName="Helvetica-Bold",
                 fontSize=9, fillColor=INK, textAnchor="middle"))
    if sub:
        for i, line in enumerate(sub.split("\n")):
            d.add(String(x + w / 2, ty - 12 - i * 10, line,
                         fontName="Helvetica", fontSize=7.5,
                         fillColor=MUTED, textAnchor="middle"))


def lbl(d, x, y, text, anchor="middle", color=None, size=7.2):
    from reportlab.pdfbase.pdfmetrics import stringWidth
    w = stringWidth(text, "Helvetica", size)
    x0 = x - w / 2 if anchor == "middle" else (x - w if anchor == "end" else x)
    d.add(Rect(x0 - 2, y - 2.5, w + 4, size + 3, fillColor=colors.white,
               strokeColor=None))
    d.add(String(x, y, text, fontName="Helvetica", fontSize=size,
                 fillColor=color or MUTED, textAnchor=anchor))


def arrow(d, x1, y1, x2, y2, label=None, color=INK, both=False, dy=4):
    d.add(Line(x1, y1, x2, y2, strokeColor=color, strokeWidth=1))

    def head(xa, ya, xb, yb):
        import math
        ang = math.atan2(yb - ya, xb - xa)
        s = 6
        p1 = (xb - s * math.cos(ang - 0.4), yb - s * math.sin(ang - 0.4))
        p2 = (xb - s * math.cos(ang + 0.4), yb - s * math.sin(ang + 0.4))
        d.add(Polygon([xb, yb, p1[0], p1[1], p2[0], p2[1]],
                      fillColor=color, strokeColor=color))
    head(x1, y1, x2, y2)
    if both:
        head(x2, y2, x1, y1)
    if label:
        d.add(String((x1 + x2) / 2, (y1 + y2) / 2 + dy, label,
                     fontName="Helvetica", fontSize=7.2, fillColor=MUTED,
                     textAnchor="middle"))


def thread_map():
    d = Drawing(468, 236)
    d.add(Rect(2, 2, 330, 230, rx=8, ry=8, fillColor=None,
               strokeColor=RULE, strokeDashArray=[3, 3]))
    d.add(String(12, 220, "Host's process", fontName="Helvetica-Bold",
                 fontSize=8, fillColor=MUTED))
    box(d, 12, 136, 146, 74, "GUI thread",
        "MainWindow, CircuitScene,\nCircuitSync, CircuitSyncClient\n(handle), simulation passes")
    box(d, 196, 136, 124, 74, "Client thread",
        "CircuitSyncClientWorker\nQWebSocket +\nconnect timer",
        fill=GREEN_LIGHT, edge=GREEN)
    box(d, 196, 14, 124, 74, "Server thread",
        "CircuitSyncServer\nQWebSocketServer,\nall session state",
        fill=GREEN_LIGHT, edge=GREEN)
    box(d, 12, 14, 146, 74, "Simulation pool",
        "ThreadPool::shared()\ncores - 1 workers;\njoins only big passes",
        fill=AMBER_LIGHT, edge=AMBER)
    arrow(d, 158, 173, 196, 173, both=True)
    lbl(d, 177, 180, "queued", size=6.5)
    arrow(d, 85, 136, 85, 88, both=True)
    lbl(d, 91, 109, "fork / join a pass", anchor="start")
    arrow(d, 258, 136, 258, 88, both=True)
    lbl(d, 264, 109, "WebSocket", anchor="start")
    lbl(d, 264, 100, "(localhost)", anchor="start")
    box(d, 352, 136, 112, 74, "Guest's process",
        "same GUI and client\nthreads, no server",
        fill=GREY_LIGHT, edge=MUTED)
    arrow(d, 320, 51, 408, 136, both=True)
    lbl(d, 372, 84, "WebSocket (LAN)", anchor="start")
    return d


def pass_diagram():
    d = Drawing(468, 150)
    y = 60
    box(d, 0, y, 100, 52, "1. Evaluate", "queued components\n(parallel)",
        fill=AMBER_LIGHT, edge=AMBER)
    box(d, 122, y, 100, 52, "Merge", "chunk queues\n(in chunk order)",
        fill=GREY_LIGHT, edge=MUTED)
    box(d, 244, y, 100, 52, "2. Delays", "events due now\n(serial)",
        fill=GREY_LIGHT, edge=MUTED)
    box(d, 366, y, 100, 52, "3. Commit", "dirty nets, queue\nloads (parallel)",
        fill=AMBER_LIGHT, edge=AMBER)
    arrow(d, 100, y + 26, 122, y + 26)
    arrow(d, 222, y + 26, 244, y + 26)
    arrow(d, 344, y + 26, 366, y + 26)
    d.add(Line(416, y, 416, 30, strokeColor=INK))
    d.add(Line(416, 30, 50, 30, strokeColor=INK))
    arrow(d, 50, 30, 50, y)
    d.add(String(233, 16, "next pass (time t+1) until nothing changes "
                 "and nothing is waiting", fontName="Helvetica",
                 fontSize=7.5, fillColor=MUTED, textAnchor="middle"))
    # chunk illustration
    for i in range(4):
        d.add(Rect(4 + i * 23, y + 58, 20, 12, fillColor=AMBER_LIGHT,
                   strokeColor=AMBER, strokeWidth=0.7))
        d.add(String(14 + i * 23, y + 61, f"c{i}", fontName="Helvetica",
                     fontSize=6.5, fillColor=INK, textAnchor="middle"))
    d.add(String(104, y + 61, "contiguous chunks, any thread",
                 fontName="Helvetica", fontSize=7, fillColor=MUTED))
    return d


def conflict_diagram():
    d = Drawing(468, 270)
    A, S, B = 90, 234, 378
    for x, name in ((A, "Alice"), (S, "Server"), (B, "Bob")):
        d.add(Rect(x - 40, 246, 80, 20, rx=4, ry=4, fillColor=ACCENT_LIGHT,
                   strokeColor=ACCENT))
        d.add(String(x, 253, name, fontName="Helvetica-Bold", fontSize=8.5,
                     fillColor=INK, textAnchor="middle"))
        d.add(Line(x, 246, x, 58, strokeColor=RULE, strokeDashArray=[2, 2]))

    def msg(x1, y1, x2, y2, text, color=INK):
        arrow(d, x1, y1, x2, y2, color=color)
        lbl(d, (x1 + x2) / 2, (y1 + y2) / 2 + 4, text, color=color)

    msg(B, 232, S, 214, "Move 42 -> (5,5), seq 7")
    msg(A, 222, S, 198, "Move 42 -> (9,9), seq 3")
    msg(S, 206, B, 186, "Ack 7")
    msg(S, 192, A, 168, "relay Bob's Move (5,5)")
    msg(S, 176, A, 140, "Ack 3")
    msg(S, 168, B, 146, "relay Alice's Move (9,9)")

    def note(x, y, lines, fill, edge):
        w, h = 150, 10 + 10 * len(lines)
        d.add(Rect(x - w / 2, y, w, h, rx=4, ry=4, fillColor=fill,
                   strokeColor=edge, strokeWidth=0.8))
        for i, t in enumerate(lines):
            d.add(String(x, y + h - 13 - i * 10, t, fontName="Helvetica",
                         fontSize=7, fillColor=INK, textAnchor="middle"))
    note(A, 92, ["Bob's move touches key (42, POS),",
                 "still pending for our seq 3:",
                 "skip it. Stays at (9,9)."], AMBER_LIGHT, AMBER)
    note(B, 102, ["Nothing pending on (42, POS):",
                  "apply it. Now at (9,9)."], GREEN_LIGHT, GREEN)
    d.add(String(234, 30, "The server ordered Bob's move first and Alice's "
                 "second, so Alice's write wins on every machine.",
                 fontName="Helvetica", fontSize=7.8, fillColor=MUTED,
                 textAnchor="middle"))
    return d


# --------------------------------------------------------------------------
# Content
# --------------------------------------------------------------------------
story = []

story += [
    Spacer(1, 30),
    P("Logic Simulator", ParagraphStyle("kicker", parent=body,
      fontName="Helvetica-Bold", fontSize=10, textColor=ACCENT)),
    P("Networking and Threading", ParagraphStyle("title", parent=h1,
      fontSize=28, leading=34)),
    P("How real-time collaboration works, and how the simulator, server and "
      "client use multiple threads", ParagraphStyle("sub", parent=body,
      fontSize=12, leading=16, textColor=MUTED)),
    Spacer(1, 4),
    P("December 2026 &middot; covers the <b>multithreading</b> branch",
      small),
    Spacer(1, 18),
]

story += [
    P("Contents", h3),
    table([
        ["1", "The big picture: processes, threads and who owns what"],
        ["2", "Networking: protocol, server, client and CircuitSync"],
        ["3", "Threading: the parallel simulator, the server thread and "
              "the client thread"],
        ["4", "Testing and verification"],
        ["5", "Limitations, rules and future work"],
        ["A", "Source file reference"],
    ], [0.4 * inch, 6.1 * inch], header=False),
    Spacer(1, 14),
]

# 1 ------------------------------------------------------------------------
story += [
    P("1. The big picture", h2),
    P("Collaboration uses a <b>star</b> layout. One person <i>hosts</i>: "
      "their copy of the app starts a <b>CircuitSyncServer</b> and then joins "
      "it over a WebSocket, exactly like everyone else. Guests join the same "
      "server across the network. Every edit goes to the server, which puts "
      "all edits into one global order and passes them on. Because the host "
      "is just another client, there is only one code path for sending and "
      "applying edits."),
    P("With the multithreading work, each process runs up to four kinds of "
      "thread. The GUI thread still owns the scene and the circuit; the "
      "other threads either own a socket or help with a simulation pass and "
      "then hand control back."),
    KeepTogether([thread_map(), Spacer(1, 4), P("Figure 1. Threads in a host process and a guest process. Green "
      "threads own sockets; the amber pool only works while the GUI thread "
      "waits for a pass to finish.", caption)]),
    table([
        ["Thread", "Owns", "Talks to others by"],
        ["GUI (main)", "Windows, CircuitScene (which is also the Circuit), "
         "CircuitSync, the CircuitSyncClient handle",
         "Queued Qt calls to the client thread; fork/join with the pool"],
        ["Client", "CircuitSyncClientWorker: the QWebSocket and connect "
         "timer", "Queued Qt signals back to the GUI thread"],
        ["Server (host only)", "CircuitSyncServer: listening socket, every "
         "collaborator socket, the shared circuit copy, locks",
         "Network only; the GUI reads one atomic counter"],
        ["Simulation pool", "Nothing permanent; borrows chunks of one pass",
         "ThreadPool::run(); the caller blocks until all chunks finish"],
    ], [1.15 * inch, 3.05 * inch, 2.3 * inch]),
]

# 2 ------------------------------------------------------------------------
story += [
    P("2. Networking", h2),
    P("2.1 Design idea: send edits, not circuits", h3),
    P("Collaborators never send the whole circuit while working. Each change "
      "is a small binary <b>Op</b> such as <i>add this component</i>, "
      "<i>move component 42 to (x, y)</i> or <i>wire these two pins</i>. "
      "Components are named by a 64-bit id that is the same on every "
      "machine. Every op <b>sets</b> a value instead of changing it relative "
      "to what was there, so applying the same ops in the same order always "
      "gives the same circuit. The server decides that order."),

    P("2.2 The wire protocol (protocol.h)", h3),
    P(f"Messages are encoded with {C('QDataStream')} (big-endian) and sent "
      "as binary WebSocket frames. Every message starts with a version byte "
      f"({C('K_VERSION = 4')}); any other version is rejected, so mismatched "
      "builds can't corrupt each other's circuits. Messages larger than "
      f"{C('K_MAX_MESSAGE_BYTES')} (8 MiB) are refused, so a bad peer can't "
      "make us buffer gigabytes."),
    code_block("""
message := version:u8  type:u8  body
Ops/Ack := seq:u32  op*
op      := opType:u8  fields...
Welcome := user:u16
Left    := user:u16
Cursor  := user:u16  visible:bool  x:i32  y:i32
Select  := user:u16  nComps:u32  id:u64*  nWires:u32  (comp:u64 pin:u8)*
"""),
    table([
        ["Message", "Direction", "Meaning"],
        ["OPS", "both", "A numbered batch of edits (seq). From the server "
         "it is a relay or a snapshot."],
        ["ACK", "server -> author", "Your batch seq has been put in the "
         "global order."],
        ["WELCOME", "server -> new client", "Your user id for this session."],
        ["CURSOR", "both", "Where a user's mouse is on the canvas."],
        ["SELECT", "both", "What a user has selected; those items are "
         "locked for everyone else."],
        ["LEFT", "server -> clients", "A user left: drop their cursor and "
         "locks."],
    ], [0.9 * inch, 1.35 * inch, 4.25 * inch]),
    Spacer(1, 8),
    table([
        ["Op", "Fields", "Effect"],
        ["RESET", "-", "Delete everything (start of a shared circuit)."],
        ["ADD", "id, kind, nIn, nOut, pos, label, on, facing, negated",
         "Create a component."],
        ["REMOVE", "id", "Delete a component and its wires."],
        ["CONNECT", "out pin, in pin", "Wire them; replaces whatever drove "
         "that input."],
        ["DISCONNECT", "out pin, in pin", "Remove that exact wire."],
        ["MOVE / SET_LABEL / SET_SWITCH / SET_FACING", "id + value",
         "Overwrite one property."],
        ["SET_INPUTS", "id, nIn, negated", "Change input count and inverted "
         "inputs; wires on removed inputs go too."],
    ], [1.75 * inch, 2.25 * inch, 2.5 * inch]),
    P("Presence messages (Welcome, Cursor, Select, Left) are not part of "
      "the circuit: they are never acked, never put in a snapshot, and are "
      "applied the moment they arrive. Clients send Cursor and Select with "
      "user 0; the server fills in the real sender before relaying, so a "
      "client cannot pretend to be someone else.", body),

    P("2.3 The server (server.h / server.cpp)", h3),
    P("The server has four jobs:"),
    bullets([
        "<b>Order every edit.</b> Batches are handled one at a time in "
        "arrival order. This single order is what makes every collaborator "
        "end up with the same circuit.",
        "<b>Ack before relaying.</b> When a batch arrives the server applies "
        "it to its own copy, sends the ACK to the author <i>first</i>, then "
        "relays the ops to everyone else. Because the ack goes out before "
        "anything relayed later, the author can tell which ops from others "
        "were ordered before its batch and which after.",
        "<b>Keep a light copy of the circuit.</b> Just ids, kinds, positions, "
        "labels, facings and wires; no simulation. When someone joins, the "
        "server sends this as one snapshot: a RESET, then ADD for every "
        "component (oldest first), then CONNECT for every wire.",
        "<b>Manage presence and locks.</b> Each socket gets a user id that is "
        "never reused in a session, so a late message about someone who left "
        "can't be mistaken for a newcomer. When two people select the same "
        "item, whoever's SELECT arrives first gets it; the other is told who "
        "holds it and deselects it locally.",
    ]),
    P(f"{C('CircuitSyncServer::apply()')} also validates every op (unknown "
      "ids, bad kinds, pin indexes out of range, more than 64 inputs). An "
      "op that would do nothing is dropped instead of relayed. It must "
      f"accept exactly what {C('CircuitSync::applyRemote()')} can carry "
      "out, or the server's copy would drift from the clients'."),
    callout("Rule",
            f"If you add an OpType, update {C('writeOp/readOp')}, "
            f"{C('writes()/touches()')}, {C('CircuitSyncServer::apply()')} "
            f"and {C('CircuitSync::applyRemote()')} together, and bump "
            f"{C('K_VERSION')}."),

    P("2.4 The client side (client.h and circuitsync.h)", h3),
    P(f"{C('CircuitSyncClient')} only moves bytes: it connects, sends "
      "encoded messages and emits what arrives. It doesn't look inside "
      f"them. {C('CircuitSync')} decides what to send and how to apply what "
      "comes back."),
    P("<b>Outgoing.</b> Every raw scene change (including undo, redo and "
      "file loads) emits a signal that CircuitSync turns into an op. Ops "
      "made in the same event-loop pass are collected by a 0 ms timer and "
      "sent as one numbered batch, so deleting ten components is one "
      "message. Each op's <i>write keys</i> (for example <i>position of "
      "42</i> or <i>driver of input 3 of 17</i>) are recorded as "
      "<b>pending</b> until the batch is acked."),
    P("<b>Incoming.</b> Received ops are applied with the same raw scene "
      "operations, with sending muted so they are not echoed back. While a "
      "mouse button is held, incoming edits wait (retrying every 50 ms) so "
      "a remote delete can't remove a component you are dragging. Presence "
      "skips this queue."),
    P("<b>Conflicts.</b> Our own edits appear instantly, before the server "
      "has ordered them. If an op from someone else touches a key we still "
      "have pending, the server must have ordered it <i>before</i> ours, so "
      "on every other machine ours overwrites it. Skipping it locally gives "
      "the same final result, with no rollback and no resending the whole "
      "circuit."),
    KeepTogether([conflict_diagram(), P("Figure 2. Two people move the same component at once. No locking "
      "or rollback is needed for everyone to agree.", caption)]),
    P("<b>Presence.</b> Cursor positions are sent at most every 33 ms "
      "(about 30 a second). Selection changes are collapsed with a 0 ms "
      "timer, so rubber-band selecting 50 items sends one SELECT."),

    P("2.5 Session lifecycle", h3),
    table([
        ["Step", "What happens"],
        ["Host", f"{C('MainWindow::beginSession')} creates a "
         f"{C('CircuitSyncServerThread')} on the chosen port. If the port "
         "is taken, the user is told why and nothing else starts. The window "
         "shows a LAN address others can type into Join."],
        ["Join", f"{C('CircuitSyncClient::joinSession')} opens "
         "ws://host:port. If nothing answers within 5 seconds, it gives up "
         "with an error rather than waiting forever."],
        ["Joined", "The host shares its circuit (RESET + ADDs + CONNECTs). "
         "Guests receive the snapshot, then WELCOME with their user id, then "
         "everyone's cursors and selections."],
        ["Leave", "The client closes its socket. If the host leaves, the "
         "server is destroyed, which disconnects everyone; the host is asked "
         "to confirm first if others are still connected."],
        ["Error", "Any socket error shows a message and ends the session."],
    ], [0.8 * inch, 5.7 * inch]),
]

# 3 ------------------------------------------------------------------------
story += [
    P("3. Threading", h2),
    P("3.1 The parallel simulator (scheduler.h, thread-pool.h)", h3),
    P("The simulator runs in <b>passes</b>. One Scheduler is shared by a "
      "whole circuit hierarchy, and each pass at time t does three things:"),
    KeepTogether([pass_diagram(), P("Figure 3. One simulation pass. The amber steps are split across "
      "threads when they are large enough.", caption)]),
    P("<b>Why this is safe to split.</b> During step 1 a component only "
      "<i>reads</i> committed net values and <i>writes</i> its own driver "
      "slot on each output net. Two components never write the same slot, "
      "and nothing changes a net's committed value until step 3. During "
      "step 3 each net only reads and writes itself. So the only shared "
      "data is the bookkeeping: the work queues and two flags."),
    table([
        ["Shared thing", "How it is made safe"],
        [f"{C('dirty_')}, {C('next_eval_')}, delay wheel",
         "Each chunk writes to its own <b>Local</b> buffers. After all chunks "
         "finish, the buffers are appended to the real queues in chunk "
         "order."],
        [f"{C('Net::dirty_')} flag", "std::atomic&lt;bool&gt;. A cheap load "
         "first, then exchange(true): when two drivers dirty a net at once, "
         "exactly one of them queues it."],
        [f"{C('Component::evaluation_marker_')}",
         "std::atomic&lt;sim_time_t&gt; with the same load-then-exchange, so "
         "a load shared by two nets committed on different threads is "
         "queued once."],
        ["Net driver slots", "One slot per driver, so concurrent writes "
         "never touch the same element."],
        ["The changed result", "Each chunk sets one atomic&lt;bool&gt; at "
         "most once."],
    ], [1.9 * inch, 4.6 * inch]),
    Spacer(1, 6),
    P("<b>Finding the right buffer.</b> Components call "
      f"{C('scheduler->drive()')} and {C('schedule_delay()')} without "
      "knowing which chunk they are in. A thread-local <i>binding</i> "
      "records which Scheduler and which Local buffer the current thread is "
      "working for. It is keyed by Scheduler, so a different circuit "
      "simulated from inside a chunk still uses its own queues."),
    code_block("""
template <typename Body> void for_each_chunk(std::size_t n, Body&& body)
{
    if (parallel_ && n >= min_batch_) {
        chunks = min(n, pool.size() * 4);         // contiguous ranges
        job = [&](k) { bind(this, &locals_[k]);
                       body(k*n/chunks, (k+1)*n/chunks); unbind(); };
        if (pool.run(chunks, job)) { merge_locals(chunks); return; }
    }
    body(0, n);                                  // small or pool busy
}
"""),
    P("<b>Same results as serial.</b> Net values after every pass are "
      "exactly what a single-threaded run gives. Only the order of items "
      "<i>inside</i> a queue can differ (when a net is dirtied from two "
      "chunks), and no result depends on that order: evaluation reads "
      "only committed values, and resolving a net's slots doesn't depend "
      "on order. The tests check this pass by pass, including evaluation "
      "counts and step() return values."),
    P("<b>When it kicks in.</b> Waking the pool costs a few microseconds, "
      "so a pass is only split if it has at least "
      f"{C('K_PARALLEL_MIN_BATCH = 2048')} items. Measured on a 12-core "
      "machine (optimised build, chains of XOR gates, one row per circuit "
      "width):"),
    table([
        ["Items per pass", "Serial", "Parallel (forced)", "Speed-up"],
        ["256", "14.8 ms", "251.1 ms", "0.06x"],
        ["1,024", "193.9 ms", "259.8 ms", "0.75x"],
        ["2,048", "543.6 ms", "286.1 ms", "1.9x"],
        ["4,096", "1,187 ms", "409.0 ms", "2.9x"],
        ["16,384", "1,685 ms", "347.9 ms", "4.8x"],
        ["65,536", "1,816 ms", "364.7 ms", "5.0x"],
    ], [1.6 * inch, 1.5 * inch, 1.9 * inch, 1.5 * inch]),
    P("The crossover lies between 1,024 and 2,048, which is why the "
      "default threshold is 2,048: smaller circuits, including typical GUI "
      "circuits, never get slower. The speed-up levels off near 5x because "
      "the simulator is limited by memory access rather than arithmetic.",
      body),
    P("Turn it off or tune it per circuit:", body),
    code_block("""
circuit.set_parallel(false);          // always single-threaded
circuit.set_parallel(true, 512);      // split passes of 512+ items
"""),

    P("3.2 The thread pool (thread-pool.h)", h3),
    bullets([
        f"<b>One pool per process.</b> {C('ThreadPool::shared()')} is "
        "created the first time a big pass needs it, with one thread per "
        "core. The caller of run() works too, so it starts cores - 1 "
        "workers. Programs that never simulate a large circuit never start "
        "a thread.",
        "<b>Fork/join.</b> run(chunks, job) posts one job, wakes the "
        "workers, and every thread (including the caller) takes chunk "
        "numbers from a shared atomic counter until none are left. run() "
        "returns only when every worker has checked in for that job.",
        "<b>Never deadlocks.</b> Only one job runs at a time. A second "
        "caller (another circuit on another thread, or a job that asks the "
        "pool for help) is told the pool is busy and does its work "
        "serially. This uses an atomic flag rather than a mutex, so a "
        "thread re-entering run() is safe.",
        "<b>Exceptions.</b> If a chunk throws, the remaining chunks stop "
        "being handed out and the first exception is rethrown in the "
        "caller once every thread has stopped. The pool stays usable.",
    ]),

    P("3.3 What changed in the GUI", h3),
    P(f"Because {C('QtComponent')} <i>is</i> a {C('BasicComponent')} (and "
      f"{C('CircuitScene')} <i>is</i> a {C('Circuit')}), a component's "
      "evaluate() can now run on a pool thread. Qt drawing calls are only "
      f"allowed on the GUI thread, so the {C('update()')} calls were removed "
      f"from {C('QtComponent::evaluate()')} and "
      f"{C('QtCircuit::evaluate()')}. Nothing visible changes: "
      f"{C('CircuitScene::refreshPins()')} already repaints the whole scene "
      "after every run or step."),
    callout("Rules for anyone adding a component type",
            "evaluate() and evaluate_delay() must only read input nets and "
            "write through the Scheduler (drive, schedule_delay). They must "
            "not touch Qt, other components' members, or call commit_now(). "
            "Everything outside step() (set(), reset(), clear(), "
            "wiring changes) must still be called from one thread at a "
            "time."),

    P("3.4 The server thread (serverthread.h)", h3),
    P(f"{C('CircuitSyncServerThread')} runs the server on its own QThread so "
      "that the host's GUI being busy (pasting a large circuit, a long "
      "simulation, a modal dialog) no longer delays everyone else's edits, "
      "acks and cursors."),
    bullets([
        "<b>Built on its thread.</b> A small <i>anchor</i> QObject is moved "
        "to the thread, and the server is constructed inside a blocking "
        "call on it. The server's sockets therefore belong to the server "
        "thread from the start and never cross threads.",
        "<b>Start-up result.</b> The constructor returns only after the "
        "server has tried to listen, so isListening() and errorString() are "
        "final and safe to read on the GUI thread.",
        "<b>Shutdown.</b> The destructor deletes the server on its own "
        "thread (closing every collaborator socket), then quits and joins "
        "the thread. The anchor is deleted as the thread finishes.",
        f"<b>connectionCount()</b> reads a {C('std::atomic&lt;int&gt;')} that the "
        "server updates whenever someone joins or leaves. It is the only "
        "server value the GUI thread reads.",
    ]),

    P("3.5 The client thread (client.h, clientworker.h)", h3),
    P(f"The public API of {C('CircuitSyncClient')} did not change, so "
      "CircuitSync needed no edits and MainWindow only minor ones. "
      "Internally it is split in two:"),
    table([
        ["Part", "Lives on", "Does"],
        ["CircuitSyncClient (handle)", "GUI thread", "joinSession, "
         "leaveSession, sendMessage, inSession; re-emits the worker's "
         "signals"],
        ["CircuitSyncClientWorker", "Client thread", "Owns the QWebSocket "
         "and the 5 s connect timer; sends, receives and frames messages"],
    ], [1.9 * inch, 1.1 * inch, 3.5 * inch]),
    Spacer(1, 6),
    bullets([
        "<b>Ordering.</b> Calls into the worker and signals back out are "
        "queued Qt connections, which keep the order they were made in. "
        "So messages are sent in the order CircuitSync produced them, and "
        "sessionJoined always arrives before the first message.",
        "<b>Attempt numbers.</b> Every joinSession() gets a new number, and "
        "every worker signal carries it. The handle ignores signals from "
        "an older attempt, so cancelling a slow connect and rejoining can "
        "never deliver a stale join, error or message.",
        "<b>inSession()</b> is a plain bool owned by the GUI thread. It "
        "becomes true just before sessionJoined() is emitted and false as "
        "soon as leaveSession() is called or the session ends, matching "
        "the old behaviour that MainWindow and CircuitSync rely on.",
        "<b>Teardown.</b> The worker is deleted on its own thread as the "
        "thread finishes (QThread::finished -> deleteLater), so the socket "
        "is closed on the thread that owns it.",
    ]),
]

# 4 ------------------------------------------------------------------------
story += [
    P("4. Testing and verification", h2),
    table([
        ["Test", "Checks"],
        ["test_thread_pool", "Every chunk runs exactly once (0 to 1,000 "
         "chunks); a job that calls run() is told the pool is busy; an "
         "exception reaches the caller and the pool still works; a "
         "1-thread pool runs everything on the caller."],
        ["test_parallel_matches_serial", "Random 3,000-gate circuits with "
         "feedback loops, shared nets, tri-state drivers and mixed delays. "
         "Parallel (splitting every pass) and serial copies are compared "
         "after every pass, across switch flips and a reset."],
        ["test_parallel_large_adder", "A 1,024-bit ripple-carry adder gives "
         "the same sum and evaluation count with and without threads."],
        ["test_parallel_circuits_on_many_threads", "Four circuits simulated "
         "at once from four threads share the pool and all match a serial "
         "reference."],
        ["network: threaded server and clients...", "Real sockets on "
         "localhost: welcome, late-joiner snapshot, acks, 200 edits arriving "
         "in order, leaving, LEFT notice, server shutdown."],
        ["network: a taken port...", "Port already in use, invalid host "
         "and unreachable host are all reported."],
        ["network: leaving mid-connect...", "A cancelled connect never "
         "reports a join, and the client can join again afterwards."],
    ], [2.3 * inch, 4.2 * inch]),
    Spacer(1, 6),
    P("All 17 core tests pass under AddressSanitizer. The threading tests "
      "also pass under <b>ThreadSanitizer</b> with no data races reported. "
      "The three network tests passed 15 runs in a row."),
]

# 5 ------------------------------------------------------------------------
story += [
    P("5. Limitations, rules and future work", h2),
    bullets([
        "<b>The simulation still runs on the GUI thread.</b> The window "
        "waits while a pass runs; it just finishes sooner on big circuits. "
        "Running it fully in the background would mean separating the "
        "on-screen items from the simulation objects, since today "
        "QtComponent inherits BasicComponent.",
        "<b>Step 2 (delayed events) stays serial.</b> It is usually small; "
        "it could be split the same way if profiling shows a need.",
        "<b>Decoding stays on the GUI thread.</b> The client thread moves "
        "and frames bytes; CircuitSync still decodes them. Decoding large "
        "snapshots on the client thread would need CircuitSync to accept "
        "decoded messages.",
        "<b>Connections are unencrypted</b> (ws://, not wss://) and have no "
        "authentication: anyone who can reach the port can join. Use "
        "sessions on trusted networks only.",
        "<b>Pre-existing test failures.</b> 15 GUI tests fail and the "
        "full GUI suite crashes in CircuitScene::doRemoveComponent on main "
        "as well as on this branch; they are unrelated to this work.",
        "<b>.gitignore.</b> The <i>tests</i> entry ignores new files under "
        "tests/, so tests/tests_gfx_network.cpp needs <i>git add -f</i>.",
    ]),
]

# A ------------------------------------------------------------------------
story += [
    KeepTogether([P("Appendix A. Source file reference", h2),
    table([
        ["File", "Role"],
        ["src/core/thread-pool.h", "Process-wide fork/join pool (new)"],
        ["src/core/scheduler.h", "Pass scheduler; parallel steps 1 and 3, "
         "Local buffers, thread-local binding"],
        ["src/core/net.h, component.h", "Atomic dirty flag and evaluation "
         "marker"],
        ["src/core/circuit.h", "Circuit::set_parallel()"],
        ["src/network/protocol.h/.cpp", "Messages, ops, encoding, conflict "
         "keys"],
        ["src/network/server.h/.cpp", "CircuitSyncServer: ordering, acks, "
         "snapshot, presence, locks"],
        ["src/network/serverthread.h/.cpp", "Runs the server on its own "
         "thread (new)"],
        ["src/network/client.h/.cpp", "GUI-thread handle for the "
         "connection"],
        ["src/network/clientworker.h/.cpp", "Socket owner on the client "
         "thread (new)"],
        ["src/ui/circuitsync/circuitsync.h/.cpp", "Turns scene edits into "
         "ops, applies remote ops, resolves conflicts"],
        ["src/ui/mainwindow/mainwindow.cpp", "Host / join / leave UI"],
        ["tests/tests.cpp", "Thread pool and parallel simulator tests"],
        ["tests/tests_gfx_network.cpp", "End-to-end network tests (new)"],
    ], [2.6 * inch, 3.9 * inch])]),
]


def on_page(canvas, doc):
    canvas.saveState()
    canvas.setFont("Helvetica", 7.5)
    canvas.setFillColor(MUTED)
    canvas.drawString(0.9 * inch, 0.55 * inch,
                      "Logic Simulator - Networking and Threading")
    canvas.drawRightString(letter[0] - 0.9 * inch, 0.55 * inch,
                           f"Page {doc.page}")
    canvas.setStrokeColor(RULE)
    canvas.setLineWidth(0.4)
    canvas.line(0.9 * inch, 0.7 * inch, letter[0] - 0.9 * inch, 0.7 * inch)
    canvas.restoreState()


doc = SimpleDocTemplate(OUT, pagesize=letter, leftMargin=inch,
                        rightMargin=inch, topMargin=0.85 * inch,
                        bottomMargin=0.95 * inch,
                        title="Logic Simulator - Networking and Threading",
                        subject="Collaboration protocol and multithreading")
doc.build(story, onFirstPage=on_page, onLaterPages=on_page)
print("wrote", OUT)
