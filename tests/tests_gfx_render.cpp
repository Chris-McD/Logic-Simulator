// subcircuit.h declares a local variable named `slots`, so include it before
// any Qt header (Qt defines `slots` as a macro).
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QGraphicsScene>
#include <QImage>
#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <utility>
#include "core/subcircuit.h"

// MSVC ships no LeakSanitizer, and builds without ASan (Release) have no
// LSan runtime, so the suppression calls below become no-ops
#if defined(_MSC_VER) || !defined(LOGISIM_ASAN)
#define LSAN_DISABLE()
#define LSAN_ENABLE()
#else
#if __has_include(<sanitizer/lsan_interface.h>)
#include <sanitizer/lsan_interface.h>
#else
// Hosts without compiler-rt headers (e.g. clang-tidy linting a GCC build):
// the ASan runtime provides the hooks, so declare them locally.
extern "C"
{
    void __lsan_disable();
    void __lsan_enable();
}
#endif
#define LSAN_DISABLE() __lsan_disable()
#define LSAN_ENABLE() __lsan_enable()
#endif

#include "./tests_gfx_support.h"
#include "ui/circuitscene/circuitscene.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/qtwrappers/qtwrappers.h"
#include "ui/theme.h"

namespace
{
// A scene region rendered 1:1 into an image. The region's top-left maps to
// pixel (0,0), so sampledPixel() can be used with scene coordinates directly.
struct RenderedRegion
{
    QImage image;
    QRectF sceneRect;
};

RenderedRegion renderRegion(QGraphicsScene& scene, const QRectF& region)
{
    RenderedRegion out {QImage(int(region.width()), int(region.height()),
                               QImage::Format_ARGB32),
                        region};
    out.image.fill(Theme::BACKGROUND);

    // Qt tears down its font cache before the shared static QApplication in
    // tests_gfx_support.h; the QApplication destructor then repopulates it,
    // which LeakSanitizer reports at process exit. TEXT rendering is required
    // by REQ-13, so ignore these Qt-internal allocations before drawing.
    LSAN_DISABLE();

    QPainter painter(&out.image);
    scene.render(&painter, QRectF(out.image.rect()), region);
    painter.end();
    // Re-enable leak detection so the suppression above is confined to the
    // Qt-internal font-cache allocations made during scene.render(). Without
    // this, LSan is disabled process-wide from the first render onward and any
    // genuine leak in a later test (or in production code) goes unreported.
    LSAN_ENABLE();
    return out;
}

// Design helper: scene position -> image pixel, using the rect that was
// actually handed to QGraphicsScene::render().
QColor sampledPixel(const QImage& image, const QPointF& scene_pos,
                    const QRectF& rendered_scene_rect)
{
    const int x = int(scene_pos.x() - rendered_scene_rect.left());
    const int y = int(scene_pos.y() - rendered_scene_rect.top());
    REQUIRE(x >= 0);
    REQUIRE(y >= 0);
    REQUIRE(x < image.width());
    REQUIRE(y < image.height());
    return image.pixelColor(x, y);
}

QColor sampledPixel(const RenderedRegion& r, const QPointF& scene_pos)
{
    return sampledPixel(r.image, scene_pos, r.sceneRect);
}

// Translucent paint (the selection halo) is composited onto the opaque
// background before it reaches the image; model that composition so the
// result can be compared with the same +/-12 tolerance as solid colours.
QColor overBackground(const QColor& foreground)
{
    const QColor bg = Theme::BACKGROUND;
    const int a = foreground.alpha();
    return {(foreground.red() * a + bg.red() * (255 - a)) / 255,
            (foreground.green() * a + bg.green() * (255 - a)) / 255,
            (foreground.blue() * a + bg.blue() * (255 - a)) / 255, 255};
}

int countPixelsNear(const RenderedRegion& r, const QRectF& region,
                    const QColor& target, int tolerance = 12)
{
    int count = 0;
    for (int x = int(region.left()); x < int(region.right()); ++x)
        for (int y = int(region.top()); y < int(region.bottom()); ++y)
            if (colorsClose(r.image.pixelColor(x - int(r.sceneRect.left()),
                                               y - int(r.sceneRect.top())),
                            target, tolerance))
                ++count;
    return count;
}

// Horizontal extent of a rendered body fill: the leftmost and rightmost
// scene x of an exactly BODY-coloured pixel (the fill is a solid brush;
// text antialiasing blends never match it exactly). When no body pixel was
// found the minimum stays above every possible x, so the callers' checks
// fail.
std::pair<int, int> bodyFillExtentX(const RenderedRegion& r)
{
    int min_x = r.image.width();
    int max_x = -1;
    for (int y = 0; y < r.image.height(); ++y)
        for (int x = 0; x < r.image.width(); ++x)
            if (r.image.pixelColor(x, y) == Theme::BODY)
            {
                const int scene_x = int(r.sceneRect.left()) + x;
                min_x = qMin(min_x, scene_x);
                max_x = qMax(max_x, scene_x);
            }
    return {min_x, max_x};
}

// Switch at (0,0) drives an LED at (200,0): output (60,20), input (210,20),
// wire trunk y=20 between x=60 and x=210 (midpoint column x=140).
struct WireFixture
{
    CircuitScene scene {"render-wire"};
    QtSwitch* sw = new QtSwitch("S");
    QtLed* led = new QtLed("L");
    QtWire* wire = nullptr;

