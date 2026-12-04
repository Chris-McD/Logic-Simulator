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

void writePin(QDataStream &s, const PinRef &p) { s << p.comp << p.pin; }
void readPin(QDataStream &s, PinRef &p)        { s >> p.comp >> p.pin; }

void writeOp(QDataStream &s, const Op &op)
{
    s << quint8(op.type);
    switch (op.type)
    {
    case OpType::Reset:
        break;
    case OpType::Add:
        s << op.id << op.kind << op.nIn << op.nOut << op.pos.x() << op.pos.y()
          << op.label.toUtf8() << op.on << op.facing << op.negated;
        break;
    case OpType::Remove:
        s << op.id;
        break;
    case OpType::Connect:
    case OpType::Disconnect:
        writePin(s, op.out);
        writePin(s, op.in);
        break;
    case OpType::Move:
        s << op.id << op.pos.x() << op.pos.y();
        break;
    case OpType::SetLabel:
        s << op.id << op.label.toUtf8();
        break;
    case OpType::SetSwitch:
        s << op.id << op.on;
        break;
    case OpType::SetFacing:
        s << op.id << op.facing;
        break;
    case OpType::SetInputs:
        s << op.id << op.nIn << op.negated;
        break;
    }
}

// false on an unknown op type; truncation shows up in the stream status
bool readOp(QDataStream &s, Op &op)
{
    quint8 type = 0;
    s >> type;
    if (type > quint8(OpType::SetInputs))
        return false;
    op.type = OpType(type);

    double x = 0, y = 0;
    QByteArray label;
    switch (op.type)
    {
    case OpType::Reset:
        break;
    case OpType::Add:
        s >> op.id >> op.kind >> op.nIn >> op.nOut >> x >> y >> label >> op.on >> op.facing >> op.negated;
        break;
    case OpType::Remove:
        s >> op.id;
        break;
    case OpType::Connect:
    case OpType::Disconnect:
        readPin(s, op.out);
        readPin(s, op.in);
        break;
    case OpType::Move:
        s >> op.id >> x >> y;
        break;
    case OpType::SetLabel:
        s >> op.id >> label;
        break;
    case OpType::SetSwitch:
        s >> op.id >> op.on;
        break;
    case OpType::SetFacing:
        s >> op.id >> op.facing;
        break;
    case OpType::SetInputs:
        s >> op.id >> op.nIn >> op.negated;
        break;
    }
    op.pos = QPointF(x, y);
    op.label = QString::fromUtf8(label);
    return true;
}

} // namespace

QByteArray encode(const Message &msg)
{
    QByteArray bytes;
    QDataStream s(&bytes, QIODevice::WriteOnly);
    s.setVersion(K_STREAM_VERSION);

    s << kVersion << quint8(msg.type);
    switch (msg.type)
    {
    case MsgType::Ops:
    case MsgType::Ack:
        s << msg.seq;
        for (const Op &op : msg.ops)
            writeOp(s, op);
        break;
    case MsgType::Welcome:
    case MsgType::Left:
        s << msg.user;
        break;
    case MsgType::Cursor:
        s << msg.user << msg.visible
          << qint32(qRound(msg.cursor.x())) << qint32(qRound(msg.cursor.y()));
        break;
    case MsgType::Select:
        s << msg.user << quint32(msg.comps.size());
        for (quint64 id : msg.comps)
            s << id;
        s << quint32(msg.wires.size());
        for (const PinRef &p : msg.wires)
            writePin(s, p);
        break;
    }
    return bytes;
}

