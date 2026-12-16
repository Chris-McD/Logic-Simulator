#include <QAbstractButton>
#include <QAbstractItemView>
#include <QColor>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGuiApplication>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QStatusBar>
#include <QTimer>
#include <QTreeWidget>
#include <QWidget>
#include <QtTest/QTest>
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <optional>
#include "./tests_gfx_support.h"
#include "ui/circuitscene/circuitscene.h"
#include "ui/circuitview/circuitview.h"
#include "ui/circuitview/navbreadcrumbs.h"
#include "ui/mainwindow/componentlibrary/componentlibrary.h"
#include "ui/mainwindow/mainwindow.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/qtwrappers/qtport/qtport.h"
#include "ui/qtwrappers/qtwrappers.h"
#include "ui/subcircuit/subcircuitlibrary.h"
#include "ui/theme.h"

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
QPoint toViewport(CircuitView* view, const QPointF& scene_pos)
{
    return view->mapFromScene(scene_pos);
}

void clickView(CircuitView* view, const QPointF& scene_pos)
{
    view->centerOn(scene_pos);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
                      toViewport(view, scene_pos));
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

// A switch feeding a NOT gate feeding an LED, plus a second LED listening to
// the gate's output: that last wire crosses the collapse boundary.
struct CollapseFixture
{
    CircuitScene scene {"collapse"};
    QtSwitch* sw = new QtSwitch("S");
    QtGate* gate = new QtGate(BasicComponents::NOT, "G");
    QtLed* led = new QtLed("L");
    QtLed* outside = new QtLed("X");
    CircuitView view {&scene};

    CollapseFixture()
    {
        scene.addComponent(sw, QPointF(0, 0));
        scene.addComponent(gate, QPointF(200, 0));
        scene.addComponent(led, QPointF(400, 0));
        scene.addComponent(outside, QPointF(400, 200));
        view.resize(800, 600);

        scene.connectPins(sw->outputPin(0), gate->inputPin(0));
        scene.connectPins(gate->outputPin(0), led->inputPin(0));
        scene.connectPins(gate->outputPin(0), outside->inputPin(0));
    }

    void selectBlock(bool include_wires = false)
    {
        scene.clearSelection();
        sw->setSelected(true);
        gate->setSelected(true);
        led->setSelected(true);
        if (include_wires)
        {
            // Both wires completely inside the selection. The gate-to-outside
            // wire crosses the boundary and is deliberately left unselected.
            onlyWire(sw->outputPin(0))->setSelected(true);
            gate->outputPin(0)->wires().first()->setSelected(true);
        }
    }
};

QList<WireEnds> allWireEnds(const QGraphicsScene& scene)
{
    QList<WireEnds> ends;
    for (QGraphicsItem* item : scene.items())
        if (auto* w = qgraphicsitem_cast<QtWire*>(item))
            ends << WireEnds {w->from(), w->to()};
    return ends;
}

// Pins outlive the undo commands that own their components, so the same
// pin pointers can be compared before and after undo/redo.
bool sameWires(const QList<WireEnds>& a, const QList<WireEnds>& b)
{
    if (a.size() != b.size())
        return false;
    for (const WireEnds& e : a)
    {
        bool found = false;
        for (const WireEnds& other : b)
            if (e.out == other.out && e.in == other.in)
            {
                found = true;
                break;
            }
        if (!found)
            return false;
    }
    return true;
}

// A wire is dangling if either owner has left the scene.
bool hasDanglingWire(const QGraphicsScene& scene)
{
    for (QGraphicsItem* item : scene.items())
        if (auto* w = qgraphicsitem_cast<QtWire*>(item))
        {
            if (!w->from() || !w->to() || !w->from()->owner() ||
                !w->to()->owner())
                return true;
            if (w->from()->owner()->scene() != &scene ||
                w->to()->owner()->scene() != &scene)
                return true;
        }
    return false;
}

QtCircuit* onlyCircuit(const QGraphicsScene& scene)
{
    QtCircuit* found = nullptr;
    for (QGraphicsItem* item : scene.items())
        if (auto* c = qgraphicsitem_cast<QtCircuit*>(item))
        {
            REQUIRE(found == nullptr);
            found = c;
        }
    REQUIRE(found != nullptr);
    return found;
}
} // namespace

// Expose menu construction so tests can inspect the actions the view shows on
// a real right-click without opening a popup menu on the offscreen platform.
namespace gfx_context_test
{
class MenuView : public CircuitView
{
public:
    using CircuitView::buildContextMenu;
    using CircuitView::CircuitView;
};

QAction* findAction(const QMenu* menu, const QString& text)
{
    for (QAction* a : menu->actions())
        if (a->text() == text)
            return a;
    return nullptr;
}

// Drives the view's LIVE context-menu path (contextMenuEvent -> itemAt ->
// exec) at a scene position: the event lands on the viewport like a real
// right-click, and the popup is closed from a zero-timer so exec() returns.
// The action texts are collected while the menu is alive — contextMenuEvent
// owns it and destroys it on return. Returns false when no menu was built.
bool contextMenuAt(CircuitView& view, const QPointF& scene_pos,
                   QStringList* texts)
{
    view.centerOn(scene_pos);
    const QPoint vp = toViewport(&view, scene_pos);
    bool seen = false;
    QTimer::singleShot(0, [&] {
        const auto menus = view.findChildren<QMenu*>();
        if (menus.isEmpty())
            return;
        seen = true;
        QMenu* menu = menus.last();
        for (QAction* a : menu->actions())
            texts->append(a->text());
        menu->close();
    });
    QContextMenuEvent ev(QContextMenuEvent::Mouse, vp,
                         view.viewport()->mapToGlobal(vp));
    QApplication::sendEvent(view.viewport(), &ev);
    return seen;
}

} // namespace gfx_context_test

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

    QtPin* out_a = first->outputPin(0);
    QtPin* out_b = second->outputPin(0);
    QtPin* in = led->inputPin(0);
    dragView(&view, out_a->scenePos(), in->scenePos());
    REQUIRE(countWires(scene) == 1);
    REQUIRE(onlyWire(out_a)->to() == in);
    const int wired = scene.undoStack()->count();

    dragView(&view, out_b->scenePos(), in->scenePos());
    REQUIRE(scene.undoStack()->count() == wired + 1);
    REQUIRE(countWires(scene) == 1);
    REQUIRE(onlyWire(out_b)->from() == out_b);
    REQUIRE(onlyWire(out_b)->to() == in);

    scene.undoStack()->undo();
    REQUIRE(countWires(scene) == 1);
    QtWire* restored = onlyWire(in);
    CHECK(restored->from() == out_a); // original driver comes back
    CHECK(restored->to() == in);
    CHECK(restored->from() != restored->to()); // no self-wire

    scene.undoStack()->redo();
    REQUIRE(countWires(scene) == 1);
    QtWire* redone = onlyWire(in);
    CHECK(redone->from() == out_b);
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
    const int before_count = scene.undoStack()->count();
    // (40,20) is the LED body centre, well away from its input pin at (10,20).
    dragView(&view, QPointF(240, 20), QPointF(290, 50));

    const QPointF moved = led->pos();
    CHECK(moved == QPointF(250, 30));
    CHECK(scene.undoStack()->count() == before_count + 1);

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

TEST_CASE("createSubcircuit replaces selection and preserves boundary wires")
{
    guiApp();
    CollapseFixture f;

    const int before = f.scene.undoStack()->count();
    f.scene.clearSelection();
    CHECK_FALSE(f.scene.createSubcircuit("Empty").has_value());
    CHECK(f.scene.undoStack()->count() == before);

    f.selectBlock();
    const std::optional<SubcircuitDef> def = f.scene.createSubcircuit("Block");
    REQUIRE(def.has_value());
    if (def.has_value())
    {
        CHECK(def.value().name == "Block");
        CHECK(def.value().inputs.size() == 1);
        CHECK(def.value().outputs.size() == 1);
        CHECK(def.value().components.size() == 1);
    }
    CHECK(f.scene.undoStack()->count() == before + 1); // one macro

    QtCircuit* circ = onlyCircuit(f.scene);
    CHECK(circ->inputPins().size() == 1);
    CHECK(circ->outputPins().size() == 1);

    // The three selected components are gone; the outside LED and the new
    // subcircuit are the two remaining scene components.
    CHECK(f.scene.components().size() == 2);
    CHECK(f.sw->scene() == nullptr);
    CHECK(f.gate->scene() == nullptr);
    CHECK(f.led->scene() == nullptr);
    CHECK(f.outside->scene() == &f.scene);

    // The LED's old net is now the circuit output: its outside sibling keeps
    // reading the same net through the new output pin.
    QtPin* out = circ->outputPin(0);
    QtPin* in = f.outside->inputPin(0);
    REQUIRE(out->wires().size() == 1);
    CHECK(out->wires().first()->from() == out);
    CHECK(out->wires().first()->to() == in);
    CHECK(out->net() == in->net());
    CHECK(countWires(f.scene) == 1);
    CHECK(!hasDanglingWire(f.scene));
}

TEST_CASE("createSubcircuit undo and redo restore topology")
{
    guiApp();
    CollapseFixture f;

    const QList<WireEnds> original_wires = allWireEnds(f.scene);
    REQUIRE(original_wires.size() == 3);
    const int before = f.scene.undoStack()->count();

    // Selecting the internal wires too exercises the Disconnect commands.
    f.selectBlock(true);
    REQUIRE(f.scene.createSubcircuit("Block").has_value());
    REQUIRE(f.scene.undoStack()->count() == before + 1);
    CHECK(countWires(f.scene) == 1);
    CHECK(!hasDanglingWire(f.scene));

    f.scene.undoStack()->undo();
    CHECK(f.scene.components().size() == 4);
    for (QtComponent* c :
         {static_cast<QtComponent*>(f.sw), static_cast<QtComponent*>(f.gate),
          static_cast<QtComponent*>(f.led),
          static_cast<QtComponent*>(f.outside)})
        CHECK(c->scene() == &f.scene);
    CHECK(allWireEnds(f.scene).size() == original_wires.size());
    CHECK(sameWires(allWireEnds(f.scene), original_wires));
    CHECK(countWires(f.scene) == 3);
    CHECK(!hasDanglingWire(f.scene));

    f.scene.undoStack()->redo();
    CHECK(onlyCircuit(f.scene) != nullptr);
    CHECK(f.scene.components().size() == 2); // outside LED + subcircuit
    CHECK(countWires(f.scene) == 1);
    CHECK(!hasDanglingWire(f.scene));
    QtPin* out = onlyCircuit(f.scene)->outputPin(0);
    REQUIRE(out->wires().size() == 1);
    CHECK(out->wires().first()->to() == f.outside->inputPin(0));

    f.scene.undoStack()->undo();
    CHECK(sameWires(allWireEnds(f.scene), original_wires));
    CHECK(!hasDanglingWire(f.scene));
}

TEST_CASE("subcircuit library places independent instances")
{
    guiApp();

    SubcircuitDef def;
    def.name = "Inv";
    def.inputs = {{"A", 0, 20}};
    def.outputs = {{"Y", 80, 20}};
    def.components = {{BasicComponents::NOT, "G", 40, 20}};
    def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                 {{0, 0, false, true}, {0, 0, true, true}}};

    SubcircuitLibrary library;
    REQUIRE(library.add(def));
    CHECK(library.contains("Inv"));
    CHECK_FALSE(library.contains("Missing"));
    CHECK_FALSE(library.add(def)); // duplicates by name are rejected
    CHECK(library.definitions().size() == 1);

    const SubcircuitDef* stored = library.get("Inv");
    REQUIRE(stored != nullptr);
    CHECK(stored->name == "Inv");
    CHECK(stored->outputs.size() == 1);
    CHECK(library.get("Missing") == nullptr);

    // Definitions are stored by value, not by reference to the source.
    def.name = "Changed";
    CHECK(library.get("Inv") != nullptr);
    CHECK(library.get("Changed") == nullptr);

    // Placing the same definition twice must produce two distinct items.
    CircuitScene scene("library");
    auto* first = new QtCircuit(*stored);
    auto* second = new QtCircuit(*stored);
    scene.addComponent(first, QPointF(0, 0));
    scene.addComponent(second, QPointF(200, 0));

    REQUIRE(first != second);
    CHECK(first->scene() == &scene);
    CHECK(second->scene() == &scene);
    CHECK(first->type() == QtCircuit::Type);
    CHECK(second->type() == QtCircuit::Type);
    CHECK(first->inputPins().size() == second->inputPins().size());
    CHECK(first->outputPins().size() == second->outputPins().size());
    REQUIRE(first->inputPins().size() == 1);
    REQUIRE(first->outputPins().size() == 1);
    CHECK(first->inputPin(0) != second->inputPin(0));
    CHECK(first->outputPin(0) != second->outputPin(0));

    int circuits = 0;
    for (QGraphicsItem* item : scene.items())
        if (qgraphicsitem_cast<QtCircuit*>(item))
            ++circuits;
    CHECK(circuits == 2);
}

TEST_CASE("context menu creates a subcircuit from a selection")
{
    guiApp();
    CircuitScene scene("create-menu");
    auto* sw = new QtSwitch("S");
    auto* gate = new QtGate(BasicComponents::NOT, "G");
    auto* led = new QtLed("L");
    scene.addComponent(sw, QPointF(0, 0));
    scene.addComponent(gate, QPointF(200, 0));
    scene.addComponent(led, QPointF(400, 0));
    scene.connectPins(sw->outputPin(0), gate->inputPin(0));
    scene.connectPins(gate->outputPin(0), led->inputPin(0));

    scene.clearSelection();
    sw->setSelected(true);
    gate->setSelected(true);
    led->setSelected(true);
    gfx_context_test::MenuView view(&scene);
    view.resize(800, 600);

    std::unique_ptr<QMenu> menu = view.buildContextMenu(gate);
    QAction* create =
        gfx_context_test::findAction(menu.get(), "Create Subcircuit");
    REQUIRE(create != nullptr);

    const int before = scene.undoStack()->count();
    view.createSubcircuitFromSelection("Block");

    CHECK(scene.undoStack()->count() == before + 1);
    QtCircuit* circuit = onlyCircuit(scene);
    CHECK(circuit->inputPins().size() == 1);
    CHECK(circuit->outputPins().size() == 1);
    CHECK(view.library().contains("Block"));
    CHECK(view.library().definitions().size() == 1);
    CHECK(view.library().get("Block")->name == "Block");
}