    WireFixture()
    {
        scene.addComponent(sw, QPointF(0, 0));
        scene.addComponent(led, QPointF(200, 0));
        REQUIRE(scene.connectPins(sw->outputPin(0), led->inputPin(0)));
        wire = sw->outputPin(0)->wires().first();
    }
};
} // namespace

TEST_CASE("wire colour follows source pin state")
{
    guiApp();
    WireFixture f;
    const QPointF on_trunk(103, 20); // away from pins, leads and grid dots
    const QRectF region(0, 0, 230, 60);

    SECTION("off wire uses the OFF colour")
    {
        f.scene.simulate();
        REQUIRE(f.wire->from()->state() == State::OFF);
        const RenderedRegion r = renderRegion(f.scene, region);
        CHECK(colorsClose(sampledPixel(r, on_trunk),
                          Theme::stateColor(State::OFF)));
    }

    SECTION("on wire uses the ON colour")
    {
        f.scene.toggleSwitch(f.sw);
        f.scene.simulate();
        REQUIRE(f.wire->from()->state() == State::ON);
        const RenderedRegion r = renderRegion(f.scene, region);
        CHECK(colorsClose(sampledPixel(r, on_trunk),
                          Theme::stateColor(State::ON)));
    }
}

TEST_CASE("led renders state colour and text")
{
    guiApp();
    CircuitScene scene {"render-led"};
    auto* sw = new QtSwitch("S");
    auto* led = new QtLed(""); // no label: only the state text uses Theme::TEXT
    scene.addComponent(sw, QPointF(0, 0));
    scene.addComponent(led, QPointF(200, 0));
    REQUIRE(scene.connectPins(sw->outputPin(0), led->inputPin(0)));

    // LED at (200,0): body centre (240,20), radius 18. The body is an
    // unfilled ellipse, so its centre-row edge pixels carry the state colour.
    const QPointF body_edge(222, 20);
    const QRectF text_rect(222, 2, 36, 36);
    const QRectF region(190, -30, 100, 100);

    State expected = State::OFF;
    SECTION("off")
    {
        scene.simulate();
        expected = State::OFF;
    }
    SECTION("on")
    {
        scene.toggleSwitch(sw);
        scene.simulate();
        expected = State::ON;
    }
    SECTION("unknown")
    {
        scene.doToggleSwitch(sw, State::U);
        scene.simulate();
        expected = State::U;
    }

    REQUIRE(led->get_state() == expected);
    const RenderedRegion r = renderRegion(scene, region);
    CHECK(colorsClose(sampledPixel(r, body_edge), Theme::stateColor(expected)));
    CHECK(countPixelsNear(r, text_rect, Theme::TEXT) > 0);
}

TEST_CASE("selection halo appears and disappears")
{
    guiApp();
    WireFixture f;
    const QPointF halo_probe(103, 23); // 3px off the wire: inside the 8px halo
    const QRectF region(0, 0, 230, 60);

    const RenderedRegion plain = renderRegion(f.scene, region);
    CHECK(colorsClose(sampledPixel(plain, halo_probe), Theme::BACKGROUND));

    f.wire->setSelected(true);
    const RenderedRegion selected = renderRegion(f.scene, region);
    QColor halo = Theme::ACCENT;
    halo.setAlpha(120);
    CHECK(
        colorsClose(sampledPixel(selected, halo_probe), overBackground(halo)));

    f.wire->setSelected(false);
    const RenderedRegion deselected = renderRegion(f.scene, region);
    CHECK(colorsClose(sampledPixel(deselected, halo_probe), Theme::BACKGROUND));
}

TEST_CASE("background grid spacing")
{
    guiApp();
    CircuitScene scene {"render-grid"};
    const RenderedRegion r = renderRegion(scene, QRectF(-5, -5, 120, 120));

    // Minor dots on the 10-unit grid ...
    CHECK(colorsClose(sampledPixel(r, QPointF(10, 10)), Theme::GRID_DOT));
    CHECK(colorsClose(sampledPixel(r, QPointF(20, 20)), Theme::GRID_DOT));
    CHECK(colorsClose(sampledPixel(r, QPointF(30, 30)), Theme::GRID_DOT));
    CHECK(colorsClose(sampledPixel(r, QPointF(40, 40)), Theme::GRID_DOT));
    // ... one coordinate on the 50-unit grid is not enough to be a major.
    CHECK(colorsClose(sampledPixel(r, QPointF(10, 50)), Theme::GRID_DOT));
    CHECK(colorsClose(sampledPixel(r, QPointF(50, 10)), Theme::GRID_DOT));

    // Both coordinates on the 50-unit grid select the brighter major dot.
    CHECK(colorsClose(sampledPixel(r, QPointF(50, 50)), Theme::GRID_MAJOR));
    CHECK_FALSE(colorsClose(sampledPixel(r, QPointF(50, 50)), Theme::GRID_DOT));

    // Between grid points there is only the background.
    CHECK(colorsClose(sampledPixel(r, QPointF(13, 13)), Theme::BACKGROUND));
}

