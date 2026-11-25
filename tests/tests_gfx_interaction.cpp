#include <catch2/catch_test_macros.hpp>

#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QPoint>
#include <QPointF>
#include <QtTest/QTest>
#include <QWidget>

#include "tests_gfx_support.h"

#include "../src/app/circuitview/circuitview.h"
#include "../src/app/circuitscene/circuitscene.h"
#include "../src/app/qtwrappers/qtwrappers.h"
#include "../src/app/theme.h"

namespace
{
// Wires are identified by their pin pair, never by pointer: undo recreates
// them. The preview, if one is left behind, is the only other path item.
int countWires(const QGraphicsScene& scene)
{
    int n = 0;
    for (QGraphicsItem* item : scene.items())
        if (qgraphicsitem_cast<QtWire*>(item))
            ++n;
    return n;
}

int countPreviews(const QGraphicsScene& scene)
{
    int n = 0;
    for (QGraphicsItem* item : scene.items())
        if (qgraphicsitem_cast<QtWire*>(item) == nullptr &&
            qgraphicsitem_cast<QGraphicsPathItem*>(item) != nullptr)
            ++n;
    return n;
}

QtWire* onlyWire(QtPin* out)
{
    REQUIRE(out->wires().size() == 1);
    return out->wires().first();
}

// QGraphicsView maps its viewport mouse coordinates to scene coordinates, so
// assertions can be written in scene space while events go to the viewport.
QPoint toViewport(CircuitView* view, const QPointF& scenePos)
{
    return view->mapFromScene(scenePos);
}

void clickView(CircuitView* view, const QPointF& scenePos)
{
    view->centerOn(scenePos);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
                      toViewport(view, scenePos));
}

void dragView(CircuitView* view, const QPointF& from, const QPointF& to)
{
    // Keep the transform fixed between press and release: both endpoints must
    // use the same scene-to-viewport mapping.
    view->centerOn((from + to) / 2);
    QWidget* vp = view->viewport();
    const QPoint a = toViewport(view, from);
    const QPoint b = toViewport(view, to);
    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, a);
    QTest::mouseMove(vp, b);
    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, b);
}

// One switch feeding one LED. Pins land on (60,20) and (210,20).
struct Fixture
{
    CircuitScene scene {"interaction"};
    QtSwitch* sw = new QtSwitch("S");
    QtLed* led = new QtLed("L");
    QtPin* out = sw->outputPin(0);
    QtPin* in = led->inputPin(0);
    CircuitView view {&scene};

    Fixture()
    {
        scene.addComponent(sw, QPointF(0, 0));
        scene.addComponent(led, QPointF(200, 0));
        view.resize(800, 600);
    }
};
} // namespace

TEST_CASE("drag from output pin to input pin wires them")
{
    guiApp();
    Fixture f;

    const int before = f.scene.undoStack()->count();
    dragView(&f.view, f.out->scenePos(), f.in->scenePos());

    REQUIRE(f.scene.undoStack()->count() == before + 1);
    REQUIRE(countWires(f.scene) == 1);
    REQUIRE(countPreviews(f.scene) == 0);
    REQUIRE(f.out->wires().size() == 1);
    REQUIRE(f.in->wires().size() == 1);
    QtWire* wire = f.out->wires().first();
    CHECK(wire == f.in->wires().first());
    CHECK(wire->from() == f.out);
    CHECK(wire->to() == f.in);
    CHECK(f.in->net() == f.out->net());
    CHECK(f.in->state() == f.out->state());
}

TEST_CASE("source toggle propagates through the new wire")
{
    guiApp();
    Fixture f;

    dragView(&f.view, f.out->scenePos(), f.in->scenePos());
    REQUIRE(countWires(f.scene) == 1);

    const int before = f.scene.undoStack()->count();
    f.scene.toggleSwitch(f.sw);

    CHECK(f.scene.undoStack()->count() == before + 1);
    CHECK(f.sw->get_state() == State::ON);
    CHECK(f.out->state() == State::ON);
    CHECK(f.out->net()->get_state() == State::ON);
    REQUIRE(f.in->net() == f.out->net());
    CHECK(f.in->state() == State::ON);
    CHECK(f.led->get_state() == State::ON);
}

