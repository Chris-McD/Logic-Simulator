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
#include "ui/circuitview/circuitview.h"
#include "ui/mainwindow/componentlibrary/componentlibrary.h"
#include "ui/mainwindow/mainwindow.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/subcircuit/subcircuit-json.h"
#include "ui/subcircuit/subcircuitlibrary.h"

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
    SubcircuitLibrary library;
    CircuitSync sync {&scene, &client, nullptr, &library};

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

TEST_CASE("network: library set, rename and delete reach collaborators")
{
    guiApp();
    const quint16 port = freePort();
    auto server = std::make_unique<CircuitSyncServerThread>(port);
    REQUIRE(server->isListening());

    Peer host;
    REQUIRE(host.join(port));
    host.sync.shareCircuit();
    Peer guest;
    REQUIRE(guest.join(port));

    // Every mutation on the peer fires the library's change hook, which is
    // what refills the Circuits dock
    int refills = 0;
    guest.library.on_change = [&] { ++refills; };

    auto def = [](const std::string& name, BasicComponents kind) {
        SubcircuitDef d = inverterDef();
        d.name = name;
        d.components[0].kind = kind;
        return d;
    };

    // set: upserts the definition on the peer
    const SubcircuitDef alpha = def("Alpha", BasicComponents::NOT);
    host.library.set(alpha);
    host.sync.sendLibrarySet(alpha);
    REQUIRE(waitFor([&] { return guest.library.contains("Alpha"); }));
    CHECK(guest.library.get("Alpha")->components[0].kind ==
          BasicComponents::NOT);
    CHECK(refills == 1);

    // set on a known name replaces it in place
    const SubcircuitDef beta = def("Beta", BasicComponents::BUFFER);
    host.library.set(beta);
    host.sync.sendLibrarySet(beta);
    const SubcircuitDef alpha2 = def("Alpha", BasicComponents::AND);
    host.library.set(alpha2);
    host.sync.sendLibrarySet(alpha2);
    REQUIRE(waitFor([&] {
        return guest.library.get("Alpha") != nullptr &&
               guest.library.get("Alpha")->components[0].kind ==
                   BasicComponents::AND;
    }));
    CHECK(guest.library.definitions().size() == 2);

    // rename: the peer renames too, and the definition's name follows
    host.library.rename("Alpha", "Gamma");
    host.sync.sendLibraryRename("Alpha", "Gamma");
    REQUIRE(waitFor([&] { return guest.library.contains("Gamma"); }));
    CHECK_FALSE(guest.library.contains("Alpha"));
    CHECK(guest.library.get("Gamma")->name == "Gamma");
    CHECK(refills == 4); // the two sets, the replace and the rename

    // A rename collision overwrites on the peer (last-writer-wins): the
    // peer may hold a definition the sender never heard of
    const int before = refills;
    guest.library.add(def("Delta", BasicComponents::OR)); // local only
    host.library.rename("Beta", "Delta"); // the host knows no "Delta"
    host.sync.sendLibraryRename("Beta", "Delta");
    REQUIRE(waitFor([&] {
        const SubcircuitDef* delta = guest.library.get("Delta");
        return delta != nullptr &&
               delta->components[0].kind == BasicComponents::BUFFER;
    }));
    CHECK_FALSE(guest.library.contains("Beta"));
    CHECK(guest.library.definitions().size() == 2); // Gamma and Delta
    CHECK(refills >= before + 2); // the local add and the remote rename

    // delete: the peer forgets it
    host.library.remove("Gamma");
    host.sync.sendLibraryDelete("Gamma");
    REQUIRE(waitFor([&] { return !guest.library.contains("Gamma"); }));
    CHECK(guest.library.definitions().size() == 1);
    CHECK(guest.library.contains("Delta"));
}