TEST_CASE("junction dot appears only for a shared trunk")
{
    guiApp();
    // Output at (60,60). The two inputs sit above and below it so the source
    // height is an interior branch of the shared trunk at x=140.
    const QRectF region(50, -30, 120, 180);
    const QPointF dot_edge(143,
                           60); // inside the radius-4 dot, off the 2.5px wire

    SECTION("one wire draws no junction dot")
    {
        CircuitScene scene {"render-junction-one"};
        auto* sw = new QtSwitch("S");
        auto* above = new QtLed("A");
        scene.addComponent(sw, QPointF(0, 40));
        scene.addComponent(above, QPointF(200, -20));
        REQUIRE(scene.connectPins(sw->outputPin(0), above->inputPin(0)));
        scene.simulate();

        const RenderedRegion r = renderRegion(scene, region);
        CHECK(colorsClose(sampledPixel(r, QPointF(100, 60)),
                          Theme::stateColor(sw->outputPin(0)->state())));
        CHECK(colorsClose(sampledPixel(r, dot_edge), Theme::BACKGROUND));
    }

    SECTION("two wires fanning out draw a junction dot")
    {
        CircuitScene scene {"render-junction-two"};
        auto* sw = new QtSwitch("S");
        auto* above = new QtLed("A");
        auto* below = new QtLed("B");
        scene.addComponent(sw, QPointF(0, 40));
        scene.addComponent(above, QPointF(200, -20));
        scene.addComponent(below, QPointF(200, 100));
        REQUIRE(scene.connectPins(sw->outputPin(0), above->inputPin(0)));
        REQUIRE(scene.connectPins(sw->outputPin(0), below->inputPin(0)));
        scene.simulate();

        const RenderedRegion r = renderRegion(scene, region);
        CHECK(colorsClose(sampledPixel(r, dot_edge),
                          Theme::stateColor(sw->outputPin(0)->state())));
        CHECK(
            colorsClose(sampledPixel(r, QPointF(143, 90)), Theme::BACKGROUND));
    }
}

TEST_CASE("gate paint fits its bounding rect")
{
    guiApp();
    QGraphicsScene scene; // plain scene: only the gate contributes pixels
    auto* gate = new QtGate(BasicComponents::AND, "");
    scene.addItem(gate);
    gate->setPos(0, 0);

    const QRectF tight = gate->boundingRect();
    const QRectF loose = tight.adjusted(-20, -20, 20, 20);
    const RenderedRegion clipped = renderRegion(scene, tight);
    const RenderedRegion spacious = renderRegion(scene, loose);

    // The gate body really is painted, in both renders.
    const QPointF body(30, 20);
    CHECK(colorsClose(sampledPixel(clipped.image, body, clipped.sceneRect),
                      Theme::stateColor(gate->get_state())));
    CHECK(colorsClose(sampledPixel(spacious.image, body, spacious.sceneRect),
                      Theme::stateColor(gate->get_state())));

    // Every pixel inside boundingRect() must be identical when the same gate
    // is rendered into a larger rectangle: nothing is lost at the edges.
    bool identical = true;
    QPointF first_mismatch;
    for (int x = int(tight.left()) + 2; x < int(tight.right()) - 2; x += 2)
    {
        for (int y = int(tight.top()) + 2; y < int(tight.bottom()) - 2; y += 2)
        {
            const QPointF p(x, y);
            if (!colorsClose(
                    sampledPixel(clipped.image, p, clipped.sceneRect),
                    sampledPixel(spacious.image, p, spacious.sceneRect)))
            {
                identical = false;
                first_mismatch = p;
                break;
            }
        }
        if (!identical)
            break;
    }
    INFO("first mismatch at scene " << first_mismatch.x() << ","
                                    << first_mismatch.y());
    CHECK(identical);
}

namespace
{
// A 2-input AND subcircuit: port0 -> gate.in0, port1 -> gate.in1,
// gate.out0 -> output port0.  Endpoints follow the SubcircuitDef convention
// (component, pin, isSubPin, isOutput).
SubcircuitDef makeAndDef()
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
} // namespace

TEST_CASE("QtCircuit renders and exposes variable pins")
{
    guiApp();
    const SubcircuitDef def = makeAndDef();
    QGraphicsScene scene;
    auto* item = new QtCircuit(def);
    scene.addItem(item);
    item->setPos(0, 0);

    REQUIRE(item->inputPins().size() == 2);
    REQUIRE(item->outputPins().size() == 1);
    CHECK(item->inputPin(0)->pos() == QPointF(0, 10));
    CHECK(item->inputPin(1)->pos() == QPointF(0, 30));
    CHECK(item->outputPin(0)->pos() == QPointF(80, 20));

    // boundingRect() must enclose every pin and the label.
    for (QtPin* pin : item->pins())
        CHECK(item->boundingRect().contains(pin->pos()));

    // Painting must not crash, and the body is really drawn.
    const RenderedRegion r = renderRegion(scene, item->boundingRect());
    const QRectF body = item->boundingRect().adjusted(6, 6, -6, -6);
    CHECK(countPixelsNear(r, body, Theme::BODY) > 0);
}