TEST_CASE("context menu rename still works")
{
    guiApp();
    CircuitScene scene("rename-menu");
    auto* sw = new QtSwitch("S");
    scene.addComponent(sw, QPointF(0, 0));
    gfx_context_test::MenuView view(&scene);
    view.resize(800, 600);

    std::unique_ptr<QMenu> menu = view.buildContextMenu(sw);
    QAction* rename = gfx_context_test::findAction(menu.get(), "Rename");
    REQUIRE(rename != nullptr);
    CHECK(gfx_context_test::findAction(menu.get(), "Create Subcircuit") ==
          nullptr);

    const int before = scene.undoStack()->count();
    view.renameComponent(sw, "Renamed");

    CHECK(sw->label() == "Renamed");
    CHECK(scene.undoStack()->count() == before + 1);
    CHECK(view.library().definitions().empty());
    CHECK_FALSE(view.library().contains("Renamed"));
}

TEST_CASE("editing one subcircuit instance rebuilds only that instance")
{
    guiApp();

    // The definition a library would hold: a 2-input AND with one inner gate.
    SubcircuitDef library_def;
    library_def.name = "AND2";
    library_def.inputs = {{"A", 0, 10}, {"B", 0, 30}};
    library_def.outputs = {{"Y", 80, 20}};
    library_def.components = {{BasicComponents::AND, "G", 40, 20}};
    library_def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                         {{1, 0, true, false}, {0, 1, false, false}},
                         {{0, 0, false, true}, {0, 0, true, true}}};

    SubcircuitLibrary library;
    REQUIRE(library.add(library_def));

    CircuitScene scene("edit-instance");
    auto* first = new QtCircuit(library_def);
    auto* sibling = new QtCircuit(library_def);
    scene.addComponent(first, QPointF(0, 0));
    scene.addComponent(sibling, QPointF(200, 0));

    auto* a0 = new QtSwitch("A0");
    auto* a1 = new QtSwitch("A1");
    auto* b0 = new QtSwitch("B0");
    auto* b1 = new QtSwitch("B1");
    auto* ya = new QtLed("YA");
    auto* yb = new QtLed("YB");
    scene.addComponent(a0, QPointF(-200, 0));
    scene.addComponent(a1, QPointF(-200, 100));
    scene.addComponent(b0, QPointF(400, 0));
    scene.addComponent(b1, QPointF(400, 100));
    scene.addComponent(ya, QPointF(400, 200));
    scene.addComponent(yb, QPointF(600, 200));

    REQUIRE(scene.connectPins(a0->outputPin(0), first->inputPin(0)));
    REQUIRE(scene.connectPins(a1->outputPin(0), first->inputPin(1)));
    REQUIRE(scene.connectPins(b0->outputPin(0), sibling->inputPin(0)));
    REQUIRE(scene.connectPins(b1->outputPin(0), sibling->inputPin(1)));
    REQUIRE(scene.connectPins(first->outputPin(0), ya->inputPin(0)));
    REQUIRE(scene.connectPins(sibling->outputPin(0), yb->inputPin(0)));

    scene.toggleSwitch(a0);
    scene.toggleSwitch(a1);
    scene.toggleSwitch(b0);
    scene.toggleSwitch(b1);
    scene.simulate();
    REQUIRE(ya->get_state() == State::ON); // 1 AND 1
    REQUIRE(yb->get_state() == State::ON);

    // Apply a drill-down edit to one instance: edit a private copy of
    // definition(), then hand the result to rebuild(). Copy that definition
    // and change its single inner gate from AND to NOT here.
    SubcircuitDef edited = first->definition();
    REQUIRE(edited.components[0].kind == BasicComponents::AND);
    edited.components[0].kind = BasicComponents::NOT;
    REQUIRE(edited.components[0].kind == BasicComponents::NOT);

    // Preparing the edit has not touched the instance or the library.
    CHECK(first->definition().components[0].kind == BasicComponents::AND);
    CHECK(sibling->definition().components[0].kind == BasicComponents::AND);
    const SubcircuitDef* stored = library.get("AND2");
    REQUIRE(stored != nullptr);
    CHECK(stored->components[0].kind == BasicComponents::AND);

    REQUIRE(first->rebuild(edited));

    // Only the edited instance's local definition changes.
    CHECK(first->definition().components[0].kind == BasicComponents::NOT);
    CHECK(sibling->definition().components[0].kind == BasicComponents::AND);
    CHECK(stored->components[0].kind == BasicComponents::AND);

    // Its simulated output changes while the sibling's stays put.
    scene.simulate();
    CHECK(ya->get_state() == State::OFF); // NOT(A = 1) = 0
    CHECK(yb->get_state() == State::ON);  // sibling still ANDs 1 and 1

    // A definition with a different pin count is rejected and leaves the
    // instance's definition and behaviour untouched.
    SubcircuitDef wrong_pins = edited;
    wrong_pins.inputs.push_back({"C", 0, 50});
    CHECK_FALSE(first->rebuild(wrong_pins));
    CHECK(first->definition().components[0].kind == BasicComponents::NOT);
    CHECK(first->definition().inputs.size() == 2);
    scene.simulate();
    CHECK(ya->get_state() == State::OFF);
    CHECK(yb->get_state() == State::ON);
}

TEST_CASE("subcircuit pins use canonical symmetric layout")
{
    guiApp();
    SubcircuitDef def;
    def.name = "Layout";
    def.inputs = {{"A", 137, 263}, {"B", -41.5, 908}};
    def.outputs = {{"Y", 777, -99}};
    def.components = {{BasicComponents::AND, "G", 40, 20}};
    def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                 {{1, 0, true, false}, {0, 1, false, false}},
                 {{0, 0, false, true}, {0, 0, true, true}}};

    auto item = std::make_unique<QtCircuit>(def);
    REQUIRE(item->inputPins().size() == 2);
    REQUIRE(item->outputPins().size() == 1);
    CHECK(item->inputPin(0)->pos() == QPointF(0, 10));
    CHECK(item->inputPin(1)->pos() == QPointF(0, 30));
    // One output centred between the two inputs: offset (2-1)/2 = 0.5.
    CHECK(item->outputPin(0)->pos() == QPointF(80, 20));

    // Layout must not rewrite the recorded source coordinates.
    CHECK(item->definition().inputs[0].x == 137);
    CHECK(item->definition().inputs[0].y == 263);
    CHECK(item->definition().inputs[1].x == -41.5);
    CHECK(item->definition().inputs[1].y == 908);
    CHECK(item->definition().outputs[0].x == 777);
    CHECK(item->definition().outputs[0].y == -99);
}

TEST_CASE("subcircuit rebuild repositions pins and wires")
{
    guiApp();
    CircuitScene scene("pin-layout-rebuild");
    SubcircuitDef def;
    def.name = "LayoutRebuild";
    def.inputs = {{"A", 137, 263}, {"B", -41.5, 908}};
    def.outputs = {{"Y", 777, -99}};
    def.components = {{BasicComponents::AND, "G", 40, 20}};
    def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                 {{1, 0, true, false}, {0, 1, false, false}},
                 {{0, 0, false, true}, {0, 0, true, true}}};

    auto* circuit = new QtCircuit(def);
    scene.addComponent(circuit, QPointF(100, 40));
    auto* led = new QtLed("L");
    scene.addComponent(led, QPointF(400, 40));
    REQUIRE(scene.connectPins(circuit->outputPin(0), led->inputPin(0)));

    QtPin* out = circuit->outputPin(0);
    QtWire* wire = onlyWire(out);
    CHECK(wire->path().elementAt(0) == out->scenePos());
    CHECK(wire->path().currentPosition() == led->inputPin(0)->scenePos());

    // Stand in for a stale pin left at a raw source coordinate: its wire
    // keeps the old route until rebuild refreshes it.
    out->setPos(999, 777);
    CHECK(wire->path().elementAt(0) != out->scenePos());

    SubcircuitDef edited = def;
    edited.inputs[0].x = -7;
    edited.inputs[0].y = 1234;
    edited.outputs[0].x = 55;
    edited.outputs[0].y = -456;
    REQUIRE(circuit->rebuild(edited));

    CHECK(circuit->inputPin(0)->pos() == QPointF(0, 10));
    CHECK(circuit->inputPin(1)->pos() == QPointF(0, 30));
    CHECK(out->pos() == QPointF(80, 20));
    CHECK(wire->path().elementAt(0) == out->scenePos());
    CHECK(wire->path().currentPosition() == led->inputPin(0)->scenePos());

    // The replacement definition still carries the new raw coordinates.
    CHECK(circuit->definition().inputs[0].x == -7);
    CHECK(circuit->definition().outputs[0].x == 55);
}

TEST_CASE("subcircuit output wire updates on creation")
{
    guiApp();
    CollapseFixture f;

    // An external driver feeds the new input port; the outside LED is already
    // wired to the output port by the collapse's boundary reconnection.
    auto* driver = new QtSwitch("D");
    f.scene.addComponent(driver, QPointF(-200, 0));

    f.selectBlock();
    REQUIRE(f.scene.createSubcircuit("Inv").has_value());

    QtCircuit* circuit = onlyCircuit(f.scene);
    // AC1: subcircuits are ordinary scene components.
    REQUIRE(f.scene.components().contains(circuit));
    REQUIRE(circuit->inputPins().size() == 1);
    REQUIRE(circuit->outputPins().size() == 1);
    REQUIRE(f.scene.connectPins(driver->outputPin(0), circuit->inputPin(0)));

    QtPin* out = circuit->outputPin(0);
    QtWire* wire = onlyWire(out);
    REQUIRE(wire->to() == f.outside->inputPin(0));

    // Driver OFF -> the inner NOT drives the output port ON. No explicit
    // scene.simulate() here: the collapse must sync the subcircuit's pins.
    CHECK(out->state() == State::ON);
    CHECK(Theme::stateColor(wire->from()->state()) == Theme::ON);

    // Driving the input again must also refresh the output pin and wire.
    f.scene.toggleSwitch(driver);
    CHECK(out->state() == State::OFF);
    CHECK(Theme::stateColor(wire->from()->state()) == Theme::OFF);
}

TEST_CASE("subcircuit output wire updates after rebuild")
{
    guiApp();
    CollapseFixture f;
    auto* driver = new QtSwitch("D");
    f.scene.addComponent(driver, QPointF(-200, 0));

    f.selectBlock();
    REQUIRE(f.scene.createSubcircuit("Inv").has_value());
    QtCircuit* circuit = onlyCircuit(f.scene);
    REQUIRE(f.scene.connectPins(driver->outputPin(0), circuit->inputPin(0)));

    QtPin* out = circuit->outputPin(0);
    QtWire* wire = onlyWire(out);
    REQUIRE(out->state() == State::ON); // creation already synced the pin

    SubcircuitDef edited = circuit->definition();
    REQUIRE(edited.components.size() == 1);
    REQUIRE(edited.components[0].kind == BasicComponents::NOT);
    edited.components[0].kind = BasicComponents::BUFFER;

    // The drill-down exit's apply step: the task 03 instance command. No
    // manual scene.simulate() in the test.
    f.scene.applyInstanceEdit(circuit, edited);

    CHECK(out->state() == State::OFF); // BUFFER(0) = 0
    CHECK(Theme::stateColor(wire->from()->state()) == Theme::OFF);

    // A later input change still keeps the rebuilt output pin in sync.
    f.scene.toggleSwitch(driver);
    CHECK(out->state() == State::ON);
    CHECK(Theme::stateColor(wire->from()->state()) == Theme::ON);
}

TEST_CASE("selectAllItems selects components and wires only")
{
    guiApp();
    CircuitScene scene("select-all");

    auto* sw = new QtSwitch("S");
    auto* led = new QtLed("L");
    scene.addComponent(sw, QPointF(0, 0));
    scene.addComponent(led, QPointF(200, 0));
    REQUIRE(scene.connectPins(sw->outputPin(0), led->inputPin(0)));

    // A subcircuit is an ordinary selectable component too.
    SubcircuitDef def;
    def.name = "Inv";
    def.inputs = {{"A", 0, 20}};
    def.outputs = {{"Y", 80, 20}};
    def.components = {{BasicComponents::NOT, "G", 40, 20}};
    def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                 {{0, 0, false, true}, {0, 0, true, true}}};
    auto* circuit = new QtCircuit(def);
    scene.addComponent(circuit, QPointF(400, 0));

    // Preselect one component; the rest are unselected.
    scene.clearSelection();
    sw->setSelected(true);
    REQUIRE(scene.selectedItems().size() == 1);

    const int before = scene.undoStack()->count();
    scene.selectAllItems();

    // AC3: selecting is not undoable.
    CHECK(scene.undoStack()->count() == before);

    // AC2: the three components (QtCircuit included) and the single wire are
    // selected, while pins — which lack ItemIsSelectable — are not.
    for (QGraphicsItem* item : scene.items())
    {
        if (item->flags() & QGraphicsItem::ItemIsSelectable)
            CHECK(item->isSelected());
        if (qgraphicsitem_cast<QtPin*>(item))
            CHECK_FALSE(item->isSelected());
    }
    CHECK(scene.selectedItems().size() == 4); // 3 components + 1 wire
    CHECK(scene.components().contains(circuit));
    REQUIRE(countWires(scene) == 1);
}