TEST_CASE("invalid wire drags change nothing")
{
    guiApp();
    CircuitScene scene {"invalid"};
    auto* sw = new QtSwitch("S");
    auto* sw2 = new QtSwitch("S2");
    auto* led = new QtLed("L");
    auto* gate = new QtGate(BasicComponents::AND, "G");
    scene.addComponent(sw, QPointF(0, 0));
    scene.addComponent(sw2, QPointF(200, 0));
    scene.addComponent(led, QPointF(400, 0));
    scene.addComponent(gate, QPointF(600, 0));
    CircuitView view(&scene);
    view.resize(800, 600);

    const int before = scene.undoStack()->count();
    QtPin* out = sw->outputPin(0);
    QtPin* in = led->inputPin(0);

    SECTION("same direction is rejected")
    {
        dragView(&view, out->scenePos(), sw2->outputPin(0)->scenePos());
        CHECK(out->wires().isEmpty());
        CHECK(sw2->outputPin(0)->wires().isEmpty());
    }

    SECTION("same component is rejected")
    {
        dragView(&view, gate->outputPin(0)->scenePos(),
                 gate->inputPin(0)->scenePos());
        CHECK(gate->outputPin(0)->wires().isEmpty());
        CHECK(gate->inputPin(0)->wires().isEmpty());
    }

    SECTION("release on empty canvas is rejected")
    {
        dragView(&view, out->scenePos(), QPointF(700, 300));
        CHECK(out->wires().isEmpty());
        CHECK(in->wires().isEmpty());
    }

    CHECK(scene.undoStack()->count() == before);
    CHECK(countWires(scene) == 0);
    CHECK(countPreviews(scene) == 0);
}

// Exposes the known connectPins defect (fixed in Task 04): the replaced
// driver is taken from ->to() (the input) instead of the old wire's ->from().
TEST_CASE("rewire undo restores the original driver")
{
    guiApp();
    CircuitScene scene {"rewire"};
    auto* first = new QtSwitch("A");
    auto* second = new QtSwitch("B");
    auto* led = new QtLed("L");
    scene.addComponent(first, QPointF(0, 0));
    scene.addComponent(second, QPointF(0, 100));
    scene.addComponent(led, QPointF(200, 0));
    CircuitView view(&scene);
    view.resize(800, 600);

    QtPin* outA = first->outputPin(0);
    QtPin* outB = second->outputPin(0);
    QtPin* in = led->inputPin(0);
    dragView(&view, outA->scenePos(), in->scenePos());
    REQUIRE(countWires(scene) == 1);
    REQUIRE(onlyWire(outA)->to() == in);
    const int wired = scene.undoStack()->count();

    dragView(&view, outB->scenePos(), in->scenePos());
    REQUIRE(scene.undoStack()->count() == wired + 1);
    REQUIRE(countWires(scene) == 1);
    REQUIRE(onlyWire(outB)->from() == outB);
    REQUIRE(onlyWire(outB)->to() == in);

    scene.undoStack()->undo();
    REQUIRE(countWires(scene) == 1);
    QtWire* restored = onlyWire(in);
    CHECK(restored->from() == outA); // original driver comes back
    CHECK(restored->to() == in);
    CHECK(restored->from() != restored->to()); // no self-wire

    scene.undoStack()->redo();
    REQUIRE(countWires(scene) == 1);
    QtWire* redone = onlyWire(in);
    CHECK(redone->from() == outB);
    CHECK(redone->to() == in);
    CHECK(redone->from() != redone->to());
}

// The same wrong "replaced" pin keeps the already-wired early return dead,
// so this also stays red until the Task 04 connectPins fix.
TEST_CASE("duplicate connect is a no-op")
{
    guiApp();
    Fixture f;

    dragView(&f.view, f.out->scenePos(), f.in->scenePos());
    REQUIRE(countWires(f.scene) == 1);
    const int wired = f.scene.undoStack()->count();

    REQUIRE(f.scene.connectPins(f.out, f.in));

    CHECK(f.scene.undoStack()->count() == wired);
    CHECK(countWires(f.scene) == 1);
    CHECK(onlyWire(f.out)->from() == f.out);
    CHECK(onlyWire(f.out)->to() == f.in);
}