TEST_CASE("QtCircuit simulates two independent instances after clear")
{
    guiApp();
    CircuitScene scene("qtcircuit-sim");
    const SubcircuitDef def = makeAndDef();

    auto* a = new QtCircuit(def);
    auto* b = new QtCircuit(def);
    scene.addComponent(a, QPointF(0, 0));
    scene.addComponent(b, QPointF(200, 0));

    auto* a0 = new QtSwitch("A0");
    auto* a1 = new QtSwitch("A1");
    auto* b0 = new QtSwitch("B0");
    auto* b1 = new QtSwitch("B1");
    scene.addComponent(a0, QPointF(-200, 0));
    scene.addComponent(a1, QPointF(-200, 100));
    scene.addComponent(b0, QPointF(400, 0));
    scene.addComponent(b1, QPointF(400, 100));

    auto* ya = new QtLed("YA");
    auto* yb = new QtLed("YB");
    scene.addComponent(ya, QPointF(400, 200));
    scene.addComponent(yb, QPointF(600, 200));

    REQUIRE(scene.connectPins(a0->outputPin(0), a->inputPin(0)));
    REQUIRE(scene.connectPins(a1->outputPin(0), a->inputPin(1)));
    REQUIRE(scene.connectPins(b0->outputPin(0), b->inputPin(0)));
    REQUIRE(scene.connectPins(b1->outputPin(0), b->inputPin(1)));
    REQUIRE(scene.connectPins(a->outputPin(0), ya->inputPin(0)));
    REQUIRE(scene.connectPins(b->outputPin(0), yb->inputPin(0)));

    // AC2: each instance reads its own input nets and drives its own output.
    scene.toggleSwitch(a0);
    scene.toggleSwitch(a1);
    scene.toggleSwitch(b0);
    scene.simulate();
    CHECK(ya->get_state() == State::ON);
    CHECK(yb->get_state() == State::OFF);

    // Changing one instance must not change the other.
    scene.toggleSwitch(b1);
    scene.simulate();
    CHECK(ya->get_state() == State::ON);
    CHECK(yb->get_state() == State::ON);

    // AC3: undo/redo of an unrelated add calls Scheduler::clear() and then
    // requeueAll()/queueAll().  The inner gates must be requeued so the item
    // still simulates afterwards.
    auto* spare = new QtSwitch("spare");
    scene.addComponent(spare, QPointF(-400, 0));
    scene.undoStack()->undo();
    scene.undoStack()->redo();

    scene.toggleSwitch(a0); // a0: ON -> OFF
    scene.simulate();
    CHECK(ya->get_state() == State::OFF);
    CHECK(yb->get_state() == State::ON);
}

namespace
{
// A label far wider than any old hitbox-derived label rect (the widest was
// 60 units), so clipping at the old bounds is unmistakable.
const QString LONG_LABEL =
    QStringLiteral("Long label that must not be clipped");

// The font drawLabel() paints component labels with: 9pt bold. Its metrics
// give the text extent the label rect has to cover.
QFontMetrics labelMetrics()
{
    QFont f;
    f.setPointSizeF(9);
    f.setBold(true);
    return QFontMetrics(f);
}

// Horizontal extent of the Theme::TEXT pixels of a rendered region: the
// component label plus the state glyph, the only TEXT-coloured paint. A
// tighter tolerance than the default keeps the antialiased edges of the
// near-white body outline out of the extent.
struct InkExtent
{
    int min_x = 0;
    int max_x = 0;
    bool found = false;
};

InkExtent textInkExtent(const RenderedRegion& r)
{
    InkExtent extent;
    for (int x = 0; x < r.image.width(); ++x)
    {
        for (int y = 0; y < r.image.height(); ++y)
        {
            if (!colorsClose(r.image.pixelColor(x, y), Theme::TEXT, 8))
                continue;
            if (!extent.found)
            {
                extent.min_x = extent.max_x = x;
                extent.found = true;
            }
            else
            {
                extent.min_x = qMin(extent.min_x, x);
                extent.max_x = qMax(extent.max_x, x);
            }
            break; // this column carries text; the next one may too
        }
    }
    return extent;
}

// True when every TEXT-coloured pixel of the render lies inside the
// scene-space rect.
bool inkInside(const RenderedRegion& r, const QRectF& in_scene,
               const InkExtent& ink)
{
    for (int x = ink.min_x; x <= ink.max_x; ++x)
        for (int y = 0; y < r.image.height(); ++y)
            if (colorsClose(r.image.pixelColor(x, y), Theme::TEXT, 8) &&
                !in_scene.contains(r.sceneRect.topLeft() + QPointF(x, y)))
                return false;
    return true;
}
} // namespace