namespace
{

QTreeWidgetItem* findFolder(QTreeWidget* tree, const QString& text)
{
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        if (tree->topLevelItem(i)->text(0) == text)
            return tree->topLevelItem(i);
    return nullptr;
}

QStringList childNames(QTreeWidgetItem* folder)
{
    QStringList names;
    for (int i = 0; i < folder->childCount(); ++i)
        names << folder->child(i)->text(0);
    return names;
}

QTreeWidget* libraryTree(ComponentLibrary* library)
{
    auto* tree = library->findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    return tree;
}

} // namespace

// Exposes the protected drag-and-drop handlers so the tests can send events
// directly instead of driving a real drag gesture.
namespace gfx_drop_test
{
class DropView : public CircuitView
{
public:
    using CircuitView::CircuitView;
    using CircuitView::dragEnterEvent;
    using CircuitView::dropEvent;
};
} // namespace gfx_drop_test

TEST_CASE("ComponentLibrary lists and refreshes subcircuits")
{
    guiApp();

    ComponentLibrary library([](BasicComponents) { return QIcon(); });
    QTreeWidget* tree = libraryTree(&library);

    // The Circuits folder is always there but hidden while the library is
    // empty.
    QTreeWidgetItem* circuits = findFolder(tree, QStringLiteral("Circuits"));
    REQUIRE(circuits != nullptr);
    CHECK(circuits->isHidden());
    CHECK(childNames(circuits).isEmpty());

    library.setSubcircuits({QStringLiteral("Inv"), QStringLiteral("Buf")});
    CHECK_FALSE(circuits->isHidden());
    CHECK(childNames(circuits) ==
          QStringList {QStringLiteral("Inv"), QStringLiteral("Buf")});

    // A refresh replaces the whole list.
    library.setSubcircuits({QStringLiteral("Only")});
    CHECK(childNames(circuits) == QStringList {QStringLiteral("Only")});

    // Clearing empties the folder again.
    library.setSubcircuits({});
    CHECK(childNames(circuits).isEmpty());
    CHECK(circuits->isHidden());

    // The component folders are untouched.
    QTreeWidgetItem* io = findFolder(tree, QStringLiteral("Input/Output"));
    QTreeWidgetItem* gates = findFolder(tree, QStringLiteral("Gates"));
    REQUIRE(io != nullptr);
    REQUIRE(gates != nullptr);
    CHECK(io->childCount() == 2);
    CHECK(gates->childCount() == 10);
    CHECK_FALSE(io->isHidden());
    CHECK_FALSE(gates->isHidden());

    // The filter applies to subcircuit entries too.
    library.setSubcircuits({QStringLiteral("Inv"), QStringLiteral("Buf")});
    auto* filter = library.findChild<QLineEdit*>();
    REQUIRE(filter != nullptr);
    filter->setText(QStringLiteral("inv"));
    CHECK_FALSE(circuits->isHidden());
    REQUIRE(circuits->childCount() == 2);
    CHECK_FALSE(circuits->child(0)->isHidden()); // Inv matches
    CHECK(circuits->child(1)->isHidden());       // Buf does not
    CHECK(io->isHidden());
    CHECK(gates->isHidden());
}

TEST_CASE("Activating a subcircuit entry requests placement")
{
    guiApp();

    ComponentLibrary library([](BasicComponents) { return QIcon(); });
    library.setSubcircuits({QStringLiteral("Inv")});
    QTreeWidget* tree = libraryTree(&library);
    QTreeWidgetItem* circuits = findFolder(tree, QStringLiteral("Circuits"));
    REQUIRE(circuits != nullptr);
    QTreeWidgetItem* inv = circuits->child(0);
    REQUIRE(inv != nullptr);
    REQUIRE(inv->text(0) == QStringLiteral("Inv"));

    QString requested;
    QObject::connect(&library, &ComponentLibrary::subcircuitPlaceRequested,
                     [&requested](const QString& name) { requested = name; });

    SECTION("Enter on the entry places it")
    {
        tree->setCurrentItem(inv);
        QTest::keyClick(tree, Qt::Key_Return);
        CHECK(requested == QStringLiteral("Inv"));
    }

    SECTION("Double-clicking the entry places it")
    {
        library.resize(300, 400);
        library.show();
        guiApp().processEvents();
        tree->scrollToItem(inv, QAbstractItemView::PositionAtCenter);
        guiApp().processEvents();
        const QPoint center = tree->visualItemRect(inv).center();
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier,
                          center);
        guiApp().processEvents();
        QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier,
                           center);
        guiApp().processEvents();
        CHECK(requested == QStringLiteral("Inv"));

        // QTest's synthetic clicks leave the application's global
        // mouse-button state dirty (LeftButton); a release restores
        // NoButton so later tests see clean input state.
        QTest::mouseRelease(tree->viewport(), Qt::LeftButton, Qt::NoModifier,
                            center);
        guiApp().processEvents();
        CHECK(QGuiApplication::mouseButtons() == Qt::NoButton);
    }
}

TEST_CASE("Dropping a subcircuit on the view announces name and position")
{
    guiApp();

    CircuitScene scene("subcircuit-drop");
    gfx_drop_test::DropView view {&scene};
    view.resize(800, 600);
    // Scroll away so viewport and scene coordinates differ.
    view.centerOn(QPointF(300, 300));

    QMimeData sub_mime;
    sub_mime.setData(ComponentLibrary::SUBCIRCUIT_MIME_TYPE, "Inv");

    QDragEnterEvent enter(QPoint(120, 90), Qt::CopyAction, &sub_mime,
                          Qt::LeftButton, Qt::NoModifier);
    view.dragEnterEvent(&enter);
    CHECK(enter.isAccepted());

    QString dropped_name;
    QPointF dropped_pos;
    QObject::connect(
        &view, &CircuitView::subcircuitDropped,
        [&dropped_name, &dropped_pos](const QString& name, const QPointF& pos) {
            dropped_name = name;
            dropped_pos = pos;
        });

    const QPointF at(120, 90);
    QDropEvent drop(at, Qt::CopyAction, &sub_mime, Qt::LeftButton,
                    Qt::NoModifier);
    view.dropEvent(&drop);

    CHECK(dropped_name == QStringLiteral("Inv"));
    CHECK(dropped_pos == view.mapToScene(at.toPoint()));
    CHECK(dropped_pos != at); // mapped from viewport to scene coordinates

    // Component drags keep working as before.
    QMimeData comp_mime;
    comp_mime.setData(
        ComponentLibrary::MIME_TYPE,
        QByteArray::number(static_cast<int>(BasicComponents::AND)));
    BasicComponents dropped_kind = BasicComponents::LED;
    QObject::connect(&view, &CircuitView::componentDropped,
                     [&dropped_kind](BasicComponents kind, const QPointF&) {
                         dropped_kind = kind;
                     });
    QDropEvent comp_drop(at, Qt::CopyAction, &comp_mime, Qt::LeftButton,
                         Qt::NoModifier);
    view.dropEvent(&comp_drop);
    CHECK(dropped_kind == BasicComponents::AND);
}

// Exposes the per-item context-menu builder so the tests can inspect the
// actions a right-click on a tree entry would show without opening a popup.
namespace gfx_library_menu_test
{
class MenuLibrary : public ComponentLibrary
{
public:
    using ComponentLibrary::buildItemMenu;
    using ComponentLibrary::ComponentLibrary;
};
} // namespace gfx_library_menu_test

TEST_CASE("Circuits entries offer Rename, Delete and Edit definition")
{
    guiApp();

    gfx_library_menu_test::MenuLibrary library(
        [](BasicComponents) { return QIcon(); });
    library.setSubcircuits({QStringLiteral("Inv")});
    QTreeWidget* tree = libraryTree(&library);
    QTreeWidgetItem* circuits = findFolder(tree, QStringLiteral("Circuits"));
    REQUIRE(circuits != nullptr);
    QTreeWidgetItem* inv = circuits->child(0);
    REQUIRE(inv != nullptr);

    // AC1: the menu offers Rename / Delete / Edit definition.
    std::unique_ptr<QMenu> menu = library.buildItemMenu(inv);
    REQUIRE(menu != nullptr);
    CHECK(gfx_context_test::findAction(menu.get(), QStringLiteral("Rename")) !=
          nullptr);
    CHECK(gfx_context_test::findAction(menu.get(), QStringLiteral("Delete")) !=
          nullptr);
    QAction* edit_def = gfx_context_test::findAction(
        menu.get(), QStringLiteral("Edit definition"));
    REQUIRE(edit_def != nullptr);

    // AC4: Edit definition emits the request signal with the entry's name.
    QString requested;
    QObject::connect(&library, &ComponentLibrary::subcircuitEditDefRequested,
                     [&requested](const QString& name) { requested = name; });
    edit_def->trigger();
    CHECK(requested == QStringLiteral("Inv"));

    // Component entries and folders get no subcircuit menu.
    QTreeWidgetItem* gates = findFolder(tree, QStringLiteral("Gates"));
    REQUIRE(gates != nullptr);
    CHECK(library.buildItemMenu(gates->child(0)) == nullptr);
    CHECK(library.buildItemMenu(circuits) == nullptr);
}

TEST_CASE("SubcircuitLibrary rename, remove and set mutate the registry")
{
    SubcircuitDef a;
    a.name = "A";
    SubcircuitDef b;
    b.name = "B";

    SubcircuitLibrary library;
    int changes = 0;
    library.on_change = [&changes] { ++changes; };

    REQUIRE(library.add(a));
    REQUIRE(library.add(b));
    CHECK(changes == 2); // every mutation notifies

    // Rename succeeds and keeps the insertion position.
    CHECK(library.rename("A", "C"));
    CHECK(changes == 3);
    CHECK_FALSE(library.contains("A"));
    CHECK(library.contains("C"));
    REQUIRE(library.definitions().size() == 2);
    CHECK(library.definitions()[0].name == "C");
    CHECK(library.definitions()[1].name == "B");

    // Renaming onto an existing name is rejected; the library is unchanged.
    CHECK_FALSE(library.rename("C", "B"));
    CHECK(changes == 3); // no notification on rejection
    CHECK(library.contains("C"));
    CHECK(library.get("C")->name == "C");

    // Renaming an unknown name is rejected.
    CHECK_FALSE(library.rename("X", "Y"));

    // Renaming to the same name is a no-op success.
    CHECK(library.rename("C", "C"));
    CHECK(changes == 3);

    // Remove succeeds once, then reports the missing name.
    CHECK(library.remove("C"));
    CHECK(changes == 4);
    CHECK_FALSE(library.contains("C"));
    CHECK_FALSE(library.remove("C"));
    CHECK(changes == 4);

    // set replaces the stored definition in place ...
    SubcircuitDef updated = b;
    updated.inputs = {{"A", 0, 20}};
    library.set(updated);
    CHECK(changes == 5);
    REQUIRE(library.definitions().size() == 1);
    REQUIRE(library.get("B") != nullptr);
    CHECK(library.get("B")->inputs.size() == 1);

    // ... and inserts when the name is new.
    SubcircuitDef fresh;
    fresh.name = "D";
    library.set(fresh);
    CHECK(changes == 6);
    REQUIRE(library.definitions().size() == 2);
    CHECK(library.definitions()[1].name == "D");
}

TEST_CASE("renaming a library entry leaves instance labels unchanged")
{
    guiApp();

    SubcircuitDef def;
    def.name = "Inv";
    def.inputs = {{"A", 0, 20}};
    def.outputs = {{"Y", 80, 20}};
    def.components = {{BasicComponents::NOT, "G", 40, 20}};
    def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                 {{0, 0, false, true}, {0, 0, true, true}}};

    SubcircuitLibrary library;
    REQUIRE(library.add(def));

    CircuitScene scene("rename-library");
    auto* instance = new QtCircuit(def);
    scene.addComponent(instance, QPointF(0, 0));

    // The instance's display label comes from the definition it was built
    // from, not from the library entry.
    CHECK(instance->label() == "Inv");

    REQUIRE(library.rename("Inv", "Inverter"));
    CHECK(library.contains("Inverter"));
    CHECK_FALSE(library.contains("Inv"));

    // AC2: the instance keeps its label and its own copy of the definition.
    CHECK(instance->label() == "Inv");
    CHECK(instance->definition().name == "Inv");
}

TEST_CASE("deleting a library entry leaves existing instances simulating")
{
    guiApp();

    // A 2-input AND with one inner gate, as a library definition would hold.
    SubcircuitDef def;
    def.name = "AND2";
    def.inputs = {{"A", 0, 10}, {"B", 0, 30}};
    def.outputs = {{"Y", 80, 20}};
    def.components = {{BasicComponents::AND, "G", 40, 20}};
    def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                 {{1, 0, true, false}, {0, 1, false, false}},
                 {{0, 0, false, true}, {0, 0, true, true}}};

    SubcircuitLibrary library;
    REQUIRE(library.add(def));

    CircuitScene scene("delete-library");
    auto* circuit = new QtCircuit(def);
    scene.addComponent(circuit, QPointF(0, 0));
    auto* a = new QtSwitch("A");
    auto* b = new QtSwitch("B");
    auto* y = new QtLed("Y");
    scene.addComponent(a, QPointF(-200, 0));
    scene.addComponent(b, QPointF(-200, 100));
    scene.addComponent(y, QPointF(400, 0));
    REQUIRE(scene.connectPins(a->outputPin(0), circuit->inputPin(0)));
    REQUIRE(scene.connectPins(b->outputPin(0), circuit->inputPin(1)));
    REQUIRE(scene.connectPins(circuit->outputPin(0), y->inputPin(0)));

    scene.toggleSwitch(a);
    scene.toggleSwitch(b);
    scene.simulate();
    REQUIRE(y->get_state() == State::ON); // 1 AND 1

    // AC3: delete through the API (the confirmation dialog is UI-only) drops
    // the library entry while the instance stays in the scene.
    CHECK(library.remove("AND2"));
    CHECK_FALSE(library.contains("AND2"));
    CHECK(scene.components().contains(circuit));

    // The instance still simulates from its own copy of the definition.
    scene.toggleSwitch(a); // 0 AND 1
    scene.simulate();
    CHECK(y->get_state() == State::OFF);
    scene.toggleSwitch(a); // 1 AND 1
    scene.simulate();
    CHECK(y->get_state() == State::ON);
}

