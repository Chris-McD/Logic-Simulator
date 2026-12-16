/****************************************************************************
 *
 * @file protocol.h
 * @author B. Landis
 * @date 2026-11-16
 *
 * @details
 * The binary messages collaborators exchange (see server.h, circuitsync.h).
 * Instead of the whole circuit, every edit is sent as a small Op: "add this
 * component", "move component 42 to (x, y)", "wire these two pins", ...
 * Components are named by a 64-bit id that is the same on every machine.
 *
 * Every op SETS state (a position, a label, the wire driving an input)
 * rather than changing it relative to what was there, so applying the same
 * ops in the same order always gives the same circuit. The server decides
 * that order.
 *
 * Wire format (QDataStream, big-endian):
 *   message := version:u8  type:u8  body
 *   Ops/Ack := seq:u32  op*
 *   op      := opType:u8  fields (see writeOp() in protocol.cpp)
 *   Welcome := user:u16
 *   Left    := user:u16
 *   Cursor  := user:u16  visible:bool  x:i32  y:i32
 *   Select  := user:u16  nComps:u32  id:u64*  nWires:u32  (comp:u64 pin:u8)*
 * Ops messages carry a batch of ops; Ack messages carry no ops and tell the
 * author that the server has ordered its message number seq.
 *
 * Presence (Welcome/Cursor/Select/Left) is who is in the session, where
 * their mouse is and what they have selected. It is not part of the circuit:
 * it is never acked or put in a snapshot, and clients apply it as soon as it
 * arrives. Clients send Cursor/Select with user 0; the server fills in the
 * sender's id before relaying them.
 *
 ****************************************************************************/
#pragma once

#include <QByteArray>
#include <QDebug>
#include <QHash>
#include <QList>
#include <QLoggingCategory>
#include <QPair>
#include <QPointF>
#include <QString>
#include <cstddef>
#include <optional>
#include <utility>

Q_DECLARE_LOGGING_CATEGORY(lcProto)

namespace proto
{

/****************************************************************************
 * Bumped whenever the wire format changes; other versions are rejected
 ****************************************************************************/
inline constexpr quint8 K_VERSION = 6;

/****************************************************************************
 * Largest message accepted from the network, so a bad peer can't make us
 * buffer gigabytes
 ****************************************************************************/
inline constexpr qint64 K_MAX_MESSAGE_BYTES =
    static_cast<const qint64>(8 * 1024 * 1024);

enum class MsgType : quint8 {
    OPS = 1,     ///< a batch of edits
    ACK = 2,     ///< server -> author: your message `seq` has been ordered
    WELCOME = 3, ///< server -> new client: `user` is your id
    CURSOR = 4,  ///< where `user`'s mouse is (`visible`, `cursor`)
    SELECT = 5,  ///< what `user` has selected (`comps`, `wires`); every
                 ///< item in it is locked for everyone else
    LEFT = 6,    ///< server -> clients: `user` left the session
};

inline bool isPresence(MsgType t)
{
    return t >= MsgType::WELCOME;
}

enum class OpType : quint8 {
    RESET,          ///< delete everything
    ADD,            ///< id, kind, nIn, nOut, pos, label, on, facing, negated,
                    ///< def (subcircuits only)
    REMOVE,         ///< id (its wires go with it)
    CONNECT,        ///< out, in (replaces whatever drove `in`)
    DISCONNECT,     ///< out, in
    MOVE,           ///< id, pos
    SET_LABEL,      ///< id, label
    SET_SWITCH,     ///< id, on
    SET_FACING,     ///< id, facing
    SET_INPUTS,     ///< id, nIn, negated (input count and inverted inputs)
    SET_DEFINITION, ///< id, def (a subcircuit instance's gates were edited)
    LIBRARY_SET,    ///< label, def (a library definition was added or
                    ///< edited; upserts it under its name)
    LIBRARY_RENAME, ///< label, new_name (a library definition was renamed)
    LIBRARY_DELETE, ///< label (a library definition was deleted)
};

/****************************************************************************
 * Largest valid facing (Facing::North, see app/qtwrappers/facing.h)
 ****************************************************************************/
inline constexpr quint8 K_MAX_FACING = 3;

/****************************************************************************
 * Most inputs a component can have: one bit each in Op::negated
 ****************************************************************************/
inline constexpr quint8 K_MAX_INPUTS = 64;

/****************************************************************************
 * One pin of one component: (component id, index in its in/out pin list)
 ****************************************************************************/
struct PinRef
{
    quint64 comp = 0;
    quint8 pin = 0;
};

/****************************************************************************
 * One edit. Only the fields listed for its type (see OpType) are used.
 ****************************************************************************/
struct Op
{
    OpType type = OpType::RESET;
    quint64 id = 0;
    quint8 kind = 0; // BasicComponents value
    quint8 nIn = 0;  // pin counts, so the server can check Connect ops
    quint8 nOut = 0;
    QPointF pos;
    QString label;
    QString new_name; // LIBRARY_RENAME: the name `label` is renamed to
    bool on = false;
    quint8 facing = 0;   // Facing value: quarter turns clockwise from East
    quint64 negated = 0; // bit i set: input i is inverted
    QByteArray def;      // subcircuit definition as compact JSON
                         // (subcircuitToBytes()); empty for other kinds
    PinRef out;
    PinRef in;
};

struct Message
{
    Message() = default;
    Message(MsgType type, quint32 seq = 0, QList<Op> ops = {})
        : type(type), seq(seq), ops(std::move(ops))
    {}

