// core/utils.h is Qt free; include it before Qt like the other gfx tests
// Collaboration over real sockets: the server and every client run their
// sockets on threads of their own (serverthread.h, client.h)
#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QSignalSpy>
#include <QThread>
#include <QTcpServer>
#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <optional>
#include "core/utils.h"
#include "network/client.h"
#include "network/protocol.h"
#include "network/serverthread.h"
#include "tests_gfx_support.h"

namespace
{
/****************************************************************************
 * @brief Runs the event loop until @p done or the timeout
 ****************************************************************************/
bool waitFor(const std::function<bool()>& done, int timeout_ms = 5000)
{
    QElapsedTimer t;
    t.start();
    while (!done())
    {
        if (t.elapsed() > timeout_ms)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return true;
}

/****************************************************************************
 * @brief A port nothing is listening on right now
 ****************************************************************************/
quint16 freePort()
{
    QTcpServer probe;
    probe.listen(QHostAddress::LocalHost, 0);
    return probe.serverPort();
}

/****************************************************************************
 * @brief Decoded messages a client has received, by type
 ****************************************************************************/
struct Inbox
{
    QList<proto::Message> all;

    explicit Inbox(CircuitSyncClient& c)
    {
        QObject::connect(&c, &CircuitSyncClient::messageReceived,
                         [this](const QByteArray& bytes) {
                             if (auto m = proto::decode(bytes))
                                 all.append(*m);
                         });
    }

    [[nodiscard]] std::optional<proto::Message> last(proto::MsgType t) const
    {
        for (auto it = all.crbegin(); it != all.crend(); ++it)
            if (it->type == t)
                return *it;
        return std::nullopt;
    }
};

proto::Op addOp(quint64 id, const QString& label)
{
    proto::Op op;
    op.type = proto::OpType::ADD;
    op.id = id;
    op.kind = quint8(BasicComponents::AND);
    op.nIn = 2;
    op.nOut = 1;
    op.label = label;
    return op;
}
} // namespace

TEST_CASE("network: threaded server and clients relay ops and acks and snapshots")
{
    guiApp();
    const quint16 port = freePort();

    auto server = std::make_unique<CircuitSyncServerThread>(port);
    REQUIRE(server->isListening());
    CHECK(server->connectionCount() == 0);

    CircuitSyncClient host;
    CircuitSyncClient guest;
    Inbox host_in(host);
    Inbox guest_in(guest);

    QSignalSpy host_joined(&host, &CircuitSyncClient::sessionJoined);
    host.joinSession(QStringLiteral("127.0.0.1"), port);
    REQUIRE(waitFor([&] { return host_joined.count() == 1; }));
    CHECK(host.inSession());
    REQUIRE(waitFor([&] { return bool(host_in.last(proto::MsgType::WELCOME)); }));

    // the host shares a circuit: Reset + one component
    host.sendMessage(proto::encode(
        {proto::MsgType::OPS, 1, {proto::Op {}, addOp(42, "A")}}));
    REQUIRE(waitFor([&] { return bool(host_in.last(proto::MsgType::ACK)); }));
    CHECK(host_in.last(proto::MsgType::ACK)->seq == 1);

    // a late joiner gets that circuit as a snapshot, then its user id
    QSignalSpy guest_joined(&guest, &CircuitSyncClient::sessionJoined);
    guest.joinSession(QStringLiteral("127.0.0.1"), port);
    REQUIRE(waitFor([&] { return bool(guest_in.last(proto::MsgType::WELCOME)); }));
    CHECK(guest_joined.count() == 1);
    CHECK(server->connectionCount() == 2);
    {
        const auto snap = guest_in.last(proto::MsgType::OPS);
        REQUIRE(snap);
        REQUIRE(snap->ops.size() == 2);
        CHECK(snap->ops[1].id == 42);
        CHECK(snap->ops[1].label == QStringLiteral("A"));
        CHECK(guest_in.last(proto::MsgType::WELCOME)->user !=
              host_in.last(proto::MsgType::WELCOME)->user);
    }

    // many edits from the guest arrive at the host in order
    constexpr int N = 200;
    for (int i = 0; i < N; ++i)
    {
        proto::Op move;
        move.type = proto::OpType::MOVE;
        move.id = 42;
        move.pos = QPointF(i, -i);
        guest.sendMessage(
            proto::encode({proto::MsgType::OPS, quint32(100 + i), {move}}));
    }
    auto moves = [&] {
        QList<qreal> xs;
        for (const proto::Message& m : host_in.all)
            if (m.type == proto::MsgType::OPS)
                for (const proto::Op& op : m.ops)
                    if (op.type == proto::OpType::MOVE)
                        xs.append(op.pos.x());
        return xs;
    };
    REQUIRE(waitFor([&] { return moves().size() == N; }));
    const QList<qreal> xs = moves();
    for (int i = 0; i < N; ++i)
        REQUIRE(xs[i] == i);

    // the guest leaves: the host hears about it
    QSignalSpy guest_left(&guest, &CircuitSyncClient::sessionLeft);
    guest.leaveSession();
    CHECK_FALSE(guest.inSession());
    REQUIRE(waitFor([&] { return bool(host_in.last(proto::MsgType::LEFT)); }));
    REQUIRE(waitFor([&] { return server->connectionCount() == 1; }));
    REQUIRE(waitFor([&] { return guest_left.count() == 1; }));

    // stopping the server ends the session for the host
    QSignalSpy host_left(&host, &CircuitSyncClient::sessionLeft);
    server.reset();
    REQUIRE(waitFor([&] { return host_left.count() >= 1; }));
    CHECK_FALSE(host.inSession());
}

TEST_CASE("network: a taken port and an unreachable host are reported")
{
    guiApp();
    const quint16 port = freePort();

    CircuitSyncServerThread first(port);
    REQUIRE(first.isListening());
    CircuitSyncServerThread second(port);
    CHECK_FALSE(second.isListening());
    CHECK_FALSE(second.errorString().isEmpty());

    CircuitSyncClient client;
    QSignalSpy error(&client, &CircuitSyncClient::sessionError);
    client.joinSession(QString(), port);
    CHECK(error.count() == 1); // bad address: reported at once

    // nobody listens on this port
    client.joinSession(QStringLiteral("127.0.0.1"), freePort());
    REQUIRE(waitFor([&] { return error.count() == 2; }, 8000));
    CHECK_FALSE(client.inSession());
}

TEST_CASE("network: leaving mid-connect ignores the stale attempt")
{
    guiApp();
    const quint16 port = freePort();
    CircuitSyncServerThread server(port);
    REQUIRE(server.isListening());

    CircuitSyncClient client;
    QSignalSpy joined(&client, &CircuitSyncClient::sessionJoined);
    client.joinSession(QStringLiteral("127.0.0.1"), port);
    client.leaveSession(); // before the connection could complete

    // whatever the socket was doing, this window never thinks it joined
    waitFor([] { return false; }, 300);
    CHECK(joined.count() == 0);
    CHECK_FALSE(client.inSession());

    // and it can still join properly afterwards
    client.joinSession(QStringLiteral("127.0.0.1"), port);
    REQUIRE(waitFor([&] { return joined.count() == 1; }));
    CHECK(client.inSession());
}
