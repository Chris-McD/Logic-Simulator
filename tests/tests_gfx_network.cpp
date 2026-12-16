// core/utils.h is Qt free; include it before Qt like the other gfx tests
// Collaboration over real sockets: the server and every client run their
// sockets on threads of their own (serverthread.h, client.h)
#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QSignalSpy>
#include <QTcpServer>
#include <QThread>
#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <optional>
#include "./tests_gfx_support.h"
#include "core/utils.h"
#include "network/client.h"
#include "network/protocol.h"
#include "network/serverthread.h"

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

TEST_CASE(
    "network: threaded server and clients relay ops and acks and snapshots")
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
    REQUIRE(
        waitFor([&] { return bool(host_in.last(proto::MsgType::WELCOME)); }));

    // the host shares a circuit: Reset + one component
    host.sendMessage(proto::encode(
        {proto::MsgType::OPS, 1, {proto::Op {}, addOp(42, "A")}}));
    REQUIRE(waitFor([&] { return bool(host_in.last(proto::MsgType::ACK)); }));
    const auto ack = host_in.last(proto::MsgType::ACK);
    REQUIRE(ack.has_value());
    if (ack.has_value())
        CHECK(ack.value().seq == 1);

    // a late joiner gets that circuit as a snapshot, then its user id
    QSignalSpy guest_joined(&guest, &CircuitSyncClient::sessionJoined);
    guest.joinSession(QStringLiteral("127.0.0.1"), port);
    REQUIRE(
        waitFor([&] { return bool(guest_in.last(proto::MsgType::WELCOME)); }));
    CHECK(guest_joined.count() == 1);
    CHECK(server->connectionCount() == 2);
    {
        const auto snap = guest_in.last(proto::MsgType::OPS);
        REQUIRE(snap);
        if (snap.has_value())
        {
            REQUIRE(snap.value().ops.size() == 2);
            CHECK(snap.value().ops[1].id == 42);
            CHECK(snap.value().ops[1].label == QStringLiteral("A"));
        }
        const auto guest_welcome = guest_in.last(proto::MsgType::WELCOME);
        const auto host_welcome = host_in.last(proto::MsgType::WELCOME);
        REQUIRE(guest_welcome.has_value());
        REQUIRE(host_welcome.has_value());
        if (guest_welcome.has_value() && host_welcome.has_value())
            CHECK(guest_welcome.value().user != host_welcome.value().user);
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

// ----- Subcircuits through a real session ---------------------------------

#include "ui/circuitscene/circuitscene.h"
#include "ui/circuitsync/circuitsync.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/subcircuit/subcircuit-json.h"

namespace
{
/****************************************************************************
 * @brief One NOT gate between one input and one output
 ****************************************************************************/
SubcircuitDef inverterDef()
{
    SubcircuitDef def;
    def.name = "Inv";
    def.inputs = {{"A", 0, 0}};
    def.outputs = {{"Y", 100, 0}};
    def.components = {{BasicComponents::NOT, "N", 50, 0, State::OFF}};
    def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                 {{0, 0, false, true}, {0, 0, true, true}}};
    return def;
}

/****************************************************************************
 * @brief A scene that is synced through its own client
 ****************************************************************************/
struct Peer
{
    CircuitScene scene {"main"};
    CircuitSyncClient client;
    CircuitSync sync {&scene, &client};

    bool join(quint16 port)
    {
        QSignalSpy joined(&client, &CircuitSyncClient::sessionJoined);
        client.joinSession(QStringLiteral("127.0.0.1"), port);
        return waitFor([&] { return joined.count() == 1; }) &&
               waitFor([&] { return sync.userId() != 0; });
    }

    [[nodiscard]] QtCircuit* circuit() const
    {
        for (QtComponent* c : scene.components())
            if (auto* circuit = dynamic_cast<QtCircuit*>(c))
                return circuit;
        return nullptr;
    }
};
} // namespace