TEST_CASE("network: a joiner receives the library entries held at join time")
{
    guiApp();
    const quint16 port = freePort();
    auto server = std::make_unique<CircuitSyncServerThread>(port);
    REQUIRE(server->isListening());

    Peer host;
    REQUIRE(host.join(port));
    Inbox host_in(host.client);

    // Entries created through the hooked path. The host shares no circuit,
    // so once the server has ordered them, only the join snapshot can carry
    // them to a guest
    SubcircuitDef alpha = inverterDef();
    alpha.name = "Alpha";
    SubcircuitDef beta = inverterDef();
    beta.name = "Beta";
    beta.components[0].kind = BasicComponents::BUFFER;
    host.library.set(alpha);
    host.sync.sendLibrarySet(alpha);
    host.library.set(beta);
    host.sync.sendLibrarySet(beta);

    // The server acks every ordered batch to its author: with the ack in,
    // both entries are ordered, so the guest below can only learn them from
    // the snapshot it is sent on joining
    REQUIRE(waitFor([&] { return bool(host_in.last(proto::MsgType::ACK)); }));

    Peer guest;
    // Set before the join: the snapshot's library ops are applied on the way
    // to WELCOME, so a hook installed later would miss the replay
    int refills = 0;
    guest.library.on_change = [&] { ++refills; };
    REQUIRE(guest.join(port));
    REQUIRE(waitFor([&] {
        return guest.library.contains("Alpha") &&
               guest.library.contains("Beta");
    }));
    CHECK(guest.library.get("Alpha")->components[0].kind ==
          BasicComponents::NOT);
    CHECK(guest.library.get("Beta")->components[0].kind ==
          BasicComponents::BUFFER);
    CHECK(refills == 2); // the dock refill fires for every entry

    // The replay reaches the joiner only: the existing peer hears nothing
    bool host_got_ops = false;
    for (const proto::Message& m : host_in.all)
        if (m.type == proto::MsgType::OPS)
            host_got_ops = true;
    CHECK_FALSE(host_got_ops);
}

TEST_CASE("network: a remote instance edit applies over a diverged one")
{
    guiApp();
    const quint16 port = freePort();
    auto server = std::make_unique<CircuitSyncServerThread>(port);
    REQUIRE(server->isListening());

    Peer host;
    REQUIRE(host.join(port));
    host.sync.shareCircuit();

    auto* placed = new QtCircuit(inverterDef());
    host.scene.addComponent(placed, QPointF(0, 0));

    Peer guest;
    REQUIRE(guest.join(port));
    REQUIRE(waitFor([&] { return guest.circuit() != nullptr; }));
    QtCircuit* copy = guest.circuit();
    CHECK_FALSE(copy->diverged());

    // The guest's copy carries a local edit: it is diverged
    copy->setDiverged(true);

    // The host edits the instance; the edit reaches the diverged copy,
    // replaces its definition and leaves it diverged, so later fan-outs
    // keep what arrived
    SubcircuitDef edited = placed->definition();
    edited.components[0].kind = BasicComponents::BUFFER;
    REQUIRE(host.scene.doSetDefinition(placed, edited));
    REQUIRE(waitFor([&] {
        return copy->definition().components[0].kind == BasicComponents::BUFFER;
    }));
    CHECK(copy->diverged());
}

TEST_CASE("network: a definition fan-out syncs every rebuilt instance")
{
    guiApp();
    const quint16 port = freePort();
    auto server = std::make_unique<CircuitSyncServerThread>(port);
    REQUIRE(server->isListening());

    Peer host;
    REQUIRE(host.join(port));
    host.sync.shareCircuit();
    host.library.add(inverterDef());

    auto* first = new QtCircuit(inverterDef());
    auto* second = new QtCircuit(inverterDef());
    host.scene.addComponent(first, QPointF(0, 0));
    host.scene.addComponent(second, QPointF(100, 0));

    Peer guest;
    REQUIRE(guest.join(port));
    auto copies = [&] {
        QList<QtCircuit*> out;
        for (QtComponent* c : guest.scene.components())
            if (auto* circuit = dynamic_cast<QtCircuit*>(c))
                out.append(circuit);
        return out;
    };
    REQUIRE(waitFor([&] { return copies().size() == 2; }));

    // The host edits the library definition: the fan-out rebuilds both of
    // its instances (each a SET_DEFINITION like any instance edit) and the
    // library entry itself goes out as a LIBRARY_SET
    SubcircuitDef edited = inverterDef();
    edited.components[0].kind = BasicComponents::BUFFER;
    host.scene.applyDefinitionEdit("Inv", edited, host.library);
    host.sync.sendLibrarySet(edited);

    REQUIRE(waitFor([&] {
        const QList<QtCircuit*> cs = copies();
        return cs.size() == 2 &&
               cs[0]->definition().components[0].kind ==
                   BasicComponents::BUFFER &&
               cs[1]->definition().components[0].kind ==
                   BasicComponents::BUFFER;
    }));
    CHECK(host.library.get("Inv")->components[0].kind ==
          BasicComponents::BUFFER);
    CHECK(guest.library.get("Inv")->components[0].kind ==
          BasicComponents::BUFFER);
}

