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
#include "protocol.h"

#include <QDataStream>
#include <QIODevice>

Q_LOGGING_CATEGORY(lcProto, "logicsim.proto", QtDebugMsg)

namespace proto
{
namespace
{

constexpr QDataStream::Version kStreamVersion = QDataStream::Qt_6_0;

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
          << op.label.toUtf8() << op.on;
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
    }
}

// false on an unknown op type; truncation shows up in the stream status
bool readOp(QDataStream &s, Op &op)
{
    quint8 type = 0;
    s >> type;
    if (type > quint8(OpType::SetSwitch))
        return false;
    op.type = OpType(type);

    double x = 0, y = 0;
    QByteArray label;
    switch (op.type)
    {
    case OpType::Reset:
        break;
    case OpType::Add:
        s >> op.id >> op.kind >> op.nIn >> op.nOut >> x >> y >> label >> op.on;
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
    s.setVersion(kStreamVersion);

    s << kVersion << quint8(msg.type) << msg.seq;
    for (const Op &op : msg.ops)
        writeOp(s, op);
    return bytes;
}

std::optional<Message> decode(const QByteArray &bytes)
{
    QDataStream s(bytes);
    s.setVersion(kStreamVersion);

    quint8 version = 0, type = 0;
    Message msg;
    s >> version >> type >> msg.seq;
    if (s.status() != QDataStream::Ok || version != kVersion ||
        (type != quint8(MsgType::Ops) && type != quint8(MsgType::Ack)))
        return std::nullopt;
    msg.type = MsgType(type);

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
                                     key(op.id, Field::Label), key(op.id, Field::Switch) };
    case OpType::Remove:     return { key(op.id, Field::Exists) };
    case OpType::Connect:
    case OpType::Disconnect: return { key(op.in.comp, Field::Driver, op.in.pin) };
    case OpType::Move:       return { key(op.id, Field::Pos) };
    case OpType::SetLabel:   return { key(op.id, Field::Label) };
    case OpType::SetSwitch:  return { key(op.id, Field::Switch) };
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
                                << " pos=" << op.pos << " label=" << op.label << " on=" << op.on; break;
    case OpType::Remove:      d << "Remove id=" << op.id; break;
    case OpType::Connect:     d << "Connect " << pin(op.out).toUtf8().constData()
                                << " -> " << pin(op.in).toUtf8().constData(); break;
    case OpType::Disconnect:  d << "Disconnect " << pin(op.out).toUtf8().constData()
                                << " -x " << pin(op.in).toUtf8().constData(); break;
    case OpType::Move:        d << "Move id=" << op.id << " pos=" << op.pos; break;
    case OpType::SetLabel:    d << "SetLabel id=" << op.id << " label=" << op.label; break;
    case OpType::SetSwitch:   d << "SetSwitch id=" << op.id << " on=" << op.on; break;
  }

  return d;
}

QDebug operator<<(QDebug d, const Message &msg)
{
  QDebugStateSaver saver(d);
  d.nospace() << (msg.type == MsgType::Ack ? "Ack" : "Ops")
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
    qCDebug(lcProto).noquote() << direction << peer << bytes.size() << "B:" << *msg;
  }
  else 
  {
    qCDebug(lcProto).noquote() << direction << peer << "UNDECODABLE:" << bytes.toHex(' ');
  }
}

}