TEST_CASE("long labels paint fully inside the bounding rect")
{
    guiApp();
    const qreal advance = labelMetrics().horizontalAdvance(LONG_LABEL);
    // A region wide enough for the whole label plus the body and pins.
    const QRectF region(-advance, -60, 3 * advance + 140, 180);

    SECTION("switch")
    {
        QGraphicsScene scene;
        auto* sw = new QtSwitch(LONG_LABEL.toStdString());
        scene.addItem(sw);
        sw->setPos(0, 0);

        const QRectF b = sw->boundingRect();
        CHECK(b.width() > 76); // the old fixed rect was 76 units wide

        const RenderedRegion r = renderRegion(scene, region);
        const InkExtent ink = textInkExtent(r);
        REQUIRE(ink.found);
        // The text spans its full font-metric width, not the old 40-unit rect.
        CHECK(ink.max_x - ink.min_x >= advance - 12);

        // Nothing TEXT-coloured is painted outside the item's boundingRect.
        CHECK(inkInside(r, sw->mapToScene(b).boundingRect(), ink));

        // Body and pin geometry is untouched by the long label.
        CHECK(sw->outputPin(0)->pos() == QPointF(60, 20));
    }

    SECTION("led")
    {
        QGraphicsScene scene;
        auto* led = new QtLed(LONG_LABEL.toStdString());
        scene.addItem(led);
        led->setPos(0, 0);

        const QRectF b = led->boundingRect();
        CHECK(b.width() > 76); // the old fixed rect was 76 units wide

        const RenderedRegion r = renderRegion(scene, region);
        const InkExtent ink = textInkExtent(r);
        REQUIRE(ink.found);
        CHECK(ink.max_x - ink.min_x >= advance - 12);

        CHECK(inkInside(r, led->mapToScene(b).boundingRect(), ink));

        CHECK(led->inputPin(0)->pos() == QPointF(10, 20));
    }

    SECTION("subcircuit")
    {
        QGraphicsScene scene;
        auto* circuit = new QtCircuit(makeAndDef());
        circuit->setLabel(LONG_LABEL);
        scene.addItem(circuit);
        circuit->setPos(0, 0);

        const QRectF b = circuit->boundingRect();
        const RenderedRegion r = renderRegion(scene, region);
        const InkExtent ink = textInkExtent(r);
        REQUIRE(ink.found);
        CHECK(ink.max_x - ink.min_x >= advance - 12);

        CHECK(inkInside(r, circuit->mapToScene(b).boundingRect(), ink));

        // The body follows the pins, never the label.
        CHECK(circuit->boundingRect().width() > 107); // old pin-derived width
        CHECK(circuit->inputPin(0)->pos() == QPointF(0, 10));
        CHECK(circuit->inputPin(1)->pos() == QPointF(0, 30));
        CHECK(circuit->outputPin(0)->pos() == QPointF(80, 20));
    }
}

TEST_CASE("renaming a label updates the geometry immediately")
{
    guiApp();
    const qreal half = labelMetrics().horizontalAdvance(LONG_LABEL) / 2.0;

    SECTION("switch")
    {
        QGraphicsScene scene;
        auto* sw = new QtSwitch("S");
        scene.addItem(sw);
        sw->setPos(0, 0);

        const QRectF before = sw->boundingRect();
        const QRectF scene_before = scene.itemsBoundingRect();

        sw->setLabel(LONG_LABEL);
        CHECK(sw->boundingRect().width() > before.width());
        CHECK(scene.itemsBoundingRect().width() > scene_before.width());
        // The whole text extent is inside the new rect: the label is centred
        // on the band above the body (old rect {10,-20,40,16}).
        CHECK(sw->boundingRect().contains(QPointF(30 - half, -12)));
        CHECK(sw->boundingRect().contains(QPointF(30 + half, -12)));

        // Renaming back shrinks the geometry again.
        sw->setLabel(QStringLiteral("S"));
        CHECK(sw->boundingRect() == before);
    }

    SECTION("led")
    {
        QGraphicsScene scene;
        auto* led = new QtLed("L");
        scene.addItem(led);
        led->setPos(0, 0);

        const QRectF before = led->boundingRect();
        const QRectF scene_before = scene.itemsBoundingRect();

        led->setLabel(LONG_LABEL);
        CHECK(led->boundingRect().width() > before.width());
        CHECK(scene.itemsBoundingRect().width() > scene_before.width());
        // The label is centred on the LED body (x = 40), the band above it.
        CHECK(led->boundingRect().contains(QPointF(40 - half, -12)));
        CHECK(led->boundingRect().contains(QPointF(40 + half, -12)));

        led->setLabel(QStringLiteral("L"));
        CHECK(led->boundingRect() == before);
    }

    SECTION("subcircuit")
    {
        QGraphicsScene scene;
        auto* circuit = new QtCircuit(makeAndDef());
        scene.addItem(circuit);
        circuit->setPos(0, 0);

        const QRectF before = circuit->boundingRect();
        const QRectF scene_before = scene.itemsBoundingRect();

        circuit->setLabel(LONG_LABEL);
        CHECK(circuit->boundingRect().width() > before.width());
        CHECK(scene.itemsBoundingRect().width() > scene_before.width());

        circuit->setLabel(QStringLiteral("AND2"));
        CHECK(circuit->boundingRect() == before);
    }
}

