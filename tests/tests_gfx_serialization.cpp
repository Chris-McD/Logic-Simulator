// subcircuit.h is Qt free; the serialization header includes it before Qt.
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QPointF>
#include <QString>
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include "./tests_gfx_support.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/subcircuit/subcircuit-json.h"

/****************************************************************************
 * @brief A definition with 2 inputs, 1 output, 3 gates and 4 wires
 ****************************************************************************/
static SubcircuitDef makeSerializedDef()
{
    SubcircuitDef def;
    def.name = "RoundTrip";
    def.inputs = {{"A", 0, 10}, {"B", 0, 30}};
    def.outputs = {{"Y", 120.5, 20}};
    def.components = {{BasicComponents::NOT, "N", 20, 10, State::ON},
                      {BasicComponents::AND, "G", 60, 20, State::OFF},
                      {BasicComponents::XOR, "X", 100, 30, State::Z}};
    def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                 {{1, 0, true, false}, {1, 0, false, false}},
                 {{0, 0, false, true}, {1, 1, false, false}},
                 {{1, 0, false, true}, {0, 0, true, true}}};
    return def;
}

/****************************************************************************
 * @brief A definition whose single component embeds another definition
 ****************************************************************************/
static SubcircuitDef makeNestedSerializedDef()
{
    SubcircuitDef inner = makeSerializedDef();
    inner.name = "Inner";

    SubcircuitDef def;
    def.name = "Outer";
    def.inputs = {{"A", 0, 10}};
    def.outputs = {{"Y", 100, 10}};
    def.components = {
        {BasicComponents::QTCIRCUIT, "U1", 50, 10, State::OFF, 0}};
    def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                 {{0, 0, false, true}, {0, 0, true, true}}};
    def.nested.push_back(inner);
    return def;
}

/****************************************************************************
 * @brief Checks every stored field of two definitions
 ****************************************************************************/
static void definitionsEqual(const SubcircuitDef& a, const SubcircuitDef& b)
{
    REQUIRE(a.name == b.name);
    REQUIRE(a.inputs().size() == b.inputs().size());
    REQUIRE(a.outputs().size() == b.outputs().size());
    for (std::size_t i = 0; i < a.inputs().size(); ++i)
    {
        REQUIRE(a.inputs()[i].label == b.inputs()[i].label);
        REQUIRE(a.inputs()[i].x == b.inputs()[i].x);
        REQUIRE(a.inputs()[i].y == b.inputs()[i].y);
    }
    for (std::size_t i = 0; i < a.outputs().size(); ++i)
    {
        REQUIRE(a.outputs()[i].label == b.outputs()[i].label);
        REQUIRE(a.outputs()[i].x == b.outputs()[i].x);
        REQUIRE(a.outputs()[i].y == b.outputs()[i].y);
    }
    REQUIRE(a.components().size() == b.components().size());
    for (std::size_t i = 0; i < a.components().size(); ++i)
    {
        REQUIRE(a.components()[i].kind == b.components()[i].kind);
        REQUIRE(a.components()[i].label == b.components()[i].label);
        REQUIRE(a.components()[i].x == b.components()[i].x);
        REQUIRE(a.components()[i].y == b.components()[i].y);
        REQUIRE(a.components()[i].state == b.components()[i].state);
        REQUIRE(a.components()[i].nested == b.components()[i].nested);
    }
    REQUIRE(a.nested().size() == b.nested().size());
    for (std::size_t i = 0; i < a.nested().size(); ++i)
        definitionsEqual(a.nested()[i], b.nested()[i]);
    REQUIRE(a.wires().size() == b.wires().size());
    for (std::size_t i = 0; i < a.wires().size(); ++i)
    {
        const Subcircuit::Endpoint& from_a = a.wires()[i].from;
        const Subcircuit::Endpoint& from_b = b.wires()[i].from;
        REQUIRE(from_a.component == from_b.component);
        REQUIRE(from_a.pin == from_b.pin);
        REQUIRE(from_a.isSubPin == from_b.isSubPin);
        REQUIRE(from_a.isOutput == from_b.isOutput);
        const Subcircuit::Endpoint& to_a = a.wires()[i].to;
        const Subcircuit::Endpoint& to_b = b.wires()[i].to;
        REQUIRE(to_a.component == to_b.component);
        REQUIRE(to_a.pin == to_b.pin);
        REQUIRE(to_a.isSubPin == to_b.isSubPin);
        REQUIRE(to_a.isOutput == to_b.isOutput);
    }
}

/****************************************************************************
 * @brief Returns a JSON copy with one component field changed
 ****************************************************************************/
static QJsonObject withComponentField(const QJsonObject& root, int index,
                                      const QString& key,
                                      const QJsonValue& value)
{
    QJsonObject out = root;
    QJsonArray components = out.value("components").toArray();
    REQUIRE(components.size() > index);
    QJsonObject component = components.at(index).toObject();
    component.insert(key, value);
    components.replace(index, component);
    out.insert("components", components);
    return out;
}