namespace
{
// A 2-input AND with one inner gate, as a library definition would hold.
SubcircuitDef and2Def()
{
    SubcircuitDef def;
    def.name = "AND2";
    def.inputs = {{"A", 0, 10}, {"B", 0, 30}};
    def.outputs = {{"Y", 80, 20}};
    def.components = {{BasicComponents::AND, "G", 40, 20}};
    def.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                 {{1, 0, true, false}, {0, 1, false, false}},
                 {{0, 0, false, true}, {0, 0, true, true}}};
    return def;
}

// A definition whose level holds an in-level switch feeding an in-level LED:
// toggling the switch inside a drill-down level must flip its state and
// drive the LEVEL scene's scheduler (QA EXTRA observation).
SubcircuitDef switchLedDef()
{
    SubcircuitDef def;
    def.name = "SWLED";
    def.components = {{BasicComponents::SWITCH, "S", 0, 0},
                      {BasicComponents::LED, "L", 200, 0}};
    def.wires = {{{0, 0, false, true}, {1, 0, false, false}}};
    return def;
}
} // namespace

TEST_CASE("instance subcircuit edit applies and undoes in one step")
{
    guiApp();
    CircuitScene scene("apply-instance");
    auto* circuit = new QtCircuit(and2Def());
    scene.addComponent(circuit, QPointF(0, 0));

    int definition_changes = 0;
    int component_changes = 0;
    QObject::connect(&scene, &CircuitScene::definitionChanged,
                     [&](QtCircuit*) { ++definition_changes; });
    QObject::connect(&scene, &CircuitScene::componentChanged,
                     [&](QtComponent*) { ++component_changes; });

    // A drill-down edit: same ports, inner gate AND -> NOT.
    SubcircuitDef edited = circuit->definition();
    edited.components[0].kind = BasicComponents::NOT;

    CHECK_FALSE(circuit->diverged());
    const int before = scene.undoStack()->count();

    scene.applyInstanceEdit(circuit, edited);

    // AC1: one undo step; the instance def is replaced and it diverges.
    CHECK(scene.undoStack()->count() == before + 1);
    CHECK(circuit->definition().components[0].kind == BasicComponents::NOT);
    CHECK(circuit->diverged());
    CHECK(definition_changes == 1);
    CHECK(component_changes == 1);

    scene.undoStack()->undo();
    CHECK(circuit->definition().components[0].kind == BasicComponents::AND);
    CHECK_FALSE(circuit->diverged());
    CHECK(definition_changes == 2);
    CHECK(component_changes == 2);

    scene.undoStack()->redo();
    CHECK(circuit->definition().components[0].kind == BasicComponents::NOT);
    CHECK(circuit->diverged());
    CHECK(definition_changes == 3);
    CHECK(component_changes == 3);

    // A second edit on the diverged instance: undo restores the definition
    // that was in place before it and keeps the flag diverged.
    SubcircuitDef again = circuit->definition();
    again.components[0].label = "H";
    scene.applyInstanceEdit(circuit, again);
    scene.undoStack()->undo();
    CHECK(circuit->definition().components[0].label == "G");
    CHECK(circuit->definition().components[0].kind == BasicComponents::NOT);
    CHECK(circuit->diverged());
}

TEST_CASE(
    "definition subcircuit edit fan-out is one undo step and skips diverged")
{
    guiApp();
    SubcircuitLibrary library;
    const SubcircuitDef def = and2Def();
    REQUIRE(library.add(def));

    CircuitScene scene("apply-definition");
    auto* first = new QtCircuit(def);
    auto* diverged_one = new QtCircuit(def);
    scene.addComponent(first, QPointF(0, 0));
    scene.addComponent(diverged_one, QPointF(200, 0));

    int definition_changes = 0;
    int component_changes = 0;
    QObject::connect(&scene, &CircuitScene::definitionChanged,
                     [&](QtCircuit*) { ++definition_changes; });
    QObject::connect(&scene, &CircuitScene::componentChanged,
                     [&](QtComponent*) { ++component_changes; });

    // Diverge one instance first: an instance edit (AND -> NOT) that stays
    // applied, so the fan-out below has a diverged target to skip.
    SubcircuitDef instance_edit = diverged_one->definition();
    instance_edit.components[0].kind = BasicComponents::NOT;
    scene.applyInstanceEdit(diverged_one, instance_edit);
    CHECK(definition_changes == 1);

    // Definition edit: same ports, inner gate label changes.
    SubcircuitDef fanout = def;
    fanout.components[0].label = "Renamed";

    const int before = scene.undoStack()->count();
    scene.applyDefinitionEdit("AND2", fanout, library);

    // AC2: the library updates, every non-diverged instance rebuilds, the
    // diverged one keeps its def — all as ONE undo step.
    CHECK(scene.undoStack()->count() == before + 1);
    REQUIRE(library.get("AND2") != nullptr);
    CHECK(library.get("AND2")->components[0].label == "Renamed");
    CHECK(first->definition().components[0].label == "Renamed");
    CHECK_FALSE(first->diverged());
    CHECK(diverged_one->definition().components[0].label == "G");
    CHECK(diverged_one->definition().components[0].kind ==
          BasicComponents::NOT);
    CHECK(diverged_one->diverged());
    // AC3: only the rebuilt instance fires the signals.
    CHECK(definition_changes == 2);
    CHECK(component_changes == 2);

    // ONE undo step restores the library def and the rebuilt instance; the
    // diverged one is untouched.
    scene.undoStack()->undo();
    CHECK(library.get("AND2")->components[0].label == "G");
    CHECK(first->definition().components[0].label == "G");
    CHECK(first->definition().components[0].kind == BasicComponents::AND);
    CHECK_FALSE(first->diverged());
    CHECK(diverged_one->definition().components[0].label == "G");
    CHECK(diverged_one->definition().components[0].kind ==
          BasicComponents::NOT);
    CHECK(diverged_one->diverged());
    CHECK(definition_changes == 3); // only "first" was rebuilt again
    CHECK(component_changes == 3);

    scene.undoStack()->redo();
    CHECK(library.get("AND2")->components[0].label == "Renamed");
    CHECK(first->definition().components[0].label == "Renamed");
    CHECK(diverged_one->definition().components[0].label == "G");
    CHECK(definition_changes == 4);
}

TEST_CASE(
    "definition edit undo skips a target instance deleted since the apply")
{
    guiApp();
    SubcircuitLibrary library;
    const SubcircuitDef def = and2Def();
    REQUIRE(library.add(def));

    CircuitScene scene("apply-definition-missing");
    auto* kept = new QtCircuit(def);
    auto* doomed = new QtCircuit(def);
    scene.addComponent(kept, QPointF(0, 0));
    scene.addComponent(doomed, QPointF(200, 0));

    SubcircuitDef fanout = def;
    fanout.components[0].label = "Renamed";

    scene.applyDefinitionEdit("AND2", fanout, library);
    REQUIRE(kept->definition().components[0].label == "Renamed");

    // AC4: take a target out of the scene without an undo command, then undo
    // the definition apply: the missing target is skipped, not crashed on.
    scene.doRemoveComponent(doomed);
    delete doomed;

    scene.undoStack()->undo();
    CHECK(kept->definition().components[0].label == "G");
    CHECK(library.get("AND2")->components[0].label == "G");
}

namespace
{
// An outer definition holding one nested inner instance, for the
// multi-level drills. No wires are needed to exercise the navigation.
SubcircuitDef nestedOuterDef()
{
    SubcircuitDef inner;
    inner.name = "Inner";
    inner.inputs = {{"I", 0, 20}};
    inner.outputs = {{"O", 200, 20}};
    inner.components = {{BasicComponents::BUFFER, "IB", 100, 20}};

    SubcircuitDef outer;
    outer.name = "Outer";
    outer.inputs = {{"A", 0, 20}};
    outer.outputs = {{"Y", 200, 20}};
    outer.components = {{BasicComponents::BUFFER, "B", 100, 20, State::OFF, 0}};
    outer.nested.push_back(std::move(inner));
    return outer;
}

// Three stacked single-buffer levels, for a depth-3 breadcrumb check.
SubcircuitDef tripleNestedDef()
{
    SubcircuitDef innermost;
    innermost.name = "In3";
    innermost.inputs = {{"I", 0, 20}};
    innermost.outputs = {{"O", 200, 20}};
    innermost.components = {{BasicComponents::BUFFER, "IB3", 100, 20}};

    SubcircuitDef middle;
    middle.name = "Mid";
    middle.inputs = {{"A", 0, 20}};
    middle.outputs = {{"Y", 200, 20}};
    middle.components = {
        {BasicComponents::BUFFER, "BM", 100, 20, State::OFF, 0}};
    middle.nested.push_back(std::move(innermost));

    SubcircuitDef outermost;
    outermost.name = "Out3";
    outermost.inputs = {{"A", 0, 20}};
    outermost.outputs = {{"Y", 200, 20}};
    outermost.components = {
        {BasicComponents::BUFFER, "BO", 100, 20, State::OFF, 0}};
    outermost.nested.push_back(std::move(middle));
    return outermost;
}

// The nested QtCircuit instance a level scene holds, if any.
QtCircuit* findNestedInstance(const CircuitScene& scene)
{
    for (QtComponent* c : scene.components())
        if (auto* nested = dynamic_cast<QtCircuit*>(c))
            return nested;
    return nullptr;
}

// The scene item of a kind, if the scene holds exactly one.
QtComponent* findGate(const CircuitScene& scene, BasicComponents kind)
{
    QtComponent* found = nullptr;
    for (QtComponent* c : scene.components())
        if (c->kind() == kind)
            found = c;
    return found;
}

NavBreadcrumbs* crumbsOf(CircuitView& view)
{
    auto* crumbs = view.findChild<NavBreadcrumbs*>();
    REQUIRE(crumbs != nullptr);
    return crumbs;
}

QStringList crumbTexts(NavBreadcrumbs* crumbs)
{
    QStringList texts;
    for (QAbstractButton* b : crumbs->findChildren<QAbstractButton*>())
        texts << b->text();
    return texts;
}

// True when the strip really paints onto the canvas: grab the viewport's
// top-left region with the strip shown, then hidden again, and require the
// two grabs to differ there. Comparing against the scene background color
// alone would prove nothing — drawBackground paints grid dots over the whole
// exposed rect, so any region there looks "painted" regardless of the strip.
// Assumes the strip is pinned at (0, 0); callers check that right before.
bool stripPainted(const CircuitView& view, NavBreadcrumbs& crumbs)
{
    const QRect strip {0, 0, crumbs.width(), crumbs.height()};
    const QImage shown = view.viewport()->grab().toImage().copy(strip);
    crumbs.hide();
    const QImage hidden = view.viewport()->grab().toImage().copy(strip);
    crumbs.show();
    return shown != hidden;
}

QAction* actionWithText(const MainWindow& win, const QString& text)
{
    for (QAction* a : win.findChildren<QAction*>())
        if (a->text() == text)
            return a;
    return nullptr;
}
} // namespace

TEST_CASE("drill-down push shows the level and pop restores the root")
{
    guiApp();
    CircuitScene root("nav-root");
    auto* instance = new QtCircuit(and2Def());
    root.addComponent(instance, QPointF(0, 0));
    CircuitView view(&root);
    view.resize(800, 600);

    CHECK(view.navDepth() == 0);
    CHECK(view.currentScene() == &root);

    view.pushInstance(instance);

    // AC1: the view shows the level scene built from the instance's def.
    CircuitScene* level = view.currentScene();
    REQUIRE(level != nullptr);
    CHECK(level != &root);
    CHECK(view.scene() == level);
    CHECK(view.navDepth() == 1);
    // The AND2 content: two input ports, one output port, one gate, and the
    // def's three wires.
    CHECK(level->components().size() == 4);
    CHECK(countWires(*level) == 3);

    // The root scene is untouched while the level is shown.
    CHECK(root.components().size() == 1);
    CHECK(root.components().contains(instance));

    view.popOneLevel();

    // AC1: popping restores the root scene, intact.
    CHECK(view.navDepth() == 0);
    CHECK(view.currentScene() == &root);
    CHECK(view.scene() == &root);
    CHECK(root.components().size() == 1);
    CHECK(root.components().contains(instance));
}

TEST_CASE("breadcrumbs list the path and hide at root")
{
    guiApp();
    CircuitScene root("nav-crumbs");
    auto* instance = new QtCircuit(and2Def());
    root.addComponent(instance, QPointF(0, 0));
    CircuitView view(&root);

    NavBreadcrumbs* crumbs = crumbsOf(view);
    // AC2: hidden while the view shows the root level.
    CHECK(crumbs->isHidden());

    view.pushInstance(instance);
    CHECK_FALSE(crumbs->isHidden());

    // AC2: the root segment plus one segment per level, "Name (Inst.)".
    CHECK(crumbTexts(crumbs) == (QStringList {"Project", "AND2 (Inst.)"}));

    // AC2: pinned to the viewport's top-left corner.
    CHECK(crumbs->parent() == view.viewport());
    CHECK(crumbs->pos() == QPoint(0, 0));

    view.popOneLevel();
    CHECK(crumbs->isHidden()); // hidden again at root
}