TEST_CASE("network: subcircuits and their edits reach collaborators")
{
    guiApp();
    const quint16 port = freePort();
    auto server = std::make_unique<CircuitSyncServerThread>(port);
    REQUIRE(server->isListening());

    Peer host;
    REQUIRE(host.join(port));
    host.sync.shareCircuit();

    auto* sw = new QtSwitch("A");
    host.scene.addComponent(sw, QPointF(-100, 0));
    auto* placed = new QtCircuit(inverterDef());
    host.scene.addComponent(placed, QPointF(0, 0));
    REQUIRE(host.scene.connectPins(sw->outputPin(0), placed->inputPin(0)));

    // a late joiner gets the subcircuit in the snapshot, wired up
    Peer guest;
    REQUIRE(guest.join(port));
    REQUIRE(waitFor([&] { return guest.circuit() != nullptr; }));
    QtCircuit* copy = guest.circuit();
    CHECK(copy->netId() == placed->netId());
    CHECK(copy->definition().name == "Inv");
    CHECK(copy->definition().components[0].kind == BasicComponents::NOT);
    REQUIRE(waitFor([&] { return copy->inputPin(0)->wires().size() == 1; }));
    CHECK(copy->outputPin(0)->state() == State::ON); // NOT(off)

    // editing the host's instance rebuilds the guest's
    SubcircuitDef edited = placed->definition();
    edited.components[0].kind = BasicComponents::BUFFER;
    REQUIRE(host.scene.doSetDefinition(placed, edited));
    REQUIRE(waitFor([&] {
        return copy->definition().components[0].kind == BasicComponents::BUFFER;
    }));
    CHECK(copy->outputPin(0)->state() == State::OFF); // BUFFER(off)

    // ...and a joiner after the edit sees the edited version
    Peer late;
    REQUIRE(late.join(port));
    REQUIRE(waitFor([&] { return late.circuit() != nullptr; }));
    CHECK(late.circuit()->definition().components[0].kind ==
          BasicComponents::BUFFER);
}

TEST_CASE("network: the server rejects a subcircuit whose pins don't match")
{
    guiApp();
    const quint16 port = freePort();
    auto server = std::make_unique<CircuitSyncServerThread>(port);
    REQUIRE(server->isListening());

    CircuitSyncClient host;
    CircuitSyncClient guest;
    Inbox guest_in(guest);
    QSignalSpy host_joined(&host, &CircuitSyncClient::sessionJoined);
    QSignalSpy guest_joined(&guest, &CircuitSyncClient::sessionJoined);
    host.joinSession(QStringLiteral("127.0.0.1"), port);
    guest.joinSession(QStringLiteral("127.0.0.1"), port);
    REQUIRE(waitFor(
        [&] { return host_joined.count() == 1 && guest_joined.count() == 1; }));
    REQUIRE(
        waitFor([&] { return bool(guest_in.last(proto::MsgType::WELCOME)); }));

    proto::Op bad;
    bad.type = proto::OpType::ADD;
    bad.id = 1;
    bad.kind = quint8(BasicComponents::QTCIRCUIT);
    bad.nIn = 3; // inverterDef() has 1
    bad.nOut = 1;
    bad.def = subcircuitToBytes(inverterDef());

    proto::Op garbage = bad;
    garbage.id = 2;
    garbage.nIn = 1;
    garbage.def = "not json";

    proto::Op good = bad;
    good.id = 3;
    good.nIn = 1;

    host.sendMessage(
        proto::encode({proto::MsgType::OPS, 1, {bad, garbage, good}}));
    REQUIRE(waitFor([&] { return bool(guest_in.last(proto::MsgType::OPS)); }));
    const auto relayed = guest_in.last(proto::MsgType::OPS);
    REQUIRE(relayed.has_value());
    if (relayed.has_value())
    {
        REQUIRE(relayed.value().ops.size() == 1);
        CHECK(relayed.value().ops[0].id == 3);
    }
}