TEST_CASE("facing rotation ignores the label length")
{
    guiApp();
    const qreal half = labelMetrics().horizontalAdvance(LONG_LABEL) / 2.0;

    for (Facing facing :
         {Facing::EAST, Facing::SOUTH, Facing::WEST, Facing::NORTH})
    {
        CAPTURE(static_cast<int>(facing));

        // The switch pivots about its body centre: the long label must not
        // move it, so both switches' pins land on the same grid points.
        QGraphicsScene scene;
        auto* short_sw = new QtSwitch("S");
        auto* long_sw = new QtSwitch(LONG_LABEL.toStdString());
        scene.addItem(short_sw);
        scene.addItem(long_sw);
        short_sw->setPos(0, 0);
        long_sw->setPos(0, 0);
        short_sw->setFacing(facing);
        long_sw->setFacing(facing);

        CHECK(long_sw->outputPin(0)->scenePos() ==
              short_sw->outputPin(0)->scenePos());
        const QPointF out = long_sw->outputPin(0)->scenePos();
        CHECK(out.x() ==
              std::round(out.x() / Theme::GRID_SIZE) * Theme::GRID_SIZE);
        CHECK(out.y() ==
              std::round(out.y() / Theme::GRID_SIZE) * Theme::GRID_SIZE);
        CHECK(long_sw->pos() == short_sw->pos());
        // The item rect still encloses the full label extent at this facing.
        CHECK(long_sw->boundingRect().contains(QPointF(30 - half, -12)));
        CHECK(long_sw->boundingRect().contains(QPointF(30 + half, -12)));

        // The LED label is centred on the body (x = 40), 10 units right of
        // the old boundingRect centre: the pivot must not follow it.
        QGraphicsScene led_scene;
        auto* short_led = new QtLed("L");
        auto* long_led = new QtLed(LONG_LABEL.toStdString());
        led_scene.addItem(short_led);
        led_scene.addItem(long_led);
        short_led->setPos(0, 0);
        long_led->setPos(0, 0);
        short_led->setFacing(facing);
        long_led->setFacing(facing);

        CHECK(long_led->inputPin(0)->scenePos() ==
              short_led->inputPin(0)->scenePos());
        CHECK(long_led->boundingRect().contains(QPointF(40 - half, -12)));
        CHECK(long_led->boundingRect().contains(QPointF(40 + half, -12)));
    }
}

TEST_CASE("QtCircuit body spans the pin columns so pins sit on the edges")
{
    guiApp();
    const SubcircuitDef def = makeAndDef(); // labels A/B/Y, name AND2
    QGraphicsScene scene;
    auto* item = new QtCircuit(def);
    scene.addItem(item);
    item->setPos(0, 0);

    // The alignment must not move the canonical pin positions.
    CHECK(item->inputPin(0)->pos() == QPointF(0, 10));
    CHECK(item->inputPin(1)->pos() == QPointF(0, 30));
    CHECK(item->outputPin(0)->pos() == QPointF(80, 20));

    // The body fill must start at the input pin column (x = 0) and end at
    // the output pin column (x = 80), so the pins sit on the box edges and
    // wires attach there. The outline stroke and antialiasing may bleed a
    // couple of pixels either side of the edge.
    const RenderedRegion r = renderRegion(scene, item->boundingRect());
    const std::pair<int, int> fill = bodyFillExtentX(r);
    CHECK(fill.first >= 0);
    CHECK(fill.first <= 3);
    CHECK(fill.second >= 77);
    CHECK(fill.second <= 80);
}

TEST_CASE("QtCircuit wires attach at the body edge pins")
{
    guiApp();
    CircuitScene scene("qtcircuit-wire-edge");
    SubcircuitDef def = makeAndDef();
    def.name = "";
    def.inputs[0].label = "";
    def.inputs[1].label = "";
    def.outputs[0].label = "";

    auto* item = new QtCircuit(def);
    scene.addComponent(item, QPointF(0, 0));
    auto* sw = new QtSwitch("S");
    scene.addComponent(sw, QPointF(-200, 0));
    REQUIRE(scene.connectPins(sw->outputPin(0), item->inputPin(0)));
    scene.simulate();

    // The wire ends at the input pin (0, 10) on the body's left edge; its
    // final segment runs in from the left, clear of the pin dot and body.
    const RenderedRegion r = renderRegion(scene, QRectF(-160, -30, 200, 90));
    CHECK(countPixelsNear(r, QRectF(-20, 4, 16, 12),
                          Theme::stateColor(State::OFF)) > 0);
}