TEST_CASE("breadcrumb strip renders with real geometry")
{
    guiApp();
    CircuitScene root("nav-crumbs-geometry");
    auto* instance = new QtCircuit(and2Def());
    root.addComponent(instance, QPointF(0, 0));
    CircuitView view(&root);
    view.resize(800, 600);

    view.pushInstance(instance);

    NavBreadcrumbs* crumbs = crumbsOf(view);
    // AC1: the strip is visible at depth 1 with a non-zero size — the
    // segments would otherwise be unobservable and unclickable.
    CHECK_FALSE(crumbs->isHidden());
    CHECK(crumbs->width() > 0);
    CHECK(crumbs->height() > 0);

    // AC2: one button per segment, laid out in a row inside the strip so
    // every segment paints and hit-tests at its own spot.
    const QStringList texts = crumbTexts(crumbs);
    CHECK(texts == (QStringList {"Project", "AND2 (Inst.)"}));
    const QList<QAbstractButton*> buttons =
        crumbs->findChildren<QAbstractButton*>();
    REQUIRE(buttons.size() == texts.size());
    int previous_right = 0;
    for (const QAbstractButton* button : buttons)
    {
        const QRect r = button->geometry();
        CHECK(r.width() > 0);
        CHECK(r.height() > 0);
        CHECK(crumbs->rect().contains(r));
        CHECK(r.x() >= previous_right); // a row, left to right
        previous_right = r.right();
    }

    // A second, deeper drill keeps the strip laid out: root + two levels.
    const SubcircuitDef outer = nestedOuterDef();
    auto* a = new QtCircuit(outer);
    root.addComponent(a, QPointF(0, 0));
    view.popOneLevel();
    view.pushInstance(a);
    CircuitScene* level0 = view.currentScene();
    REQUIRE(level0 != nullptr);
    QtCircuit* b = findNestedInstance(*level0);
    REQUIRE(b != nullptr);
    view.pushInstance(b);

    CHECK(crumbTexts(crumbs) ==
          (QStringList {"Project", "Outer (Inst.)", "Inner (Inst.)"}));
    CHECK(crumbs->width() > 0);
    CHECK(crumbs->height() > 0);
    previous_right = 0;
    for (const QAbstractButton* button :
         crumbs->findChildren<QAbstractButton*>())
    {
        const QRect r = button->geometry();
        CHECK(crumbs->rect().contains(r));
        CHECK(r.x() >= previous_right);
        previous_right = r.right();
    }
}

TEST_CASE("breadcrumb strip paints on a shown view at every depth")
{
    guiApp();
    const SubcircuitDef outer = nestedOuterDef();
    CircuitScene root("nav-crumbs-shown");
    auto* a = new QtCircuit(outer);
    root.addComponent(a, QPointF(0, 0));
    CircuitView view(&root);
    view.resize(800, 600);
    view.show();
    QTest::qWait(30);

    NavBreadcrumbs* crumbs = crumbsOf(view);
    // Hidden at root even on a shown view.
    CHECK(crumbs->isHidden());

    // AC1: at depth 1 the strip is visible, pinned to the viewport's
    // top-left corner, and really paints there — the shown-widget analogue
    // of the live strip, which must not drift mid-canvas or stay dim.
    view.pushInstance(a);
    QTest::qWait(30);
    CHECK_FALSE(crumbs->isHidden());
    CHECK(crumbs->pos() == QPoint(0, 0));
    CHECK(crumbs->width() > 0);
    CHECK(crumbs->height() > 0);
    CHECK(stripPainted(view, *crumbs));

    // AC2: depth 2 keeps the strip visible, pinned and painted.
    CircuitScene* level0 = view.currentScene();
    REQUIRE(level0 != nullptr);
    QtCircuit* b = findNestedInstance(*level0);
    REQUIRE(b != nullptr);
    view.pushInstance(b);
    QTest::qWait(30);
    CHECK(view.navDepth() == 2);
    CHECK_FALSE(crumbs->isHidden());
    CHECK(crumbs->pos() == QPoint(0, 0));
    CHECK(stripPainted(view, *crumbs));

    // AC3: an Esc pop keeps the strip visible and painted while still at
    // depth 1, and hides it again at the root.
    QTest::keyClick(view.viewport(), Qt::Key_Escape);
    QTest::qWait(30);
    CHECK(view.navDepth() == 1);
    CHECK_FALSE(crumbs->isHidden());
    CHECK(crumbs->pos() == QPoint(0, 0));
    CHECK(stripPainted(view, *crumbs));

    QTest::keyClick(view.viewport(), Qt::Key_Escape);
    QTest::qWait(30);
    CHECK(view.navDepth() == 0);
    CHECK(crumbs->isHidden());

    // AC2: a third level keeps the strip visible, pinned and painted too.
    const SubcircuitDef triple = tripleNestedDef();
    auto* c = new QtCircuit(triple);
    root.addComponent(c, QPointF(0, 0));
    view.pushInstance(c);
    CircuitScene* t0 = view.currentScene();
    REQUIRE(t0 != nullptr);
    QtCircuit* mid = findNestedInstance(*t0);
    REQUIRE(mid != nullptr);
    view.pushInstance(mid);
    CircuitScene* t1 = view.currentScene();
    REQUIRE(t1 != nullptr);
    QtCircuit* in3 = findNestedInstance(*t1);
    REQUIRE(in3 != nullptr);
    view.pushInstance(in3);
    QTest::qWait(30);
    CHECK(view.navDepth() == 3);
    CHECK_FALSE(crumbs->isHidden());
    CHECK(crumbs->pos() == QPoint(0, 0));
    CHECK(stripPainted(view, *crumbs));
}

TEST_CASE("breadcrumb glyphs render light on dark canvas")
{
    guiApp();
    CircuitScene root("nav-crumbs-contrast");
    auto* instance = new QtCircuit(and2Def());
    root.addComponent(instance, QPointF(0, 0));
    CircuitView view(&root);
    view.resize(800, 600);
    view.show();
    QTest::qWait(30);

    view.pushInstance(instance);
    QTest::qWait(30);

    NavBreadcrumbs* crumbs = crumbsOf(view);
    REQUIRE_FALSE(crumbs->isHidden());

    // The glyphs must stay legible on the dark canvas: grab the shown
    // view's strip region and require Theme::TEXT-light pixels on the
    // deepest crumb, whose transparent button sits on the bare canvas.
    // The default widget palette paints the glyphs near-black, blending
    // into the canvas (30, 31, 36) and leaving no light pixel; Theme::TEXT
    // (#e5e7eb) glyphs do. (The first crumb can carry a hover background
    // under the offscreen platform's resting mouse position, so the
    // assertion stays off it.)
    const QList<QAbstractButton*> buttons =
        crumbs->findChildren<QAbstractButton*>();
    REQUIRE(buttons.size() >= 2);
    const QRect region = buttons.last()->geometry().translated(crumbs->pos());
    const QImage grab = view.viewport()->grab().toImage().copy(region);
    int light_pixels = 0;
    for (int y = 0; y < grab.height(); ++y)
    {
        for (int x = 0; x < grab.width(); ++x)
        {
            if (colorsClose(grab.pixelColor(x, y), Theme::TEXT))
                ++light_pixels;
        }
    }
    CHECK(light_pixels > 0);
}

TEST_CASE("middle crumb click exits only the levels above it")
{
    guiApp();
    const SubcircuitDef outer = nestedOuterDef();
    CircuitScene root("nav-crumb-middle");
    auto* a = new QtCircuit(outer);
    root.addComponent(a, QPointF(0, 0));
    CircuitView view(&root);
    view.resize(800, 600);

    view.pushInstance(a);
    CircuitScene* level0 = view.currentScene();
    REQUIRE(level0 != nullptr);
    QtCircuit* b = findNestedInstance(*level0);
    REQUIRE(b != nullptr);
    view.pushInstance(b);
    CircuitScene* level1 = view.currentScene();
    REQUIRE(level1 != nullptr);
    CHECK(view.navDepth() == 2);

    // An edit inside the deepest level.
    QtComponent* gate = findGate(*level1, BasicComponents::BUFFER);
    REQUIRE(gate != nullptr);
    level1->renameLabel(gate, QStringLiteral("Renamed"));

    const int root_before = root.undoStack()->count();

    // AC3: clicking the "Outer (Inst.)" crumb (index 1) exits every level
    // above it — just the deepest one here — and keeps level 0 open.
    NavBreadcrumbs* crumbs = crumbsOf(view);
    crumbs->findChildren<QAbstractButton*>().at(1)->click();
    CHECK(view.navDepth() == 1);
    CHECK(view.currentScene() == level0);
    CHECK(view.scene() == level0);

    // The deepest level's edit committed into the parent scene's instance.
    CHECK(b->definition().components[0].label == "Renamed");
    // The root stays untouched until the last level exits: no undo step.
    CHECK(root.undoStack()->count() == root_before);
    CHECK(a->definition().nested[0].components[0].label == "IB");
}

TEST_CASE("Esc at depth 2 pops exactly one level per press")
{
    guiApp();
    const SubcircuitDef outer = nestedOuterDef();
    CircuitScene root("nav-esc-depth2");
    auto* a = new QtCircuit(outer);
    root.addComponent(a, QPointF(0, 0));
    CircuitView view(&root);
    view.resize(800, 600);

    view.pushInstance(a);
    CircuitScene* level0 = view.currentScene();
    REQUIRE(level0 != nullptr);
    QtCircuit* b = findNestedInstance(*level0);
    REQUIRE(b != nullptr);
    view.pushInstance(b);
    REQUIRE(view.navDepth() == 2);

    // AC5: the first Esc closes exactly the top level...
    QTest::keyClick(view.viewport(), Qt::Key_Escape);
    CHECK(view.navDepth() == 1);
    CHECK(view.currentScene() == level0);

    // ...and the second Esc closes exactly the next one: one level per
    // press, no press lost and no double pop.
    QTest::keyClick(view.viewport(), Qt::Key_Escape);
    CHECK(view.navDepth() == 0);
    CHECK(view.currentScene() == &root);
}

TEST_CASE("Esc pops one level and auto-applies the edit")
{
    guiApp();
    CircuitScene root("nav-esc");
    auto* instance = new QtCircuit(and2Def());
    root.addComponent(instance, QPointF(0, 0));
    CircuitView view(&root);
    view.resize(800, 600);

    view.pushInstance(instance);
    CircuitScene* level = view.currentScene();
    REQUIRE(level != nullptr);

    // An edit inside the level: rename the inner gate.
    QtComponent* gate = findGate(*level, BasicComponents::AND);
    REQUIRE(gate != nullptr);
    level->renameLabel(gate, QStringLiteral("Renamed"));

    const int root_before = root.undoStack()->count();

    // Esc pops exactly one level.
    QTest::keyClick(view.viewport(), Qt::Key_Escape);
    CHECK(view.navDepth() == 0);
    CHECK(view.currentScene() == &root);

    // AC3/AC4: the edit was auto-applied through the task 03 instance
    // command: the root instance carries it, diverges, and the exit is one
    // undo step on the root stack.
    CHECK(instance->definition().components[0].label == "Renamed");
    CHECK(instance->diverged());
    CHECK(root.undoStack()->count() == root_before + 1);
}

TEST_CASE("crumb click exits every level as one undo step")
{
    guiApp();
    const SubcircuitDef outer = nestedOuterDef();
    CircuitScene root("nav-crumb");
    auto* a = new QtCircuit(outer);
    root.addComponent(a, QPointF(0, 0));
    CircuitView view(&root);
    view.resize(800, 600);

    // Two levels: Outer's content, then the nested Inner inside it.
    view.pushInstance(a);
    CircuitScene* level0 = view.currentScene();
    REQUIRE(level0 != nullptr);
    QtCircuit* b = findNestedInstance(*level0);
    REQUIRE(b != nullptr);
    view.pushInstance(b);
    CircuitScene* level1 = view.currentScene();
    REQUIRE(level1 != nullptr);
    CHECK(view.navDepth() == 2);

    // An edit inside the deepest level: rename Inner's gate.
    QtComponent* gate = findGate(*level1, BasicComponents::BUFFER);
    REQUIRE(gate != nullptr);
    level1->renameLabel(gate, QStringLiteral("Renamed"));

    NavBreadcrumbs* crumbs = crumbsOf(view);
    CHECK(crumbTexts(crumbs) ==
          (QStringList {"Project", "Outer (Inst.)", "Inner (Inst.)"}));

    const int root_before = root.undoStack()->count();

    // AC3: clicking the root crumb pops every level above it...
    crumbs->findChildren<QAbstractButton*>().first()->click();
    CHECK(view.navDepth() == 0);
    CHECK(view.currentScene() == &root);
    CHECK(crumbs->isHidden());

    // ...as ONE undo step on the root stack.
    CHECK(root.undoStack()->count() == root_before + 1);

    // The nested edit reached the root instance through level 0's extract.
    REQUIRE(a->definition().nested.size() == 1);
    CHECK(a->definition().nested[0].components[0].label == "Renamed");

    // ...and the single step undoes the whole exit.
    root.undoStack()->undo();
    CHECK(a->definition().nested[0].components[0].label == "IB");
    CHECK_FALSE(a->diverged());
}