TEST_CASE("delete and undo restore wires by pin pair")
{
    guiApp();

    SECTION("selected wire")
    {
        Fixture f;
        dragView(&f.view, f.out->scenePos(), f.in->scenePos());
        QtWire* wire = onlyWire(f.out);
        wire->setSelected(true);
        const int wired = f.scene.undoStack()->count();

        f.scene.deleteSelected();
        CHECK(countWires(f.scene) == 0);
        CHECK(f.scene.undoStack()->count() == wired + 1);

        f.scene.undoStack()->undo();
        REQUIRE(countWires(f.scene) == 1);
        CHECK(onlyWire(f.out)->from() == f.out);
        CHECK(onlyWire(f.out)->to() == f.in);
    }

    SECTION("component with wires")
    {
        Fixture f;
        dragView(&f.view, f.out->scenePos(), f.in->scenePos());
        f.led->setSelected(true);
        const int wired = f.scene.undoStack()->count();
        REQUIRE(f.scene.components().size() == 2);

        f.scene.deleteSelected();
        CHECK(f.scene.components().size() == 1);
        CHECK(countWires(f.scene) == 0);
        CHECK(f.scene.undoStack()->count() == wired + 1);

        f.scene.undoStack()->undo();
        CHECK(f.scene.components().size() == 2);
        REQUIRE(countWires(f.scene) == 1);
        CHECK(onlyWire(f.out)->from() == f.out);
        CHECK(onlyWire(f.out)->to() == f.in);
    }
}

TEST_CASE("component drag undo and redo")
{
    guiApp();
    CircuitScene scene {"drag"};
    auto* led = new QtLed("L");
    scene.addComponent(led, QPointF(200, 0));
    CircuitView view(&scene);
    view.resize(800, 600);

    const QPointF before = led->pos();
    const int beforeCount = scene.undoStack()->count();
    // (40,20) is the LED body centre, well away from its input pin at (10,20).
    dragView(&view, QPointF(240, 20), QPointF(290, 50));

    const QPointF moved = led->pos();
    CHECK(moved == QPointF(250, 30));
    CHECK(scene.undoStack()->count() == beforeCount + 1);

    scene.undoStack()->undo();
    CHECK(led->pos() == before);

    scene.undoStack()->redo();
    CHECK(led->pos() == moved);
}

// Exposes the known switch hit-box defect (fixed in Task 04): the tested
// rect is offset 10px left of the painted body.
TEST_CASE("switch click toggles painted body only")
{
    guiApp();

    SECTION("painted body toggles")
    {
        CircuitScene scene {"switch-body"};
        auto* sw = new QtSwitch("S");
        scene.addComponent(sw, QPointF(0, 0));
        CircuitView view(&scene);
        view.resize(800, 600);

        const int before = scene.undoStack()->count();
        // The painted body spans local x 10..50; x=45 is inside it.
        clickView(&view, QPointF(45, 20));
        CHECK(sw->get_state() == State::ON);
        CHECK(scene.undoStack()->count() == before + 1);
    }

    SECTION("left margin outside the painted body does not toggle")
    {
        CircuitScene scene {"switch-margin"};
        auto* sw = new QtSwitch("S");
        scene.addComponent(sw, QPointF(0, 0));
        CircuitView view(&scene);
        view.resize(800, 600);

        const int before = scene.undoStack()->count();
        // Local x=5 is outside the painted body (which starts at x=10).
        clickView(&view, QPointF(5, 20));
        CHECK(sw->get_state() == State::OFF);
        CHECK(scene.undoStack()->count() == before);
    }

    SECTION("a drag does not toggle")
    {
        CircuitScene scene {"switch-drag"};
        auto* sw = new QtSwitch("S");
        scene.addComponent(sw, QPointF(0, 0));
        CircuitView view(&scene);
        view.resize(800, 600);

        const int before = scene.undoStack()->count();
        dragView(&view, QPointF(45, 20), QPointF(85, 20));
        CHECK(sw->get_state() == State::OFF);
        CHECK(sw->pos() == QPointF(40, 0));
        CHECK(scene.undoStack()->count() == before + 1); // the drag only
    }
}