/****************************************************************************
 * @brief Returns a JSON copy with one field of a pin removed
 ****************************************************************************/
static QJsonObject withoutPinField(const QJsonObject& root,
                                   const QString& array_name, int index,
                                   const QString& key)
{
    QJsonObject out = root;
    QJsonArray pins = out.value(array_name).toArray();
    REQUIRE(pins.size() > index);
    QJsonObject pin = pins.at(index).toObject();
    pin.remove(key);
    pins.replace(index, pin);
    out.insert(array_name, pins);
    return out;
}

/****************************************************************************
 * @brief Returns a JSON copy with one field of a wire endpoint changed
 ****************************************************************************/
static QJsonObject withEndpointField(const QJsonObject& root, int wire,
                                     const QString& end, const QString& key,
                                     const QJsonValue& value)
{
    QJsonObject out = root;
    QJsonArray wires = out.value("wires").toArray();
    REQUIRE(wires.size() > wire);
    QJsonObject w = wires.at(wire).toObject();
    QJsonObject endpoint = w.value(end).toObject();
    endpoint.insert(key, value);
    w.insert(end, endpoint);
    wires.replace(wire, w);
    out.insert("wires", wires);
    return out;
}

TEST_CASE("SubcircuitDef JSON round-trip")
{
    guiApp();
    const SubcircuitDef original = makeSerializedDef();

    const QJsonObject json = subcircuitToJson(original);
    CHECK(json.value("name").toString() == QString("RoundTrip"));
    CHECK(json.value("inputs").toArray().size() == 2);
    CHECK(json.value("outputs").toArray().size() == 1);
    CHECK(json.value("components").toArray().size() == 3);
    CHECK(json.value("wires").toArray().size() == 4);
    CHECK(json.value("components")
              .toArray()
              .at(0)
              .toObject()
              .value("kind")
              .toString() == QString("NOT"));
    CHECK(json.value("components")
              .toArray()
              .at(0)
              .toObject()
              .value("state")
              .toString() == QString("ON"));

    const std::optional<SubcircuitDef> decoded = subcircuitFromJson(json);
    REQUIRE(decoded.has_value());
    if (decoded.has_value())
    {
        definitionsEqual(original, decoded.value());
        CHECK(subcircuitToJson(decoded.value()) == json);
    }
}