std::optional<Message> decode(const QByteArray &bytes)
{
    QDataStream s(bytes);
    s.setVersion(K_STREAM_VERSION);

    quint8 version = 0, type = 0;
    Message msg;
    s >> version >> type;
    if (s.status() != QDataStream::Ok || version != kVersion ||
        type < quint8(MsgType::Ops) || type > quint8(MsgType::Left))
        return std::nullopt;
    msg.type = MsgType(type);

    // A count can't be larger than the bytes left, so a bad one can't make
    // us allocate a huge list
    auto read_count = [&](quint32 &n) {
        s >> n;
        return s.status() == QDataStream::Ok && n <= quint32(bytes.size());
    };

    switch (msg.type)
    {
    case MsgType::Ops:
    case MsgType::Ack:
        s >> msg.seq;
        break;
    case MsgType::Welcome:
    case MsgType::Left:
        s >> msg.user;
        return s.status() == QDataStream::Ok ? std::optional(msg) : std::nullopt;
    case MsgType::Cursor:
    {
        qint32 x = 0, y = 0;
        s >> msg.user >> msg.visible >> x >> y;
        msg.cursor = QPointF(x, y);
        return s.status() == QDataStream::Ok ? std::optional(msg) : std::nullopt;
    }
    case MsgType::Select:
    {
        quint32 n = 0;
        s >> msg.user;
        if (!read_count(n))
            return std::nullopt;
        msg.comps.resize(n);
        for (quint64 &id : msg.comps)
            s >> id;
        if (!read_count(n))
            return std::nullopt;
        msg.wires.resize(n);
        for (PinRef &p : msg.wires)
            readPin(s, p);
        return s.status() == QDataStream::Ok ? std::optional(msg) : std::nullopt;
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

QList<Key> writes(const Op &op)
{
    switch (op.type)
    {
    case OpType::Reset:      return { key(0, Field::Everything) };
    case OpType::Add:        return { key(op.id, Field::Exists), key(op.id, Field::Pos),
                                     key(op.id, Field::Label), key(op.id, Field::Switch),
                                     key(op.id, Field::Facing), key(op.id, Field::Inputs) };
    case OpType::Remove:     return { key(op.id, Field::Exists) };
    case OpType::Connect:
    case OpType::Disconnect: return { key(op.in.comp, Field::Driver, op.in.pin) };
    case OpType::Move:       return { key(op.id, Field::Pos) };
    case OpType::SetLabel:   return { key(op.id, Field::Label) };
    case OpType::SetSwitch:  return { key(op.id, Field::Switch) };
    case OpType::SetFacing:  return { key(op.id, Field::Facing) };
    case OpType::SetInputs:  return { key(op.id, Field::Inputs) };
    }
    return {};
}

QList<Key> touches(const Op &op)
{
    QList<Key> keys = writes(op);
    switch (op.type)
    {
    case OpType::Connect:
    case OpType::Disconnect:
        keys << key(op.out.comp, Field::Exists) << key(op.in.comp, Field::Exists);
        break;
    case OpType::Move:
    case OpType::SetLabel:
    case OpType::SetSwitch:
    case OpType::SetFacing:
    case OpType::SetInputs:
        keys << key(op.id, Field::Exists);
        break;
    default:
        break;
    }
    keys << key(0, Field::Everything);   // our own pending Reset beats anything
    return keys;
}

QDebug operator<<(QDebug d, const Op &op)
{
  QDebugStateSaver saver(d);
  d.nospace();
  auto pin = [](const PinRef &p) { return QStringLiteral("%1:%2").arg(p.comp).arg(int(p.pin)); };

  switch (op.type)
  {
    case OpType::Reset:       d << "Reset"; break;
    case OpType::Add:         d << "Add id=" << op.id << " kind=" << int(op.kind)
                                << " in=" << int(op.nIn) << " out=" << int(op.nOut)
                                << " pos=" << op.pos << " label=" << op.label << " on=" << op.on
                                << " facing=" << int(op.facing)
                                << " negated=0x" << QByteArray::number(op.negated, 16).constData(); break;
    case OpType::Remove:      d << "Remove id=" << op.id; break;
    case OpType::Connect:     d << "Connect " << pin(op.out).toUtf8().constData()
                                << " -> " << pin(op.in).toUtf8().constData(); break;
    case OpType::Disconnect:  d << "Disconnect " << pin(op.out).toUtf8().constData()
                                << " -x " << pin(op.in).toUtf8().constData(); break;
    case OpType::Move:        d << "Move id=" << op.id << " pos=" << op.pos; break;
    case OpType::SetLabel:    d << "SetLabel id=" << op.id << " label=" << op.label; break;
    case OpType::SetSwitch:   d << "SetSwitch id=" << op.id << " on=" << op.on; break;
    case OpType::SetFacing:   d << "SetFacing id=" << op.id << " facing=" << int(op.facing); break;
    case OpType::SetInputs:   d << "SetInputs id=" << op.id << " in=" << int(op.nIn)
                                << " negated=0x" << QByteArray::number(op.negated, 16).constData(); break;
  }

  return d;
}

QDebug operator<<(QDebug d, const Message &msg)
{
  QDebugStateSaver saver(d);
  d.nospace();
  switch (msg.type)
  {
    case MsgType::Welcome: d << "Welcome user=" << msg.user; return d;
    case MsgType::Left:    d << "Left user=" << msg.user; return d;
    case MsgType::Cursor:  d << "Cursor user=" << msg.user << " visible=" << msg.visible
                             << " pos=" << msg.cursor; return d;
    case MsgType::Select:  d << "Select user=" << msg.user << " comps=" << msg.comps.size()
                             << " wires=" << msg.wires.size(); return d;
    default: break;
  }
  d << (msg.type == MsgType::Ack ? "Ack" : "Ops")
    << " seq=" << msg.seq << " (" << msg.ops.size() << " ops)";
  for (const Op &op : msg.ops)
  {
    d << "\n     " << op;
  }

  return d;
}

void logWire(const char *direction, const QString &peer, const QByteArray &bytes)
{
  if (!lcProto().isDebugEnabled()) { return; }
  if (const auto msg = decode(bytes))
  {
    if (msg->type == MsgType::Cursor) { return; }   // ~30 a second: too chatty

    qCDebug(lcProto).noquote() << direction << peer << bytes.size() << "B:" << *msg;
  }
  else 
  {
    qCDebug(lcProto).noquote() << direction << peer << "UNDECODABLE:" << bytes.toHex(' ');
  }
}

}