TEST_CASE("nested exit commits into the parent level scene")
{
    guiApp();
    CircuitScene root("nav-nested-exit");
    auto* a = new QtCircuit(nestedOuterDef());
    root.addComponent(a, QPointF(0, 0));
    CircuitView view(&root);
    view.resize(800, 600);

    view.pushInstance(a);
    CircuitScene* level0 = view.currentScene();
    REQUIRE(level0 != nullptr);
    QtCircuit* b = findNestedInstance(*level0);
    REQUIRE(b != nullptr);
    view.pushInstance(b);
    CircuitScene* level1 = view.currentScene();
    REQUIRE(level1 != nullptr);

    // An edit inside the nested level.
    QtComponent* gate = findGate(*level1, BasicComponents::BUFFER);
    REQUIRE(gate != nullptr);
    level1->renameLabel(gate, QStringLiteral("Renamed"));

    const int root_before = root.undoStack()->count();

    // Esc pops ONE level: the parent level survives and is shown again.
    QTest::keyClick(view.viewport(), Qt::Key_Escape);
    CHECK(view.navDepth() == 1);
    CHECK(view.currentScene() == level0);

    // AC4: the parent scene's source item carries the new definition
    // (p_def_ + rebuild), directly — no undo command is recorded anywhere.
    CHECK(b->definition().components[0].label == "Renamed");
    CHECK(root.undoStack()->count() == root_before);

    // The root instance stays untouched until the root level exits.
    CHECK(a->definition().nested[0].components[0].label == "IB");
}

TEST_CASE("definition drill exit fans out through the library")
{
    guiApp();
    CircuitScene root("nav-defn-exit");
    CircuitView view(&root);
    view.resize(800, 600);
    REQUIRE(view.library().add(and2Def()));

    auto* first = new QtCircuit(and2Def());
    auto* diverged_one = new QtCircuit(and2Def());
    SubcircuitDef own = and2Def();
    own.components[0].label = "Own";
    REQUIRE(diverged_one->rebuild(own));
    diverged_one->setDiverged(true);
    root.addComponent(first, QPointF(0, 0));
    root.addComponent(diverged_one, QPointF(200, 0));

    view.pushDefinition(std::string("AND2"));
    CHECK(view.navDepth() == 1);
    CHECK(crumbTexts(crumbsOf(view)) ==
          (QStringList {"Project", "AND2 (Defn.)"}));

    // An edit inside the definition level.
    CircuitScene* level = view.currentScene();
    REQUIRE(level != nullptr);
    QtComponent* gate = findGate(*level, BasicComponents::AND);
    REQUIRE(gate != nullptr);
    level->renameLabel(gate, QStringLiteral("Renamed"));

    const int root_before = root.undoStack()->count();
    view.popOneLevel();

    // AC4: the root definition exit used the task 03 fan-out command: the
    // library entry and every non-diverged instance carry the edit.
    CHECK(view.navDepth() == 0);
    REQUIRE(view.library().get("AND2") != nullptr);
    CHECK(view.library().get("AND2")->components[0].label == "Renamed");
    CHECK(first->definition().components[0].label == "Renamed");
    CHECK_FALSE(first->diverged());
    // The diverged instance kept its own definition.
    CHECK(diverged_one->definition().components[0].label == "Own");
    CHECK(diverged_one->diverged());
    CHECK(root.undoStack()->count() == root_before + 1);

    // One undo step restores the library and the rebuilt instance.
    root.undoStack()->undo();
    CHECK(view.library().get("AND2")->components[0].label == "G");
    CHECK(first->definition().components[0].label == "G");
    CHECK(diverged_one->definition().components[0].label == "Own");
}

TEST_CASE("canvas menu on a library-backed instance offers Edit instance and "
          "Edit definition")
{
    guiApp();
    CircuitScene scene("menu-lib-instance");
    auto* instance = new QtCircuit(and2Def());
    scene.addComponent(instance, QPointF(0, 0));
    gfx_context_test::MenuView view(&scene);
    view.resize(800, 600);
    REQUIRE(view.library().add(and2Def()));

    // AC1: both drill-down entries; the old modal-editor entry is gone.
    std::unique_ptr<QMenu> menu = view.buildContextMenu(instance);
    CHECK(gfx_context_test::findAction(
              menu.get(), QStringLiteral("Edit Subcircuit")) == nullptr);
    QAction* edit_instance = gfx_context_test::findAction(
        menu.get(), QStringLiteral("Edit instance"));
    REQUIRE(edit_instance != nullptr);
    QAction* edit_definition = gfx_context_test::findAction(
        menu.get(), QStringLiteral("Edit definition"));
    REQUIRE(edit_definition != nullptr);

    // A pin sitting on the instance resolves to the same circuit.
    std::unique_ptr<QMenu> pin_menu =
        view.buildContextMenu(instance->inputPin(0));
    CHECK(gfx_context_test::findAction(
              pin_menu.get(), QStringLiteral("Edit instance")) != nullptr);
    CHECK(gfx_context_test::findAction(
              pin_menu.get(), QStringLiteral("Edit definition")) != nullptr);

    // Edit instance pushes an Inst.-mode level through the task 05 API.
    edit_instance->trigger();
    CHECK(view.navDepth() == 1);
    CHECK(view.currentScene() != &scene);
    CHECK(crumbTexts(crumbsOf(view)) ==
          (QStringList {"Project", "AND2 (Inst.)"}));
    view.popOneLevel();
    CHECK(view.navDepth() == 0);

    // Edit definition pushes a Defn.-mode level for the library name.
    edit_definition->trigger();
    CHECK(view.navDepth() == 1);
    CHECK(crumbTexts(crumbsOf(view)) ==
          (QStringList {"Project", "AND2 (Defn.)"}));
    view.popOneLevel();
    CHECK(view.navDepth() == 0);
}

TEST_CASE("canvas menu on a non-library instance offers Edit instance only")
{
    guiApp();
    CircuitScene scene("menu-nonlib-instance");
    SubcircuitDef custom = and2Def();
    custom.name = "Custom"; // deliberately not in the library
    auto* instance = new QtCircuit(custom);
    scene.addComponent(instance, QPointF(0, 0));
    gfx_context_test::MenuView view(&scene);
    view.resize(800, 600);

    std::unique_ptr<QMenu> menu = view.buildContextMenu(instance);
    CHECK(gfx_context_test::findAction(
              menu.get(), QStringLiteral("Edit instance")) != nullptr);
    CHECK(gfx_context_test::findAction(
              menu.get(), QStringLiteral("Edit definition")) == nullptr);
}

TEST_CASE("canvas menu on a nested embedded instance offers Edit instance only")
{
    guiApp();
    CircuitScene root("menu-nested-instance");
    auto* a = new QtCircuit(nestedOuterDef());
    root.addComponent(a, QPointF(0, 0));
    gfx_context_test::MenuView view(&root);
    view.resize(800, 600);
    // Even when the nested def's name is in the library, the embedded item
    // stays instance-only: its content is not the library's.
    REQUIRE(view.library().add(nestedOuterDef().nested[0]));

    view.pushInstance(a);
    CircuitScene* level = view.currentScene();
    REQUIRE(level != nullptr);
    QtCircuit* b = findNestedInstance(*level);
    REQUIRE(b != nullptr);

    // AC2: the nested embedded item offers Edit instance only.
    std::unique_ptr<QMenu> menu = view.buildContextMenu(b);
    CHECK(gfx_context_test::findAction(
              menu.get(), QStringLiteral("Edit instance")) != nullptr);
    CHECK(gfx_context_test::findAction(
              menu.get(), QStringLiteral("Edit definition")) == nullptr);

    // Its pins resolve to the same instance-only item.
    std::unique_ptr<QMenu> pin_menu = view.buildContextMenu(b->inputPin(0));
    CHECK(gfx_context_test::findAction(
              pin_menu.get(), QStringLiteral("Edit instance")) != nullptr);
    CHECK(gfx_context_test::findAction(
              pin_menu.get(), QStringLiteral("Edit definition")) == nullptr);
}

TEST_CASE("dock Edit definition opens the library definition as a level")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    REQUIRE(view->library().add(and2Def())); // on_change refills the dock

    auto* library = win.findChild<ComponentLibrary*>();
    REQUIRE(library != nullptr);

    // The dock's request signal pushes a Defn.-mode level at root.
    library->subcircuitEditDefRequested(QStringLiteral("AND2"));
    CHECK(view->navDepth() == 1);
    CHECK(crumbTexts(crumbsOf(*view)) ==
          (QStringList {"Project", "AND2 (Defn.)"}));

    view->popOneLevel();
    CHECK(view->navDepth() == 0);
}

TEST_CASE("definition edit is refused inside a level with feedback")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(and2Def());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance); // one level open
    REQUIRE(view->library().add(and2Def()));
    CHECK(view->navDepth() == 1);

    auto* library = win.findChild<ComponentLibrary*>();
    REQUIRE(library != nullptr);

    // The refusal is a modal box; close it from inside its own event loop
    // so the test does not block.
    QWidget* feedback = nullptr;
    QTimer::singleShot(0, [&feedback] {
        feedback = QApplication::activeModalWidget();
        if (feedback)
            feedback->close();
    });
    library->subcircuitEditDefRequested(QStringLiteral("AND2"));

    // AC6 (05-r1 R3): the Definition push is refused with user-visible
    // feedback instead of silently dropping the level's edits on exit.
    CHECK(feedback != nullptr);
    CHECK(view->navDepth() == 1); // no Definition level was pushed

    view->popOneLevel();
    CHECK(view->navDepth() == 0);
}

TEST_CASE("editing actions route to the active scene")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(and2Def());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);
    REQUIRE(level != root);

    // Undo routes to the level's stack, not the hidden root's.
    auto* extra = new QtGate(BasicComponents::NOT, "N");
    level->addComponent(extra, QPointF(500, 0));
    const int root_before = root->undoStack()->count();

    QAction* undo_act = actionWithText(win, QStringLiteral("&Undo"));
    REQUIRE(undo_act != nullptr);
    REQUIRE(undo_act->isEnabled()); // the level stack gained a command
    undo_act->trigger();
    CHECK(level->components().size() == 4); // the added gate is gone again
    CHECK_FALSE(level->undoStack()->canUndo());
    CHECK(root->undoStack()->count() == root_before);

    // Redo routes to the level's stack as well.
    QAction* redo_act = actionWithText(win, QStringLiteral("&Redo"));
    REQUIRE(redo_act != nullptr);
    REQUIRE(redo_act->isEnabled());
    redo_act->trigger();
    CHECK(level->components().size() == 5); // the gate is back
    CHECK(root->undoStack()->count() == root_before);

    // Delete routes to the active scene.
    QtComponent* gate = findGate(*level, BasicComponents::AND);
    REQUIRE(gate != nullptr);
    gate->setSelected(true);
    QAction* del_act = actionWithText(win, QStringLiteral("Delete"));
    REQUIRE(del_act != nullptr);
    del_act->trigger();
    CHECK(level->components().size() == 4); // the gate is gone, ports remain
    CHECK(root->components().size() == 1);  // the root scene is untouched

    // Copy and Paste route to the active scene. Ports are unselectable, so
    // the copy source is a freshly placed gate.
    auto* copy_me = new QtGate(BasicComponents::XOR, "X");
    level->addComponent(copy_me, QPointF(600, 0));
    copy_me->setSelected(true);
    QAction* copy_act = actionWithText(win, QStringLiteral("&Copy"));
    REQUIRE(copy_act != nullptr);
    REQUIRE(copy_act->isEnabled());
    copy_act->trigger();
    QAction* paste_act = actionWithText(win, QStringLiteral("&Paste"));
    REQUIRE(paste_act != nullptr);
    REQUIRE(paste_act->isEnabled());
    paste_act->trigger();
    CHECK(level->components().size() == 6); // pasted into the level
    CHECK(root->components().size() == 1);

    // The AutoRun toggle routes to the active scene.
    const bool root_auto = root->autoRun();
    QAction* auto_run_act = actionWithText(win, QStringLiteral("&AutoRun"));
    REQUIRE(auto_run_act != nullptr);
    auto_run_act->trigger();
    CHECK(level->autoRun() != root_auto);
    CHECK(root->autoRun() == root_auto);
}

TEST_CASE("in-level drag is undone inside the level")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(and2Def());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);

    QAction* undo_act = actionWithText(win, QStringLiteral("&Undo"));
    REQUIRE(undo_act != nullptr);
    // The level starts with a clean stack: with no in-level edit yet, Undo
    // shows disabled — a stale-enabled action makes Ctrl+Z a silent no-op
    // (QA A11 b).
    CHECK_FALSE(undo_act->isEnabled());

    // Drag the inner gate's body by (100, 60) through the real
    // press/move/release path the scene records.
    QtComponent* gate = findGate(*level, BasicComponents::AND);
    REQUIRE(gate != nullptr);
    const QPointF before = gate->pos();
    dragView(view, before + QPointF(40, 20), before + QPointF(140, 80));
    CHECK(gate->pos() == before + QPointF(100, 60));
    CHECK(level->undoStack()->canUndo()); // recorded on the LEVEL's stack
    CHECK(undo_act->isEnabled());         // the level stack gained a command

    // Ctrl+Z inside the level undoes it there, not at the hidden root.
    const int root_before = root->undoStack()->count();
    undo_act->trigger();
    CHECK(gate->pos() == before);
    CHECK(root->undoStack()->count() == root_before);
}

TEST_CASE("exit-commit undo is consistent across consecutive visits")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(and2Def());
    root->addComponent(instance, QPointF(0, 0));
    QAction* undo_act = actionWithText(win, QStringLiteral("&Undo"));
    REQUIRE(undo_act != nullptr);

    // Two visits with the same steps: move the inner gate, Esc out (the
    // exit auto-applies), one Ctrl+Z at the root, re-enter. The definition
    // must show the pre-visit position every time.
    for (int visit = 0; visit < 2; ++visit)
    {
        view->pushInstance(instance);
        CircuitScene* level = view->currentScene();
        REQUIRE(level != nullptr);

        QtComponent* gate = findGate(*level, BasicComponents::AND);
        REQUIRE(gate != nullptr);
        CHECK(gate->pos() == QPointF(40, 20)); // the pre-visit definition

        const QPointF before = gate->pos();
        dragView(view, before + QPointF(40, 20), before + QPointF(140, 80));

        QTest::keyClick(view->viewport(), Qt::Key_Escape); // exit + apply
        CHECK(view->navDepth() == 0);
        CHECK(instance->definition().components[0].x == 140);

        undo_act->trigger(); // ONE Ctrl+Z undoes the whole visit
        CHECK(instance->definition().components[0].x == 40);
    }
}