TEST_CASE("SubcircuitDef JSON rejects malformed input")
{
    guiApp();
    const QJsonObject good = subcircuitToJson(makeSerializedDef());

    SECTION("unknown kind")
    {
        const QJsonObject bad = withComponentField(good, 0, "kind", "WAT");
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("lowercase kind is not a valid kind name")
    {
        const QJsonObject bad = withComponentField(good, 1, "kind", "and");
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("unknown state")
    {
        const QJsonObject bad = withComponentField(good, 0, "state", "MAYBE");
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("U is a valid state")
    {
        const QJsonObject changed = withComponentField(good, 0, "state", "U");
        const std::optional<SubcircuitDef> decoded =
            subcircuitFromJson(changed);
        REQUIRE(decoded.has_value());
        if (decoded.has_value())
            CHECK(decoded.value().components[0].state == State::U);
    }
    SECTION("missing pin array")
    {
        QJsonObject bad = good;
        bad.remove("inputs");
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("pin missing a coordinate")
    {
        const QJsonObject bad = withoutPinField(good, "inputs", 0, "x");
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("endpoint missing its sub-pin flag")
    {
        const QJsonObject bad =
            withEndpointField(good, 0, "from", "sub_pin", QJsonValue());
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("endpoint component index out of range")
    {
        const QJsonObject bad = withEndpointField(good, 0, "from", "comp", 99);
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("endpoint pin is not a number")
    {
        const QJsonObject bad = withEndpointField(good, 0, "to", "pin", "zero");
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("empty object")
    {
        CHECK_FALSE(subcircuitFromJson(QJsonObject {}).has_value());
    }
}

TEST_CASE("SubcircuitDef JSON round-trip with nested definitions")
{
    guiApp();
    const SubcircuitDef original = makeNestedSerializedDef();

    const QJsonObject json = subcircuitToJson(original);
    CHECK(json.value("nested").isArray());
    CHECK(json.value("nested").toArray().size() == 1);
    CHECK(json.value("components")
              .toArray()
              .at(0)
              .toObject()
              .value("nested")
              .toInt() == 0);
    CHECK(json.value("components")
              .toArray()
              .at(0)
              .toObject()
              .value("kind")
              .toString() == QString("QTCIRCUIT"));

    const std::optional<SubcircuitDef> decoded = subcircuitFromJson(json);
    REQUIRE(decoded.has_value());
    if (decoded.has_value())
    {
        definitionsEqual(original, decoded.value());
        CHECK(subcircuitToJson(decoded.value()) == json);
    }
}

TEST_CASE("SubcircuitDef JSON rejects malformed nested input")
{
    guiApp();
    const QJsonObject good = subcircuitToJson(makeNestedSerializedDef());

    SECTION("component nested index is not an integer")
    {
        const QJsonObject bad = withComponentField(good, 0, "nested", "zero");
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("component nested index out of range")
    {
        const QJsonObject bad = withComponentField(good, 0, "nested", 3);
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("component nested index below -1")
    {
        const QJsonObject bad = withComponentField(good, 0, "nested", -2);
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("nested table is not an array")
    {
        QJsonObject bad = good;
        bad.insert("nested", QJsonValue("nope"));
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("nested entry is not an object")
    {
        QJsonObject bad = good;
        QJsonArray nested;
        nested.append(QJsonValue(7));
        bad.insert("nested", nested);
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
    SECTION("endpoint pin beyond the embedded instance's ports")
    {
        // Component 0 is the embedded instance; its definition has two
        // inputs, so pin 2 has no port to bind to.
        const QJsonObject bad = withEndpointField(good, 0, "to", "pin", 2);
        CHECK_FALSE(subcircuitFromJson(bad).has_value());
    }
}

TEST_CASE("SubcircuitDef JSON loads old format files unchanged")
{
    guiApp();
    // Strip the nested keys: this is what files saved before the embedded
    // nested format look like.
    QJsonObject json = subcircuitToJson(makeSerializedDef());
    json.remove("nested");
    QJsonArray stripped;
    for (const QJsonValueConstRef& value : json.value("components").toArray())
    {
        QJsonObject component = value.toObject();
        component.remove("nested");
        stripped.append(component);
    }
    json.insert("components", stripped);

    const std::optional<SubcircuitDef> decoded = subcircuitFromJson(json);
    REQUIRE(decoded.has_value());
    if (decoded.has_value())
    {
        definitionsEqual(makeSerializedDef(), decoded.value());
        CHECK(decoded->nested.empty());
        for (const Subcircuit::ComponentDef& component : decoded->components)
            CHECK(component.nested == -1);
    }
}

TEST_CASE("subcircuit instance list JSON round-trip")
{
    guiApp();
    const SubcircuitDef def = makeSerializedDef();
    auto first = std::make_unique<QtCircuit>(def);
    auto second = std::make_unique<QtCircuit>(def);
    first->setPos(12.5, -7.25);
    second->setPos(-40, 99);

    const std::vector<const QtCircuit*> instances {first.get(), second.get()};
    const QJsonArray json = subcircuitInstancesToJson(instances);
    REQUIRE(json.size() == 2);

    const std::vector<std::pair<SubcircuitDef, QPointF>> decoded =
        subcircuitInstancesFromJson(json);
    REQUIRE(decoded.size() == 2);
    definitionsEqual(def, decoded[0].first);
    definitionsEqual(def, decoded[1].first);
    CHECK(decoded[0].second == QPointF(12.5, -7.25));
    CHECK(decoded[1].second == QPointF(-40, 99));

    SECTION("malformed entries are skipped")
    {
        QJsonArray with_bad = json;
        with_bad.append(QJsonObject {});
        CHECK(subcircuitInstancesFromJson(with_bad).size() == 2);
    }
    SECTION("null items are not serialized")
    {
        std::vector<const QtCircuit*> with_null {first.get(), nullptr,
                                                 second.get()};
        CHECK(subcircuitInstancesToJson(with_null).size() == 2);
    }
}

// ----- Saving subcircuits with the circuit --------------------------------

#include <QGraphicsItem>
#include "network/protocol.h"
#include "save/save.h"
#include "ui/circuitscene/circuitscene.h"
#include "ui/subcircuit/subcircuitlibrary.h"

namespace
{
QList<QtCircuit*> circuitsIn(const CircuitScene& scene)
{
    QList<QtCircuit*> out;
    for (QtComponent* c : scene.components())
        if (auto* circuit = dynamic_cast<QtCircuit*>(c))
            out << circuit;
    return out;
}
} // namespace

TEST_CASE("createSubcircuit embeds a selected subcircuit instance")
{
    guiApp();
    CircuitScene scene("embed-instance");
    auto* sw = new QtSwitch("S");
    scene.doAddComponent(sw, QPointF(0, 0));
    auto* inner = new QtCircuit(makeSerializedDef());
    scene.doAddComponent(inner, QPointF(200, 0));
    scene.doConnect(sw->outputPin(0), inner->inputPin(0));
    REQUIRE(inner->inputPin(0)->wires().size() == 1);

    scene.clearSelection();
    sw->setSelected(true);
    inner->setSelected(true);

    const std::optional<SubcircuitDef> def = scene.createSubcircuit("Outer");
    REQUIRE(def.has_value());
    if (!def.has_value())
        return;

    CHECK(def->name == "Outer");
    CHECK(def->inputs.size() == 1); // the switch became an input port
    REQUIRE(def->components.size() == 1);
    CHECK(def->components[0].kind == BasicComponents::QTCIRCUIT);
    CHECK(def->components[0].nested == 0);
    REQUIRE(def->nested.size() == 1);
    definitionsEqual(def->nested[0], makeSerializedDef());

    // The selection was replaced by one item carrying the embedded def.
    const QList<QtCircuit*> circuits = circuitsIn(scene);
    REQUIRE(circuits.size() == 1);
    definitionsEqual(circuits[0]->definition(), def.value());
}

TEST_CASE("save: subcircuit instances and the library round-trip")
{
    guiApp();
    CircuitScene scene("main");
    auto* sw = new QtSwitch("A");
    scene.doAddComponent(sw, QPointF(-100, 0));
    auto* circuit = new QtCircuit(makeSerializedDef());
    circuit->setLabel(QStringLiteral("U1"));
    scene.doAddComponent(circuit, QPointF(40, 60));
    scene.doConnect(sw->outputPin(0), circuit->inputPin(1));

    SubcircuitLibrary library;
    library.add(makeSerializedDef());
    SubcircuitDef only_in_library = makeSerializedDef();
    only_in_library.name = "Spare";
    library.add(only_in_library);

    const QByteArray json = circuitToJson(scene, &library);

    CircuitScene loaded("main");
    SubcircuitLibrary loaded_library;
    loaded_library.add(SubcircuitDef {}); // stale entry: must be cleared
    REQUIRE(circuitFromJson(loaded, json, &loaded_library));

    const QList<QtCircuit*> circuits = circuitsIn(loaded);
    REQUIRE(circuits.size() == 1);
    definitionsEqual(circuits[0]->definition(), makeSerializedDef());
    CHECK(circuits[0]->label() == "U1");
    CHECK(circuits[0]->pos() == QPointF(40, 60));
    REQUIRE(circuits[0]->inputPin(1)->wires().size() == 1);
    CHECK(circuits[0]->inputPin(1)->wires().front()->from()->owner()->kind() ==
          BasicComponents::SWITCH);

    REQUIRE(loaded_library.definitions().size() == 2);
    CHECK(loaded_library.contains("RoundTrip"));
    CHECK(loaded_library.contains("Spare"));

    // and saving the loaded circuit writes the same file again
    CHECK(circuitToJson(loaded, &loaded_library) == json);
}

TEST_CASE("save: an instance's own definition survives without the library")
{
    guiApp();
    CircuitScene scene("main");
    SubcircuitDef edited = makeSerializedDef();
    edited.components[0].kind = BasicComponents::BUFFER;
    scene.doAddComponent(new QtCircuit(edited), QPointF(0, 0));

    // no library passed: older callers, and files saved before libraries
    const QByteArray json = circuitToJson(scene);

    CircuitScene loaded("main");
    SubcircuitLibrary library;
    REQUIRE(circuitFromJson(loaded, json, &library));
    const QList<QtCircuit*> circuits = circuitsIn(loaded);
    REQUIRE(circuits.size() == 1);
    CHECK(circuits[0]->definition().components[0].kind ==
          BasicComponents::BUFFER);
    // the instance's definition is adopted so it can be placed again
    CHECK(library.contains("RoundTrip"));
}

TEST_CASE("protocol: subcircuit definitions survive encode/decode")
{
    proto::Op add;
    add.type = proto::OpType::ADD;
    add.id = 7;
    add.kind = quint8(BasicComponents::QTCIRCUIT);
    add.nIn = 2;
    add.nOut = 1;
    add.def = subcircuitToBytes(makeSerializedDef());

    proto::Op set_def;
    set_def.type = proto::OpType::SET_DEFINITION;
    set_def.id = 7;
    set_def.def = add.def;

    const auto msg =
        proto::decode(proto::encode({proto::MsgType::OPS, 3, {add, set_def}}));
    REQUIRE(msg);
    if (msg.has_value())
    {
        REQUIRE(msg.value().ops.size() == 2);
        CHECK(msg.value().ops[0].type == proto::OpType::ADD);
        CHECK(msg.value().ops[1].type == proto::OpType::SET_DEFINITION);
        CHECK(msg.value().ops[1].id == 7);
        for (const proto::Op& op : msg.value().ops)
        {
            const auto def = subcircuitFromBytes(op.def);
            REQUIRE(def);
            if (def.has_value())
                definitionsEqual(def.value(), makeSerializedDef());
        }
    }
}