TEST_CASE("network: dock rename and delete sync from the real handlers")
{
    guiApp();
    const quint16 port = freePort();

    MainWindow host;
    auto* host_view = host.findChild<CircuitView*>();
    REQUIRE(host_view != nullptr);
    // Local setup only: adding to the library is not one of the hooked
    // mutations, but the host's session-start push carries the entry to the
    // session, and from there to every joiner
    REQUIRE(host_view->library().add(inverterDef()));
    CircuitScene* host_scene = host_view->currentScene();
    REQUIRE(host_scene != nullptr);
    REQUIRE(host.beginSession(CollabDialog::SessionRole::HOST,
                              QStringLiteral("localhost"), port));
    // Ops queue only while in a session: wait for the host's own join to
    // finish before editing the library
    auto* host_client = host.findChild<CircuitSyncClient*>();
    REQUIRE(host_client != nullptr);
    REQUIRE(waitFor([&] { return host_client->inSession(); }));

    MainWindow guest;
    auto* guest_view = guest.findChild<CircuitView*>();
    REQUIRE(guest_view != nullptr);

    // Every library mutation on the guest fires on_change, which is what
    // refills the Circuits dock. Installed before the join: the snapshot's
    // library entries are applied on the way to WELCOME, so a hook set
    // later would miss the replay
    int refills = 0;
    guest_view->library().on_change = [&] { ++refills; };

    REQUIRE(guest.beginSession(CollabDialog::SessionRole::JOIN,
                               QStringLiteral("localhost"), port));

    // beginSession() returns before the async handshake completes. The join
    // snapshot — Reset, the circuit and the replayed library entries — goes
    // out on registration, and WELCOME carrying the user id follows it, so a
    // non-zero userId (the Peer::join idiom) means the snapshot has been
    // applied: wait for it before the host's edit fires.
    auto* guest_sync = guest.findChild<CircuitSync*>();
    REQUIRE(guest_sync != nullptr);
    REQUIRE(waitFor([&] { return guest_sync->userId() != 0; }));

    // The replay delivered the pre-session "Inv" at join
    REQUIRE(waitFor([&] { return guest_view->library().contains("Inv"); }));
    CHECK(refills == 1);

    // A definition edit reaches the guest as a LibrarySet: it replaces the
    // replayed entry in place
    SubcircuitDef edited = inverterDef();
    edited.components[0].kind = BasicComponents::BUFFER;
    host_scene->applyDefinitionEdit("Inv", edited, host_view->library());
    REQUIRE(waitFor([&] {
        const SubcircuitDef* inv = guest_view->library().get("Inv");
        return inv != nullptr &&
               inv->components[0].kind == BasicComponents::BUFFER;
    }));
    CHECK(refills == 2);

    // Rename through the dock handler: the guest follows and the old name
    // is gone there too
    auto* host_dock = host.findChild<ComponentLibrary*>();
    REQUIRE(host_dock != nullptr);
    host_dock->subcircuitRenameRequested(QStringLiteral("Inv"),
                                         QStringLiteral("Inv2"));
    REQUIRE(waitFor([&] { return guest_view->library().contains("Inv2"); }));
    CHECK_FALSE(guest_view->library().contains("Inv"));
    CHECK(refills == 3);

    // Delete through the dock handler: the guest forgets it
    host_dock->subcircuitDeleteRequested(QStringLiteral("Inv2"));
    REQUIRE(waitFor([&] { return !guest_view->library().contains("Inv2"); }));
    CHECK(guest_view->library().definitions().empty());
    CHECK(refills == 4);
}