TEST_CASE("undo/redo enablement follows the active scene's stack")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(and2Def());
    root->addComponent(instance, QPointF(0, 0)); // root stack: one command

    QAction* undo_act = actionWithText(win, QStringLiteral("&Undo"));
    QAction* redo_act = actionWithText(win, QStringLiteral("&Redo"));
    REQUIRE(undo_act != nullptr);
    REQUIRE(redo_act != nullptr);
    CHECK(undo_act->isEnabled());
    CHECK_FALSE(redo_act->isEnabled());

    // A freshly entered level: its stack is cleared by design, so BOTH
    // actions start disabled — enablement signals do not replay on rebind.
    view->pushInstance(instance);
    CHECK_FALSE(undo_act->isEnabled());
    CHECK_FALSE(redo_act->isEnabled());

    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);
    QtComponent* gate = findGate(*level, BasicComponents::AND);
    REQUIRE(gate != nullptr);

    // An in-level edit enables Undo on the level's stack...
    level->renameLabel(gate, QStringLiteral("Renamed"));
    CHECK(undo_act->isEnabled());
    CHECK_FALSE(redo_act->isEnabled());

    // ...and undoing it enables Redo.
    undo_act->trigger();
    CHECK_FALSE(undo_act->isEnabled());
    CHECK(redo_act->isEnabled());

    // Back at the root, the enablement matches the ROOT stack again.
    QTest::keyClick(view->viewport(), Qt::Key_Escape);
    CHECK(view->navDepth() == 0);
    CHECK(undo_act->isEnabled()); // the root's add is still undoable
    CHECK_FALSE(redo_act->isEnabled());
}

TEST_CASE("in-level switch click toggles and drives the level scheduler")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(switchLedDef());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);

    QtComponent* sw = findGate(*level, BasicComponents::SWITCH);
    QtComponent* led = findGate(*level, BasicComponents::LED);
    REQUIRE(sw != nullptr);
    REQUIRE(led != nullptr);
    // Both start low: the switch drives its net OFF, the LED reads it.
    CHECK(sw->get_state() == State::OFF);
    CHECK(led->get_state() == State::OFF);
    const int root_before = root->undoStack()->count();

    // Click the painted body (local x 10..50) through the view: exactly the
    // gesture QA tried inside a level.
    clickView(view, QPointF(45, 20));

    // The toggle itself works at any depth: the state flips on the LEVEL's
    // switch and the LEVEL's scheduler drives the LEVEL's LED. QA's "no
    // toggle" observation was therefore feedback-only: the status bar and
    // the properties panel stayed bound to the root scene.
    CHECK(sw->get_state() == State::ON);
    CHECK(led->get_state() == State::ON);
    CHECK(level->undoStack()->canUndo()); // recorded on the LEVEL's stack
    CHECK(root->undoStack()->count() == root_before); // the root is untouched
}

TEST_CASE("status bar follows the active scene's simulation status")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    auto* sim_label = win.findChild<QLabel*>(QStringLiteral("simStatusLabel"));
    REQUIRE(sim_label != nullptr);
    CHECK(sim_label->text().contains(QStringLiteral("Stable")));

    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    // Add the instance while AutoRun is still on, so the root stays settled;
    // then turn AutoRun off, which the level inherits, so an in-level toggle
    // leaves the LEVEL pending instead of simulating at once.
    auto* instance = new QtCircuit(switchLedDef());
    root->addComponent(instance, QPointF(0, 0));
    CHECK(root->simStatus() == CircuitScene::SimStatus::SETTLED);

    QAction* auto_run_act = actionWithText(win, QStringLiteral("&AutoRun"));
    REQUIRE(auto_run_act != nullptr);
    auto_run_act->trigger(); // routes to the active scene: the root
    CHECK_FALSE(root->autoRun());

    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);
    CHECK_FALSE(level->autoRun()); // inherited from the root

    QtComponent* sw = findGate(*level, BasicComponents::SWITCH);
    REQUIRE(sw != nullptr);
    clickView(view, QPointF(45, 20));
    CHECK(level->simStatus() == CircuitScene::SimStatus::PENDING);
    // The status bar must show the LEVEL's pending state, not the root's.
    CHECK(sim_label->text().contains(QStringLiteral("pending")));

    QTest::keyClick(view->viewport(), Qt::Key_Escape); // pop back to root
    CHECK(view->navDepth() == 0);
    // Exiting the level commits its edit (the extracted definition): in
    // Manual mode the root defers it instead of settling at once.
    CHECK(root->simStatus() == CircuitScene::SimStatus::PENDING);
    CHECK(sim_label->text().contains(QStringLiteral("Changes pending")));

    // Run at the root settles the committed edit.
    QAction* run_act = actionWithText(win, QStringLiteral("&Run Simulation"));
    REQUIRE(run_act != nullptr);
    run_act->trigger();
    CHECK(root->simStatus() == CircuitScene::SimStatus::SETTLED);
    CHECK(sim_label->text().contains(QStringLiteral("Stable")));
}

TEST_CASE("Reset zeroes the simulation clock")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    auto* sim_label = win.findChild<QLabel*>(QStringLiteral("simStatusLabel"));
    REQUIRE(sim_label != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    // Advance the clock: one step moves time by one, guards a vacuous pass.
    root->stepSimulation();
    REQUIRE(root->time() > 0);

    // Manual mode: Reset's afterEdit() must not re-simulate, so the zeroed
    // clock stays observable (AutoRun would re-advance it while settling).
    QAction* auto_run_act = actionWithText(win, QStringLiteral("&AutoRun"));
    REQUIRE(auto_run_act != nullptr);
    auto_run_act->trigger();
    CHECK_FALSE(root->autoRun());

    // Reset routes to the active scene: its clock goes back to zero and the
    // status bar's existing refresh shows it.
    QAction* reset_act =
        actionWithText(win, QStringLiteral("R&eset Simulation"));
    REQUIRE(reset_act != nullptr);
    reset_act->trigger();
    CHECK(root->time() == 0);
    CHECK(sim_label->text().contains(QStringLiteral("Time 0")));
}

TEST_CASE("properties panel follows the active scene's selection")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    auto* panel = win.findChild<PropertiesPanel*>();
    REQUIRE(panel != nullptr);
    auto* label_edit = panel->findChild<QLineEdit*>();
    REQUIRE(label_edit != nullptr);

    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);
    auto* instance = new QtCircuit(and2Def());
    root->addComponent(instance, QPointF(0, 0));

    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);

    // Select the in-level gate: the panel must show IT, not stale root info.
    QtComponent* gate = findGate(*level, BasicComponents::AND);
    REQUIRE(gate != nullptr);
    gate->setSelected(true);
    guiApp().processEvents(); // the panel's refresh is queued
    CHECK(label_edit->text() == QStringLiteral("G"));
    CHECK(root->selectedItems().isEmpty()); // the root's selection is untouched
}

TEST_CASE("Properties from inside a level selects and shows in the level")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    auto* panel = win.findChild<PropertiesPanel*>();
    REQUIRE(panel != nullptr);
    auto* label_edit = panel->findChild<QLineEdit*>();
    REQUIRE(label_edit != nullptr);

    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);
    auto* instance = new QtCircuit(and2Def());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);

    QtComponent* gate = findGate(*level, BasicComponents::AND);
    REQUIRE(gate != nullptr);

    // The context menu's Properties action emits this on the component under
    // the cursor (popups stay closed in tests — see gfx_context_test).
    Q_EMIT view->propertiesRequested(gate);

    // The selection and the panel must act in the LEVEL, not the root.
    CHECK(gate->isSelected());
    CHECK(level->selectedItems().size() == 1);
    CHECK(root->selectedItems().isEmpty());
    CHECK(label_edit->text() == QStringLiteral("G")); // shown without waiting
}

TEST_CASE("sim actions route to the active scene")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(switchLedDef());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);

    auto* sw =
        dynamic_cast<QtSwitch*>(findGate(*level, BasicComponents::SWITCH));
    QtComponent* led = findGate(*level, BasicComponents::LED);
    REQUIRE(sw != nullptr);
    REQUIRE(led != nullptr);

    // Manual mode at the LEVEL, toggled through the menu action.
    QAction* auto_run_act = actionWithText(win, QStringLiteral("&AutoRun"));
    REQUIRE(auto_run_act != nullptr);
    auto_run_act->trigger();
    CHECK_FALSE(level->autoRun());

    // Step: the pending toggle settles on the LEVEL — its status leaves
    // PENDING only when the LEVEL's own scheduler runs.
    level->toggleSwitch(sw);
    REQUIRE(level->simStatus() == CircuitScene::SimStatus::PENDING);
    QAction* step_act = actionWithText(win, QStringLiteral("&Step Simulation"));
    REQUIRE(step_act != nullptr);
    step_act->trigger();
    CHECK(level->simStatus() == CircuitScene::SimStatus::SETTLED);
    CHECK(led->get_state() == State::ON); // the LEVEL's LED lit up

    // Reset: the LEVEL's scheduler memory is cleared and requeued, so the
    // LEVEL's status goes pending again while the root keeps its settled
    // state. (Switches keep their positions, so the level re-settles to
    // the same values.) Routing this to the hidden root left the level
    // settled.
    QAction* reset_act =
        actionWithText(win, QStringLiteral("R&eset Simulation"));
    REQUIRE(reset_act != nullptr);
    reset_act->trigger();
    CHECK(level->simStatus() == CircuitScene::SimStatus::PENDING);
    CHECK(root->simStatus() == CircuitScene::SimStatus::SETTLED);

    // Run: settles the LEVEL again, not the hidden root.
    level->toggleSwitch(sw);
    REQUIRE(level->simStatus() == CircuitScene::SimStatus::PENDING);
    QAction* run_act = actionWithText(win, QStringLiteral("&Run Simulation"));
    REQUIRE(run_act != nullptr);
    run_act->trigger();
    CHECK(led->get_state() == State::OFF);
    CHECK(level->simStatus() == CircuitScene::SimStatus::SETTLED);

    // The root was never simulated by any of this.
    CHECK(root->simStatus() == CircuitScene::SimStatus::SETTLED);
}

TEST_CASE("Manual toggle defers propagation until Step or Run")
{
    guiApp();
    Fixture f;
    REQUIRE(f.scene.connectPins(f.out, f.in));

    f.scene.setAutoRun(false);
    f.scene.toggleSwitch(f.sw);

    // The switch's own flip shows at once; the work stays queued.
    CHECK(f.sw->get_state() == State::ON);
    CHECK(f.scene.simStatus() == CircuitScene::SimStatus::PENDING);
    // DEFERRAL: the downstream LED must not move until Step/Run.
    CHECK(f.led->get_state() == State::OFF);
}

TEST_CASE("Manual structural edits freeze values and stay pending")
{
    guiApp();
    Fixture f;
    f.scene.setAutoRun(false);

    // The toggle is queued with no wire to drive anything downstream yet.
    f.scene.toggleSwitch(f.sw);
    REQUIRE(f.scene.simStatus() == CircuitScene::SimStatus::PENDING);

    // Wire-add in Manual mode queues the work too: the switch's own net
    // commits at once, but nothing propagates to the LED.
    REQUIRE(f.scene.connectPins(f.out, f.in));
    CHECK(f.scene.simStatus() == CircuitScene::SimStatus::PENDING);
    CHECK(f.out->net()->get_state() == State::ON);
    // DEFERRAL: the LED is frozen — it never ran against a driven net.
    CHECK(f.led->get_state() == State::U);
}

TEST_CASE("Manual Step advances queued work one pass per press")
{
    guiApp();
    Fixture f;
    REQUIRE(f.scene.connectPins(f.out, f.in));

    f.scene.setAutoRun(false);
    f.scene.toggleSwitch(f.sw);
    REQUIRE(f.scene.simStatus() == CircuitScene::SimStatus::PENDING);

    // Each press advances exactly one scheduler pass: time moves by one
    // per press, and the queued toggle propagates.
    const auto t0 = f.scene.time();
    int presses = 0;
    bool more = true;
    while (more && presses < 10)
    {
        more = f.scene.stepSimulation();
        ++presses;
        CHECK(f.scene.time() == t0 + presses);
    }
    REQUIRE_FALSE(more);
    CHECK(f.scene.simStatus() == CircuitScene::SimStatus::SETTLED);
    CHECK(f.led->get_state() == State::ON);

    // F5 settles the next pending edit to Stable.
    f.scene.toggleSwitch(f.sw);
    REQUIRE(f.scene.simStatus() == CircuitScene::SimStatus::PENDING);
    CHECK(f.scene.simulate());
    CHECK(f.scene.simStatus() == CircuitScene::SimStatus::SETTLED);
    CHECK(f.led->get_state() == State::OFF);
}

TEST_CASE("enabling AutoRun settles pending Manual work")
{
    guiApp();
    Fixture f;
    REQUIRE(f.scene.connectPins(f.out, f.in));

    f.scene.setAutoRun(false);
    f.scene.toggleSwitch(f.sw);
    CHECK(f.scene.simStatus() == CircuitScene::SimStatus::PENDING);
    CHECK(f.led->get_state() == State::OFF);

    // The Ctrl+E catch-up: turning AutoRun on simulates what is queued.
    f.scene.setAutoRun(true);
    CHECK(f.scene.simStatus() == CircuitScene::SimStatus::SETTLED);
    CHECK(f.led->get_state() == State::ON);
}