TEST_CASE("QtCircuit renders pin labels outside the body")
{
    guiApp();
    SubcircuitDef def = makeAndDef();
    def.name = ""; // empty name: only the pin labels paint text pixels
    def.inputs[0].label = "IN1";
    def.inputs[1].label = "IN2";
    def.outputs[0].label = "OUT";
    QGraphicsScene scene;
    auto* item = new QtCircuit(def);
    scene.addItem(item);
    item->setPos(0, 0);

    // The body spans the pin columns x = 0..80: input labels paint left of
    // the left edge, output labels right of the right edge, upright and
    // readable, and no label text falls inside the body.
    const QRectF region(-60, -30, 200, 90);
    const QRectF left_of_body(-60, -30, 60, 90); // x in [-60, 0)
    const QRectF inside_body(0, -30, 80, 90);    // x in [0, 80)
    const QRectF right_of_body(80, -30, 60, 90); // x in [80, 140)
    const RenderedRegion r = renderRegion(scene, region);
    CHECK(countPixelsNear(r, left_of_body, Theme::TEXT) > 0);
    CHECK(countPixelsNear(r, right_of_body, Theme::TEXT) > 0);
    CHECK(countPixelsNear(r, inside_body, Theme::TEXT) == 0);

    // No text may sit on the body fill itself: locate the fill extent and
    // assert no text pixels overlap it.
    const std::pair<int, int> fill =
        bodyFillExtentX(renderRegion(scene, item->boundingRect()));
    CHECK(countPixelsNear(r,
                          QRectF(fill.first, -30, fill.second - fill.first, 90),
                          Theme::TEXT) == 0);
}

TEST_CASE("QtCircuit bounding rect encloses long pin labels")
{
    guiApp();
    SubcircuitDef def = makeAndDef();
    def.name = "";
    def.inputs[0].label = "LONG_INPUT_PIN_LABEL_AAAA";
    def.inputs[1].label = "";
    def.outputs[0].label = "LONG_OUTPUT_PIN_LABEL_BBBB";

    QGraphicsScene scene;
    auto* item = new QtCircuit(def);
    scene.addItem(item);
    item->setPos(0, 0);

    // Long labels widen the rect beyond the plain pin layout, and clearing
    // them on rebuild shrinks it back.
    const double wide = item->boundingRect().width();
    SubcircuitDef bare = def;
    bare.inputs[0].label = "";
    bare.inputs[1].label = "";
    bare.outputs[0].label = "";
    REQUIRE(item->rebuild(bare));
    CHECK(item->boundingRect().width() < wide);

    // Every painted pixel must fit inside boundingRect(): nothing is lost at
    // the edges when the same item is rendered into a larger rectangle.
    REQUIRE(item->rebuild(def));
    const QRectF tight = item->boundingRect();
    const RenderedRegion clipped = renderRegion(scene, tight);
    const RenderedRegion spacious =
        renderRegion(scene, tight.adjusted(-30, -30, 30, 30));

    // Both sides carry label ink outside the body: left of the left edge
    // (x = 0) and right of the right edge (x = 80), next to their pins.
    CHECK(countPixelsNear(
              clipped,
              QRectF(tight.left(), tight.top(), -tight.left(), tight.height()),
              Theme::TEXT) > 0);
    CHECK(countPixelsNear(
              clipped,
              QRectF(80, tight.top(), tight.right() - 80, tight.height()),
              Theme::TEXT) > 0);

    bool identical = true;
    QPointF first_mismatch;
    for (int x = int(tight.left()) + 2; x < int(tight.right()) - 2; x += 2)
    {
        for (int y = int(tight.top()) + 2; y < int(tight.bottom()) - 2; y += 2)
        {
            const QPointF p(x, y);
            if (!colorsClose(
                    sampledPixel(clipped.image, p, clipped.sceneRect),
                    sampledPixel(spacious.image, p, spacious.sceneRect)))
            {
                identical = false;
                first_mismatch = p;
                break;
            }
        }
        if (!identical)
            break;
    }
    INFO("first mismatch at scene " << first_mismatch.x() << ","
                                    << first_mismatch.y());
    CHECK(identical);
}