    MsgType type = MsgType::OPS;
    quint32 seq = 0; // client -> server: numbers the batch for its Ack
    QList<Op> ops;

    // ----- presence (Welcome, Cursor, Select, Left) -----
    quint16 user = 0;     // who it is about; 0 from a client, set by the server
    bool visible = false; // Cursor: false when the mouse left the canvas
    QPointF cursor;       // Cursor: scene coordinates, whole units
    QList<quint64> comps; // Select: selected component ids
    QList<PinRef> wires;  // Select: selected wires, by the input pin they drive
};

/****************************************************************************
 * @brief Serializes a message for QWebSocket::sendBinaryMessage()
 ****************************************************************************/
QByteArray encode(const Message& msg);

/****************************************************************************
 * @brief Parses a message from the network
 * @return std::nullopt if it is truncated, malformed or another version
 ****************************************************************************/
std::optional<Message> decode(const QByteArray& bytes);

// ----- Conflict keys ------------------------------------------------------
// Each op writes some pieces of state, e.g. Move writes "position of 42".
// A client remembers the keys its unacknowledged ops write; an op from
// someone else that touches one of those keys was ordered BEFORE ours by
// the server, so ours wins and theirs is skipped (see circuitsync.cpp).

enum class Field : quint8 {
    EXISTS,
    POS,
    LABEL,
    SWITCH,
    DRIVER,
    EVERYTHING,
    FACING,
    INPUTS,
    DEFINITION,
    LIBRARY ///< a library definition: the id slot of the key holds
            ///< qHash of its name, so names' conflicts stay apart
};

/// (component id, field << 8 | pin index)
using Key = QPair<quint64, quint16>;

inline Key key(quint64 id, Field f, quint8 pin = 0)
{
    return {id, quint16(quint16(f) << 8 | pin)};
}

/****************************************************************************
 * @brief Keys of the state the op overwrites
 ****************************************************************************/
QList<Key> writes(const Op& op);

/****************************************************************************
 * @brief Keys whose state the op overwrites or depends on (the components
 *        it refers to must exist)
 ****************************************************************************/
QList<Key> touches(const Op& op);

QDebug operator<<(QDebug d, const Op& op);
QDebug operator<<(QDebug d, const Message& msg);

// Logs one message crossing the network. direction example: "client -> (server
// ip)"
void logWire(const char* direction, const QString& peer,
             const QByteArray& bytes);

} // namespace proto
