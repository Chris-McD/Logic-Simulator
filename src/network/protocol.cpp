/****************************************************************************
 *
 * @file protocol.cpp
 * @author B. Landis
 * @date 2026-11-16
 *
 * @details
 * Implements the binary encoding of collaboration messages. See protocol.h.
 *
 ****************************************************************************/
#include "network/protocol.h"
#include <QDataStream>
#include <QIODevice>

Q_LOGGING_CATEGORY(lcProto, "logicsim.proto", QtDebugMsg)

namespace proto
{
namespace
{

constexpr QDataStream::Version K_STREAM_VERSION = QDataStream::Qt_6_0;

void writePin(QDataStream& s, const PinRef& p)
{
    s << p.comp << p.pin;
}
void readPin(QDataStream& s, PinRef& p)
{
    s >> p.comp >> p.pin;
}

// A library op's conflict key: the definition's name goes in the key's
// component-id slot (qHash of it), so two names' conflicts stay apart
Key libraryKey(const QString& name)
{
    return key(quint64(qHash(name)), Field::LIBRARY);
}

void writeOp(QDataStream& s, const Op& op)
{
    s << quint8(op.type);
    switch (op.type)
    {
    case OpType::RESET: break;
    case OpType::ADD:
        s << op.id << op.kind << op.nIn << op.nOut << op.pos.x() << op.pos.y()
          << op.label.toUtf8() << op.on << op.facing << op.negated << op.def;
        break;
    case OpType::REMOVE: s << op.id; break;
    case OpType::CONNECT:
    case OpType::DISCONNECT:
        writePin(s, op.out);
        writePin(s, op.in);
        break;
    case OpType::MOVE:           s << op.id << op.pos.x() << op.pos.y(); break;
    case OpType::SET_LABEL:      s << op.id << op.label.toUtf8(); break;
    case OpType::SET_SWITCH:     s << op.id << op.on; break;
    case OpType::SET_FACING:     s << op.id << op.facing; break;
    case OpType::SET_INPUTS:     s << op.id << op.nIn << op.negated; break;
    case OpType::SET_DEFINITION: s << op.id << op.def; break;
    case OpType::LIBRARY_SET:    s << op.label.toUtf8() << op.def; break;
    case OpType::LIBRARY_RENAME:
        s << op.label.toUtf8() << op.new_name.toUtf8();
        break;
    case OpType::LIBRARY_DELETE: s << op.label.toUtf8(); break;
    }
}

// false on an unknown op type; truncation shows up in the stream status
bool readOp(QDataStream& s, Op& op)
{
    quint8 type = 0;
    s >> type;
    if (type > quint8(OpType::LIBRARY_DELETE))
        return false;
    op.type = OpType(type);

    double x = 0, y = 0;
    QByteArray label;
    switch (op.type)
    {
    case OpType::RESET: break;
    case OpType::ADD:
        s >> op.id >> op.kind >> op.nIn >> op.nOut >> x >> y >> label >>
            op.on >> op.facing >> op.negated >> op.def;
        break;
    case OpType::REMOVE: s >> op.id; break;
    case OpType::CONNECT:
    case OpType::DISCONNECT:
        readPin(s, op.out);
        readPin(s, op.in);
        break;
    case OpType::MOVE:           s >> op.id >> x >> y; break;
    case OpType::SET_LABEL:      s >> op.id >> label; break;
    case OpType::SET_SWITCH:     s >> op.id >> op.on; break;
    case OpType::SET_FACING:     s >> op.id >> op.facing; break;
    case OpType::SET_INPUTS:     s >> op.id >> op.nIn >> op.negated; break;
    case OpType::SET_DEFINITION: s >> op.id >> op.def; break;
    case OpType::LIBRARY_SET:    s >> label >> op.def; break;
    case OpType::LIBRARY_RENAME:
    {
        QByteArray new_name;
        s >> label >> new_name;
        op.new_name = QString::fromUtf8(new_name);
        break;
    }
    case OpType::LIBRARY_DELETE: s >> label; break;
    }
    op.pos = QPointF(x, y);
    op.label = QString::fromUtf8(label);
    return true;
}

} // namespace

QByteArray encode(const Message& msg)
{
    QByteArray bytes;
    QDataStream s(&bytes, QIODevice::WriteOnly);
    s.setVersion(K_STREAM_VERSION);

    s << K_VERSION << quint8(msg.type);
    switch (msg.type)
    {
    case MsgType::OPS:
    case MsgType::ACK:
        s << msg.seq;
        for (const Op& op : msg.ops)
            writeOp(s, op);
        break;
    case MsgType::WELCOME:
    case MsgType::LEFT:    s << msg.user; break;
    case MsgType::CURSOR:
        s << msg.user << msg.visible << qint32(qRound(msg.cursor.x()))
          << qint32(qRound(msg.cursor.y()));
        break;
    case MsgType::SELECT:
        s << msg.user << quint32(msg.comps.size());
        for (quint64 id : msg.comps)
            s << id;
        s << quint32(msg.wires.size());
        for (const PinRef& p : msg.wires)
            writePin(s, p);
        break;
    }
    return bytes;
}

std::optional<Message> decode(const QByteArray& bytes)
{
    QDataStream s(bytes);
    s.setVersion(K_STREAM_VERSION);

    quint8 version = 0, type = 0;
    Message msg;
    s >> version >> type;
    if (s.status() != QDataStream::Ok || version != K_VERSION ||
        type < quint8(MsgType::OPS) || type > quint8(MsgType::LEFT))
        return std::nullopt;
    msg.type = MsgType(type);

    // A count can't be larger than the bytes left, so a bad one can't make
    // us allocate a huge list
    auto read_count = [&](quint32& n) {
        s >> n;
        return s.status() == QDataStream::Ok && n <= quint32(bytes.size());
    };

    switch (msg.type)
    {
    case MsgType::OPS:
    case MsgType::ACK: s >> msg.seq; break;
    case MsgType::WELCOME:
    case MsgType::LEFT:
        s >> msg.user;
        return s.status() == QDataStream::Ok ? std::optional(msg)
                                             : std::nullopt;
    case MsgType::CURSOR:
    {
        qint32 x = 0, y = 0;
        s >> msg.user >> msg.visible >> x >> y;
        msg.cursor = QPointF(x, y);
        return s.status() == QDataStream::Ok ? std::optional(msg)
                                             : std::nullopt;
    }
    case MsgType::SELECT:
    {
        quint32 n = 0;
        s >> msg.user;
        if (!read_count(n))
            return std::nullopt;
        msg.comps.resize(n);
        for (quint64& id : msg.comps)
            s >> id;
        if (!read_count(n))
            return std::nullopt;
        msg.wires.resize(n);
        for (PinRef& p : msg.wires)
            readPin(s, p);
        return s.status() == QDataStream::Ok ? std::optional(msg)
                                             : std::nullopt;
    }
    }
    if (s.status() != QDataStream::Ok)
        return std::nullopt;

    while (!s.atEnd())
    {
        Op op;
        if (!readOp(s, op) || s.status() != QDataStream::Ok)
            return std::nullopt;
        msg.ops.append(op);
    }
    return msg;
}

QList<Key> writes(const Op& op)
{
    switch (op.type)
    {
    case OpType::RESET: return {key(0, Field::EVERYTHING)};
    case OpType::ADD:
        return {key(op.id, Field::EXISTS),    key(op.id, Field::POS),
                key(op.id, Field::LABEL),     key(op.id, Field::SWITCH),
                key(op.id, Field::FACING),    key(op.id, Field::INPUTS),
                key(op.id, Field::DEFINITION)};
    case OpType::REMOVE:         return {key(op.id, Field::EXISTS)};
    case OpType::CONNECT:
    case OpType::DISCONNECT:     return {key(op.in.comp, Field::DRIVER, op.in.pin)};
    case OpType::MOVE:           return {key(op.id, Field::POS)};
    case OpType::SET_LABEL:      return {key(op.id, Field::LABEL)};
    case OpType::SET_SWITCH:     return {key(op.id, Field::SWITCH)};
    case OpType::SET_FACING:     return {key(op.id, Field::FACING)};
    case OpType::SET_INPUTS:     return {key(op.id, Field::INPUTS)};
    case OpType::SET_DEFINITION: return {key(op.id, Field::DEFINITION)};
    case OpType::LIBRARY_SET:
    case OpType::LIBRARY_DELETE: return {libraryKey(op.label)};
    case OpType::LIBRARY_RENAME:
        return {libraryKey(op.label), libraryKey(op.new_name)};
    }
    return {};
}

QList<Key> touches(const Op& op)
{
    QList<Key> keys = writes(op);
    switch (op.type)
    {
    case OpType::CONNECT:
    case OpType::DISCONNECT:
        keys << key(op.out.comp, Field::EXISTS)
             << key(op.in.comp, Field::EXISTS);
        break;
    case OpType::MOVE:
    case OpType::SET_LABEL:
    case OpType::SET_SWITCH:
    case OpType::SET_FACING:
    case OpType::SET_INPUTS:
    case OpType::SET_DEFINITION: keys << key(op.id, Field::EXISTS); break;
    default:                     break;
    }
    keys << key(0, Field::EVERYTHING); // our own pending Reset beats anything
    return keys;
}

QDebug operator<<(QDebug d, const Op& op)
{
    QDebugStateSaver saver(d);
    d.nospace();
    auto pin = [](const PinRef& p) {
        return QStringLiteral("%1:%2").arg(p.comp).arg(int(p.pin));
    };

    switch (op.type)
    {
    case OpType::RESET: d << "Reset"; break;
    case OpType::ADD:
        d << "Add id=" << op.id << " kind=" << int(op.kind)
          << " in=" << int(op.nIn) << " out=" << int(op.nOut)
          << " pos=" << op.pos << " label=" << op.label << " on=" << op.on
          << " facing=" << int(op.facing) << " negated=0x"
          << QByteArray::number(op.negated, 16).constData();
        if (!op.def.isEmpty())
            d << " def=" << op.def.size() << "B";
        break;
    case OpType::REMOVE: d << "Remove id=" << op.id; break;
    case OpType::CONNECT:
        d << "Connect " << pin(op.out).toUtf8().constData() << " -> "
          << pin(op.in).toUtf8().constData();
        break;
    case OpType::DISCONNECT:
        d << "Disconnect " << pin(op.out).toUtf8().constData() << " -x "
          << pin(op.in).toUtf8().constData();
        break;
    case OpType::MOVE: d << "Move id=" << op.id << " pos=" << op.pos; break;
    case OpType::SET_LABEL:
        d << "SetLabel id=" << op.id << " label=" << op.label;
        break;
    case OpType::SET_SWITCH:
        d << "SetSwitch id=" << op.id << " on=" << op.on;
        break;
    case OpType::SET_FACING:
        d << "SetFacing id=" << op.id << " facing=" << int(op.facing);
        break;
    case OpType::SET_INPUTS:
        d << "SetInputs id=" << op.id << " in=" << int(op.nIn) << " negated=0x"
          << QByteArray::number(op.negated, 16).constData();
        break;
    case OpType::SET_DEFINITION:
        d << "SetDefinition id=" << op.id << " def=" << op.def.size() << "B";
        break;
    case OpType::LIBRARY_SET:
        d << "LibrarySet name=" << op.label << " def=" << op.def.size() << "B";
        break;
    case OpType::LIBRARY_RENAME:
        d << "LibraryRename " << op.label << " -> " << op.new_name;
        break;
    case OpType::LIBRARY_DELETE: d << "LibraryDelete name=" << op.label; break;
    }

    return d;
}

QDebug operator<<(QDebug d, const Message& msg)
{
    QDebugStateSaver saver(d);
    d.nospace();
    switch (msg.type)
    {
    case MsgType::WELCOME: d << "Welcome user=" << msg.user; return d;
    case MsgType::LEFT:    d << "Left user=" << msg.user; return d;
    case MsgType::CURSOR:
        d << "Cursor user=" << msg.user << " visible=" << msg.visible
          << " pos=" << msg.cursor;
        return d;
    case MsgType::SELECT:
        d << "Select user=" << msg.user << " comps=" << msg.comps.size()
          << " wires=" << msg.wires.size();
        return d;
    default: break;
    }
    d << (msg.type == MsgType::ACK ? "Ack" : "Ops") << " seq=" << msg.seq
      << " (" << msg.ops.size() << " ops)";
    for (const Op& op : msg.ops)
    {
        d << "\n     " << op;
    }

    return d;
}

void logWire(const char* direction, const QString& peer,
             const QByteArray& bytes)
{
    if (!lcProto().isDebugEnabled())
    {
        return;
    }
    if (const auto msg = decode(bytes))
    {
        if (msg->type == MsgType::CURSOR)
        {
            return;
        } // ~30 a second: too chatty

        qCDebug(lcProto).noquote()
            << direction << peer << bytes.size() << "B:" << *msg;
    }
    else
    {
        qCDebug(lcProto).noquote()
            << direction << peer << "UNDECODABLE:" << bytes.toHex(' ');
    }
}

} // namespace proto