TEST_CASE("instance name label anchored above body, clears pin labels")
{
    guiApp();
    // Thin body: a single input and output pin give the body the pin row
    // (y = 10) plus the ±8 vertical margin, i.e. x 0..80, y 2..18. A name
    // wider than the body used to collide with the body and the side pin
    // labels when centred on it (QA G2), so the approved rule anchors the
    // label above the body top instead.
    SubcircuitDef def;
    def.name = LONG_LABEL.toStdString();
    def.inputs = {{"IN", 0, 10}};
    def.outputs = {{"OUT", 80, 10}};

    QGraphicsScene scene;
    auto* item = new QtCircuit(def);
    scene.addItem(item);
    item->setPos(0, 0);

    const qreal advance = labelMetrics().horizontalAdvance(LONG_LABEL);
    const qreal w = advance + 8; // the labelRect padding
    const qreal h = labelMetrics().height();
    const QRectF body(0, 2, 80, 16); // bodyRect() derived from the pins
    // Approved anchor: bottom edge at bodyRect().top(), centred on the
    // body x. It must not touch the body, and the pin labels stay clear:
    // they are vertically centred on the pin y, so their top edge
    // (10 - h/2) sits below the label bottom (2) because the body's 8px
    // vertical margin exceeds half the label height.
    const QRectF label(40 - w / 2, 2 - h, w, h);
    CHECK_FALSE(label.intersects(body));
    CHECK(2 < 10 - h / 2);

    // A region covering the whole label plus the pin-label bands.
    const QRectF region(40 - w / 2 - 40, 2 - h - 10, w + 80, h + 36);
    const RenderedRegion r = renderRegion(scene, region);

    // The name never paints across the body ...
    CHECK(countPixelsNear(r, body, Theme::TEXT) == 0);
    // ... it paints above the body top instead: full width and centred.
    const RenderedRegion above = renderRegion(
        scene, QRectF(40 - w / 2 - 10, 2 - h - 10, w + 20, h + 10));
    const InkExtent ink = textInkExtent(above);
    REQUIRE(ink.found);
    CHECK(ink.max_x - ink.min_x >= advance - 12);
    CHECK(std::abs((ink.min_x + ink.max_x) / 2.0 - (w / 2 + 10)) <= 6);

    // The pin labels keep their beside-the-pin placement (unchanged rule).
    CHECK(countPixelsNear(r, QRectF(-60, 0, 54, 20), Theme::TEXT) > 0);
    CHECK(countPixelsNear(r, QRectF(86, 0, 40, 20), Theme::TEXT) > 0);
}

TEST_CASE("boundingRect contains above-body label")
{
    guiApp();
    SubcircuitDef def;
    def.name = LONG_LABEL.toStdString();
    def.inputs = {{"IN", 0, 10}};
    def.outputs = {{"OUT", 80, 10}};
    QGraphicsScene scene;
    auto* item = new QtCircuit(def);
    scene.addItem(item);
    item->setPos(0, 0);

    const qreal advance = labelMetrics().horizontalAdvance(LONG_LABEL);
    const qreal w = advance + 8; // the labelRect padding
    const qreal h = labelMetrics().height();
    // Approved anchor: bottom edge at the body top (y = 2), horizontally
    // centred on the body (x = 40). The rect must not clip the label.
    const QRectF label(40 - w / 2, 2 - h, w, h);
    CHECK(item->boundingRect().contains(label));

    SECTION("rotated instance keeps the label upright and unclipped")
    {
        // SOUTH turns the item 90 degrees; drawUprightText() undoes the
        // rotation about the label rect centre, so the name still reads
        // left-to-right while the rotated bounding rect is tall and narrow.
        // The scene must not cull the upright text at that narrow AABB:
        // render a region wide enough for the horizontal text and check
        // the full extent survives.
        item->setFacing(Facing::SOUTH);
        const QRectF scene_b =
            item->mapToScene(item->boundingRect()).boundingRect();
        CHECK(scene_b.width() < advance); // the rotated rect is narrow in x
        const RenderedRegion r =
            renderRegion(scene, scene_b.adjusted(-advance, -40, advance, 40));
        const InkExtent ink = textInkExtent(r);
        REQUIRE(ink.found);
        // Upright and unclipped: the name spans its full font-metric
        // width, not the rotated rect's narrow horizontal extent.
        CHECK(ink.max_x - ink.min_x >= advance - 12);
    }
}

TEST_CASE("QtCircuit rebuild updates pin labels and geometry")
{
    guiApp();
    SubcircuitDef def = makeAndDef();
    def.name = "";
    def.inputs[0].label = "";
    def.inputs[1].label = "";
    def.outputs[0].label = "";

    QGraphicsScene scene;
    auto* item = new QtCircuit(def);
    scene.addItem(item);
    item->setPos(0, 0);

    const QRectF region(-60, -30, 200, 90);
    const QRectF left_of_body(-60, -30, 60, 90); // x in [-60, 0)
    const QRectF right_of_body(80, -30, 60, 90); // x in [80, 140)

    // An unnamed definition paints no pin-label text.
    const RenderedRegion bare = renderRegion(scene, region);
    CHECK(countPixelsNear(bare, left_of_body, Theme::TEXT) == 0);
    CHECK(countPixelsNear(bare, right_of_body, Theme::TEXT) == 0);
    const double bare_width = item->boundingRect().width();

    // Editing the labels shows them outside the body and widens the rect.
    SubcircuitDef named = def;
    named.inputs[0].label = "AA";
    named.inputs[1].label = "BB";
    named.outputs[0].label = "CC";
    REQUIRE(item->rebuild(named));
    CHECK(item->boundingRect().width() > bare_width);
    const RenderedRegion labelled = renderRegion(scene, region);
    CHECK(countPixelsNear(labelled, left_of_body, Theme::TEXT) > 0);
    CHECK(countPixelsNear(labelled, right_of_body, Theme::TEXT) > 0);

    // Emptying them again removes the text and the extra width.
    REQUIRE(item->rebuild(def));
    CHECK(item->boundingRect().width() == bare_width);
    const RenderedRegion cleared = renderRegion(scene, region);
    CHECK(countPixelsNear(cleared, left_of_body, Theme::TEXT) == 0);
    CHECK(countPixelsNear(cleared, right_of_body, Theme::TEXT) == 0);
}