TEST_CASE("network: a peer rename leaves no duplicate beside a local instance")
{
    guiApp();
    const quint16 port = freePort();

    MainWindow host;
    auto* host_view = host.findChild<CircuitView*>();
    REQUIRE(host_view != nullptr);
    REQUIRE(host_view->library().add(inverterDef()));
    CircuitScene* host_scene = host_view->currentScene();
    REQUIRE(host_scene != nullptr);
    // A top-level instance of the entry: the guest adopts it, and the
    // adoption that follows a peer rename must not re-add the old name
    // beside the new one (QA F5a)
    host_scene->addComponent(new QtCircuit(inverterDef()), QPointF(0, 0));
    REQUIRE(host.beginSession(CollabDialog::SessionRole::HOST,
                              QStringLiteral("localhost"), port));
    auto* host_client = host.findChild<CircuitSyncClient*>();
    REQUIRE(host_client != nullptr);
    REQUIRE(waitFor([&] { return host_client->inSession(); }));

    MainWindow guest;
    REQUIRE(guest.beginSession(CollabDialog::SessionRole::JOIN,
                               QStringLiteral("localhost"), port));
    auto* guest_view = guest.findChild<CircuitView*>();
    REQUIRE(guest_view != nullptr);
    // The entry arrives through the join snapshot's replay; the adoption
    // that follows is a no-op on the known name
    REQUIRE(waitFor([&] { return guest_view->library().contains("Inv"); }));
    CHECK(guest_view->library().definitions().size() == 1);

    // Rename through the dock handler: the guest ends with exactly the new
    // name, not the new name beside a re-adopted old one
    auto* host_dock = host.findChild<ComponentLibrary*>();
    REQUIRE(host_dock != nullptr);
    host_dock->subcircuitRenameRequested(QStringLiteral("Inv"),
                                         QStringLiteral("Inv2"));
    REQUIRE(waitFor([&] { return guest_view->library().contains("Inv2"); }));
    // One event pass for the adoption that follows the rename batch
    waitFor([] { return false; }, 300);
    CHECK_FALSE(guest_view->library().contains("Inv"));
    CHECK(guest_view->library().definitions().size() == 1);
}

TEST_CASE("network: renaming a name the peer does not have is a no-op there")
{
    guiApp();
    const quint16 port = freePort();
    auto server = std::make_unique<CircuitSyncServerThread>(port);
    REQUIRE(server->isListening());

    Peer host;
    REQUIRE(host.join(port));
    host.sync.shareCircuit();
    Peer guest;
    REQUIRE(guest.join(port));

    // The host holds an entry the guest never received; the rename has no
    // target there and changes nothing (doc/networking.md, section 11)
    host.library.set(inverterDef());
    host.sync.sendLibraryRename("Inv", "InvR");
    waitFor([] { return false; }, 300);
    CHECK_FALSE(guest.library.contains("Inv"));
    CHECK_FALSE(guest.library.contains("InvR"));
    CHECK(guest.library.definitions().empty());
}

TEST_CASE("network: the fan-out command syncs a definition edit end to end")
{
    guiApp();
    const quint16 port = freePort();

    MainWindow host;
    auto* host_view = host.findChild<CircuitView*>();
    REQUIRE(host_view != nullptr);
    REQUIRE(host_view->library().add(inverterDef()));
    CircuitScene* host_scene = host_view->currentScene();
    REQUIRE(host_scene != nullptr);
    auto* placed = new QtCircuit(inverterDef());
    host_scene->addComponent(placed, QPointF(0, 0));
    REQUIRE(host.beginSession(CollabDialog::SessionRole::HOST,
                              QStringLiteral("localhost"), port));

    MainWindow guest;
    REQUIRE(guest.beginSession(CollabDialog::SessionRole::JOIN,
                               QStringLiteral("localhost"), port));
    auto* guest_view = guest.findChild<CircuitView*>();
    REQUIRE(guest_view != nullptr);
    CircuitScene* guest_scene = guest_view->currentScene();
    REQUIRE(guest_scene != nullptr);

    // The guest adopts the shared instance; the library entry itself comes
    // with the join snapshot's replay
    QtCircuit* copy = nullptr;
    REQUIRE(waitFor([&] {
        copy = nullptr;
        for (QtComponent* c : guest_scene->components())
            if (auto* circuit = dynamic_cast<QtCircuit*>(c))
                copy = circuit;
        return copy != nullptr && guest_view->library().contains("Inv");
    }));

    // A definition edit through the fan-out command: the library entry and
    // the rebuilt instance both travel to the guest
    SubcircuitDef edited = inverterDef();
    edited.components[0].kind = BasicComponents::BUFFER;
    host_scene->applyDefinitionEdit("Inv", edited, host_view->library());

    REQUIRE(waitFor([&] {
        const SubcircuitDef* lib = guest_view->library().get("Inv");
        return lib != nullptr &&
               lib->components[0].kind == BasicComponents::BUFFER &&
               copy->definition().components[0].kind == BasicComponents::BUFFER;
    }));
}