TEST_CASE("AutoRun toggle propagates immediately")
{
    guiApp();
    Fixture f;
    REQUIRE(f.scene.connectPins(f.out, f.in));

    // AutoRun is on by default: the toggle propagates at once.
    f.scene.toggleSwitch(f.sw);
    CHECK(f.scene.simStatus() == CircuitScene::SimStatus::SETTLED);
    CHECK(f.led->get_state() == State::ON);
}

TEST_CASE("Run enablement follows the active scene's AutoRun")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    QAction* run_act = actionWithText(win, QStringLiteral("&Run Simulation"));
    REQUIRE(run_act != nullptr);
    CHECK_FALSE(run_act->isEnabled()); // root starts in AutoRun

    QAction* auto_run_act = actionWithText(win, QStringLiteral("&AutoRun"));
    REQUIRE(auto_run_act != nullptr);
    auto_run_act->trigger(); // manual at the ROOT
    CHECK_FALSE(root->autoRun());
    CHECK(run_act->isEnabled());

    auto* instance = new QtCircuit(switchLedDef());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);
    CHECK_FALSE(level->autoRun()); // inherited from the root
    CHECK(run_act->isEnabled());

    // AutoRun at the LEVEL disables Run although the root is manual:
    // enablement follows the LEVEL, not the root.
    auto_run_act->trigger();
    CHECK(level->autoRun());
    CHECK_FALSE(run_act->isEnabled());

    // Pop back: the rebind sees the checked state flip (level auto -> root
    // manual) and Run re-enables from the ROOT scene's state.
    QTest::keyClick(view->viewport(), Qt::Key_Escape);
    CHECK(view->navDepth() == 0);
    CHECK_FALSE(root->autoRun());
    CHECK(run_act->isEnabled());
}

TEST_CASE("in-level mouse selection shows the properties fields")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    auto* panel = win.findChild<PropertiesPanel*>();
    REQUIRE(panel != nullptr);
    auto* label_edit = panel->findChild<QLineEdit*>();
    REQUIRE(label_edit != nullptr);

    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);
    auto* instance = new QtCircuit(and2Def());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);

    // Click the in-level gate's painted body like a user would.
    QtComponent* gate = findGate(*level, BasicComponents::AND);
    REQUIRE(gate != nullptr);
    clickView(view, QPointF(70, 40));
    guiApp().processEvents(); // the panel's refresh is queued

    CHECK(gate->isSelected());
    CHECK(label_edit->text() == QStringLiteral("G"));
}

TEST_CASE("context menu event path inside a level")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(switchLedDef());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);
    QtComponent* sw = findGate(*level, BasicComponents::SWITCH);
    QtComponent* led = findGate(*level, BasicComponents::LED);
    REQUIRE(sw != nullptr);
    REQUIRE(led != nullptr);

    // Drive the live path contextMenuEvent -> itemAt -> exec on the
    // in-level switch body: the component entries must show up.
    QStringList texts;
    CHECK(gfx_context_test::contextMenuAt(*view, QPointF(45, 20), &texts));
    CHECK(texts.contains(QStringLiteral("Rename")));
    CHECK(texts.contains(QStringLiteral("Properties...")));

    // A wire or a pin under the cursor yields a ZERO-action menu (a wire is
    // neither a component nor a drill-down holder, a QtPin is not a
    // QtComponent). The live exec() on an empty menu displays nothing and
    // returns at once, so the zero-action result is pinned through the
    // exposed builder instead. The menu-content decision is out of scope.
    level->clearSelection();
    QtWire* wire = sw->outputPin(0)->wires().first();
    gfx_context_test::MenuView menu_view(level);
    CHECK(menu_view.buildContextMenu(wire)->actions().isEmpty());
    CHECK(menu_view.buildContextMenu(sw->outputPin(0))->actions().isEmpty());
}

TEST_CASE("Create Subcircuit follows the active scene's selection")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(switchLedDef());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);
    QtComponent* sw = findGate(*level, BasicComponents::SWITCH);
    QtComponent* led = findGate(*level, BasicComponents::LED);
    REQUIRE(sw != nullptr);
    REQUIRE(led != nullptr);

    // The selection lives in the LEVEL; the right-click lands on the
    // unselected switch, so only the active scene's selection can add the
    // Create Subcircuit entry.
    led->setSelected(true);
    CHECK(root->selectedItems().isEmpty());

    QStringList texts;
    CHECK(gfx_context_test::contextMenuAt(*view, QPointF(45, 20), &texts));
    CHECK(texts.contains(QStringLiteral("Create Subcircuit")));
}

TEST_CASE("toolbar Clear empties the active scene")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(switchLedDef());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);
    CHECK_FALSE(level->components().isEmpty());

    QAction* clear_act = actionWithText(win, QStringLiteral("Clear"));
    REQUIRE(clear_act != nullptr);
    clear_act->trigger();

    // Clear acts where the user is editing: the LEVEL empties, the root
    // keeps its instance.
    CHECK(level->components().isEmpty());
    bool root_kept_instance = false;
    for (QtComponent* c : root->components())
        if (c == instance)
            root_kept_instance = true;
    CHECK(root_kept_instance);
}

TEST_CASE("copying a component-less selection clears the clipboard")
{
    guiApp();
    Fixture fx;
    fx.scene.connectPins(fx.out, fx.in); // one wire between the two pins

    // Copy a component first: the clipboard holds it and paste can use it.
    fx.scene.clearSelection();
    fx.sw->setSelected(true);
    REQUIRE(fx.scene.copySelection());
    REQUIRE(CircuitScene::canPaste());

    // QA D2: copying a wire-only selection REPLACES the clipboard instead
    // of leaving the previously copied switch pasteable.
    fx.scene.clearSelection();
    onlyWire(fx.out)->setSelected(true);
    CHECK_FALSE(fx.scene.copySelection());
    CHECK_FALSE(CircuitScene::canPaste());

    // A following paste pastes nothing — no stale switch reappears.
    const auto before = fx.scene.components().size();
    fx.scene.paste();
    CHECK(fx.scene.components().size() == before);
}

TEST_CASE("wire-only Copy is enabled and reaches the clipboard-clear path")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* scene = view->currentScene();
    REQUIRE(scene != nullptr);

    auto* sw = new QtSwitch("S");
    auto* led = new QtLed("L");
    scene->addComponent(sw, QPointF(0, 0));
    scene->addComponent(led, QPointF(200, 0));
    scene->connectPins(sw->outputPin(0), led->inputPin(0));

    QAction* copy_act = actionWithText(win, QStringLiteral("&Copy"));
    QAction* paste_act = actionWithText(win, QStringLiteral("&Paste"));
    REQUIRE(copy_act != nullptr);
    REQUIRE(paste_act != nullptr);

    // Seed the clipboard through the action with a component copy.
    scene->clearSelection();
    sw->setSelected(true);
    REQUIRE(copy_act->isEnabled());
    copy_act->trigger();
    REQUIRE(CircuitScene::canPaste());

    // QA D2 live repro: a wire-only selection must still enable Copy, or
    // Ctrl+C never reaches the clipboard-clearing copySelection().
    // Wire-only: Copy enabled, Cut unchanged (still component-gated).
    scene->clearSelection();
    onlyWire(sw->outputPin(0))->setSelected(true);
    CHECK(copy_act->isEnabled());
    QAction* cut_act = actionWithText(win, QStringLiteral("Cu&t"));
    REQUIRE(cut_act != nullptr);
    CHECK_FALSE(cut_act->isEnabled());

    // Copy via the ACTION clears the clipboard; the following paste then
    // pastes nothing instead of the stale switch.
    copy_act->trigger();
    CHECK_FALSE(CircuitScene::canPaste());
    const auto before = scene->components().size();
    paste_act->trigger();
    CHECK(scene->components().size() == before);

    // Empty selection: Copy stays disabled (unchanged).
    scene->clearSelection();
    CHECK_FALSE(copy_act->isEnabled());
}

TEST_CASE("breadcrumb strip stays pinned at the viewport top-left")
{
    guiApp();
    CircuitScene root("nav-pin");
    auto* instance = new QtCircuit(and2Def());
    root.addComponent(instance, QPointF(0, 0));
    CircuitView view(&root);
    view.resize(800, 600);
    NavBreadcrumbs* crumbs = crumbsOf(view);

    // AC2: the view's first show re-centers the viewport's children,
    // overriding the ctor's move(); the reactive re-pin keeps the strip at
    // the corner even while it is hidden at the root level.
    view.show();
    QTest::qWait(30);
    CHECK(crumbs->pos() == QPoint(0, 0));

    // AC2: a resize at the root keeps the strip pinned.
    view.resize(640, 480);
    QTest::qWait(30);
    CHECK(crumbs->pos() == QPoint(0, 0));

    // Level entry: the strip shows, pinned by the trail rebuild.
    view.pushInstance(instance);
    QTest::qWait(30);
    REQUIRE_FALSE(crumbs->isHidden());
    CHECK(crumbs->pos() == QPoint(0, 0));

    // AC1 (run-012 O2): Fit pans the view through the scrollbars, and a
    // viewport scroll carries the child widgets along — the strip must be
    // re-pinned instead of stranded mid-canvas.
    view.fitCircuit();
    QTest::qWait(30);
    CHECK(crumbs->pos() == QPoint(0, 0));

    // The middle-drag pan shares the same scrollbar path.
    view.centerOn(QPointF(400, 300));
    QTest::qWait(30);
    CHECK(crumbs->pos() == QPoint(0, 0));

    // AC2: resize and a hide/show cycle inside a level keep the strip
    // pinned and visible.
    view.resize(500, 400);
    QTest::qWait(30);
    CHECK(crumbs->pos() == QPoint(0, 0));
    view.hide();
    view.show();
    QTest::qWait(30);
    CHECK_FALSE(crumbs->isHidden());
    CHECK(crumbs->pos() == QPoint(0, 0));

    // Back at the root the strip hides again, pinned for the next visit.
    view.popOneLevel();
    CHECK(crumbs->isHidden());
    CHECK(crumbs->pos() == QPoint(0, 0));
}

TEST_CASE("copying and pasting a subcircuit instance places a second instance")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    // The instance carries a library definition, as placed instances do.
    const SubcircuitDef def = and2Def();
    REQUIRE(view->library().add(def));
    auto* instance = new QtCircuit(def);
    auto* led = new QtLed("L");
    root->addComponent(instance, QPointF(0, 0));
    root->addComponent(led, QPointF(300, 0));
    root->connectPins(instance->outputPin(0), led->inputPin(0));
    const int wires_before = countWires(*root);

    root->clearSelection();
    instance->setSelected(true);
    led->setSelected(true);
    REQUIRE(root->copySelection());
    root->paste();

    // A second instance of the same definition, offset from the first.
    QtCircuit* pasted_instance = nullptr;
    int instances = 0;
    for (QtComponent* c : root->components())
        if (auto* qc = dynamic_cast<QtCircuit*>(c))
        {
            ++instances;
            if (qc != instance)
                pasted_instance = qc;
        }
    REQUIRE(instances == 2);
    REQUIRE(pasted_instance != nullptr);
    CHECK(pasted_instance->kind() == BasicComponents::QTCIRCUIT);
    CHECK(pasted_instance->label() == def.name);
    CHECK(pasted_instance->pos() != instance->pos());

    // The wire between the two replayed onto the pasted pair: exactly one
    // new wire, none lost.
    CHECK(countWires(*root) == wires_before + 1);
}

TEST_CASE("pasting skips an instance whose library definition is gone")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    const SubcircuitDef def = and2Def();
    REQUIRE(view->library().add(def));
    auto* instance = new QtCircuit(def);
    auto* led = new QtLed("L");
    root->addComponent(instance, QPointF(0, 0));
    root->addComponent(led, QPointF(300, 0));
    root->connectPins(instance->outputPin(0), led->inputPin(0));

    root->clearSelection();
    instance->setSelected(true);
    led->setSelected(true);
    REQUIRE(root->copySelection());

    // The definition leaves the library after the copy.
    REQUIRE(view->library().remove(def.name));
    root->paste();

    // The instance entry is skipped; the LED still pastes and the wire
    // whose source was skipped is left out.
    int instances = 0;
    bool led_pasted = false;
    for (QtComponent* c : root->components())
    {
        if (c->kind() == BasicComponents::QTCIRCUIT)
            ++instances;
        if (c != led && c->kind() == BasicComponents::LED)
            led_pasted = true;
    }
    CHECK(instances == 1); // only the original instance
    CHECK(led_pasted);
    CHECK(countWires(*root) == 1);

    // The status bar says why the entry did not paste (run-011 hint
    // convention).
    CHECK(win.statusBar()->currentMessage().contains(
        QStringLiteral("Subcircuit missing from library")));
}

TEST_CASE("boundary ports never enter the clipboard")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    auto* instance = new QtCircuit(and2Def());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);

    QList<QtPort*> ports;
    for (QGraphicsItem* it : level->items())
        if (auto* port = dynamic_cast<QtPort*>(it))
            ports << port;
    REQUIRE_FALSE(ports.isEmpty());

    // Ports refuse selection headlessly (verified): the ctor drops
    // ItemIsSelectable and Qt never sets the flag for items without it,
    // so a forced setSelected() leaves isSelected() false. The copy-side
    // port filter below is the structural guarantee for REQ-3 on top.
    for (QtPort* port : ports)
        port->setSelected(true);
    for (QtPort* port : ports)
        CHECK_FALSE(port->isSelected());
    CHECK(level->selectedItems().isEmpty());

    // Whatever the flags did: a ports-only selection must never reach the
    // clipboard — copySelection() reports no components, clears it, and a
    // following paste pastes nothing.
    CHECK_FALSE(level->copySelection());
    CHECK_FALSE(CircuitScene::canPaste());
    const auto before = level->components().size();
    level->paste();
    CHECK(level->components().size() == before);
}
