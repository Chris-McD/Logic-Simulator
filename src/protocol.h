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
 *   message := version:u8  type:u8  seq:u32  op*
 *   op      := opType:u8  fields (see writeOp() in protocol.cpp)
 * Ops messages carry a batch of ops; Ack messages carry no ops and tell the
 * author that the server has ordered its message number seq.
 *
 ****************************************************************************/
#pragma once

#include <optional>

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QPair>
#include <QPointF>
#include <QString>
#include <QDebug>
#include <QLoggingCategory>

Q_DECLARE_LOGGING_CATEGORY(lcProto)

namespace proto
{

/****************************************************************************
 * Bumped whenever the wire format changes; other versions are rejected
 ****************************************************************************/
inline constexpr quint8 kVersion = 1;

/****************************************************************************
 * Largest message accepted from the network, so a bad peer can't make us
 * buffer gigabytes
 ****************************************************************************/
inline constexpr qint64 kMaxMessageBytes = 8 * 1024 * 1024;

enum class MsgType : quint8
{
    Ops = 1,   ///< a batch of edits
    Ack = 2,   ///< server -> author: your message `seq` has been ordered
};

enum class OpType : quint8
{
    Reset,       ///< delete everything
    Add,         ///< id, kind, nIn, nOut, pos, label, on
    Remove,      ///< id (its wires go with it)
    Connect,     ///< out, in (replaces whatever drove `in`)
    Disconnect,  ///< out, in
    Move,        ///< id, pos
    SetLabel,    ///< id, label
    SetSwitch,   ///< id, on
};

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
    OpType type = OpType::Reset;
    quint64 id = 0;
    quint8 kind = 0;     // BasicComponents value
    quint8 nIn = 0;      // pin counts, so the server can check Connect ops
    quint8 nOut = 0;
    QPointF pos;
    QString label;
    bool on = false;
    PinRef out;
    PinRef in;
};

struct Message
{
    MsgType type = MsgType::Ops;
    quint32 seq = 0;     // client -> server: numbers the batch for its Ack
    QList<Op> ops;
};

/****************************************************************************
 * @brief Serializes a message for QWebSocket::sendBinaryMessage()
 ****************************************************************************/
QByteArray encode(const Message &msg);

/****************************************************************************
 * @brief Parses a message from the network
 * @return std::nullopt if it is truncated, malformed or another version
 ****************************************************************************/
std::optional<Message> decode(const QByteArray &bytes);

// ----- Conflict keys ------------------------------------------------------
// Each op writes some pieces of state, e.g. Move writes "position of 42".
// A client remembers the keys its unacknowledged ops write; an op from
// someone else that touches one of those keys was ordered BEFORE ours by
// the server, so ours wins and theirs is skipped (see circuitsync.cpp).

enum class Field : quint8 { Exists, Pos, Label, Switch, Driver, Everything };

/// (component id, field << 8 | pin index)
using Key = QPair<quint64, quint16>;

inline Key key(quint64 id, Field f, quint8 pin = 0)
{
    return Key(id, quint16(quint16(f) << 8 | pin));
}

/****************************************************************************
 * @brief Keys of the state the op overwrites
 ****************************************************************************/
QList<Key> writes(const Op &op);

/****************************************************************************
 * @brief Keys whose state the op overwrites or depends on (the components
 *        it refers to must exist)
 ****************************************************************************/
QList<Key> touches(const Op &op);

QDebug operator<<(QDebug d, const Op &op);
QDebug operator<<(QDebug d, const Message &msg);

// Logs one message crossing the network. direction example: "client -> (server ip)"
void logWire(const char *direction, const QString &peer, const QByteArray &bytes);

}
