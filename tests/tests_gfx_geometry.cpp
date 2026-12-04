#include <QApplication>
#include <QGraphicsScene>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPointF>
#include <QSize>
#include <QtGlobal>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include "../src/app/circuitscene/circuitscene.h"
#include "../src/app/circuitview/circuitview.h"
#include "../src/app/qtwrappers/qtwrappers.h"
#include "../src/app/theme.h"
#include "tests_gfx_support.h"

// The tests_gfx target links Qt and Catch2 but not the app sources (and the
// build files are out of scope for these tests). Pull the implementation units
// needed by the geometry/state cases into this one translation unit so the
// public APIs below resolve without changing the build.
#include "../src/app/circuitscene/circuitscene.cpp"
#include "../src/app/circuitscene/undocommands.cpp"
#include "../src/app/circuitview/circuitview.cpp"
#include "../src/app/qtwrappers/qtcomponent.cpp"
#include "../src/app/qtwrappers/qtgate/qtgate.cpp"
#include "../src/app/qtwrappers/qtled/qtled.cpp"
#include "../src/app/qtwrappers/qtpin/qtpin.cpp"
#include "../src/app/qtwrappers/qtswitch/qtswitch.cpp"
#include "../src/app/qtwrappers/qtwire/qtwire.cpp"

namespace
{
QPointF elementPoint(const QPainterPath& path, int i)
{
    const QPainterPath::Element e = path.elementAt(i);
    return {e.x, e.y};
}

bool same(double a, double b)
{
    return std::abs(a - b) <= 1e-6;
}

bool finitePath(const QPainterPath& path)
{
    for (int i = 0; i < path.elementCount(); ++i)
    {
        const QPointF p = elementPoint(path, i);
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()))
            return false;
    }
    return true;
}

bool axisAlignedPath(const QPainterPath& path)
{
    for (int i = 1; i < path.elementCount(); ++i)
    {
        const QPointF a = elementPoint(path, i - 1);
        const QPointF b = elementPoint(path, i);
        if (!same(a.x(), b.x()) && !same(a.y(), b.y()))
            return false;
    }
    return true;
}
} // namespace

TEST_CASE("headless app and empty scene render")
{
    guiApp();
    REQUIRE(QApplication::instance() != nullptr);

    QGraphicsScene scene;
    QImage image(64, 64, QImage::Format_ARGB32);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    scene.render(&painter);
    painter.end();

    REQUIRE_FALSE(image.isNull());
    REQUIRE(image.size() == QSize(64, 64));
}

TEST_CASE("wire route stays Manhattan and snapped")
{
    guiApp();
    // Raw midpoint x is 48; the routed turning column must snap to 50.
    const QPointF a(3, 20);
    const QPointF b(93, 50);
    const QPainterPath path = QtWire::route(a, b);

    REQUIRE(path.elementCount() == 4);
    REQUIRE(path.elementAt(0).type == QPainterPath::MoveToElement);
    REQUIRE(elementPoint(path, 0) == a);
    REQUIRE(path.elementAt(3).type == QPainterPath::LineToElement);
    REQUIRE(elementPoint(path, 3) == b);
    REQUIRE(axisAlignedPath(path));
    REQUIRE(finitePath(path));

    const double turn_x = path.elementAt(1).x;
    REQUIRE(same(turn_x, 50.0));
    REQUIRE(
        same(turn_x, std::round(turnX / Theme::GridSize) * Theme::GridSize));
    REQUIRE(same(path.elementAt(1).y, a.y()));
    REQUIRE(same(path.elementAt(2).x, turn_x));
    REQUIRE(same(path.elementAt(2).y, b.y()));
}

TEST_CASE("wire route loops around a pin behind the source")
{
    guiApp();
    const QPointF a(100, 20);
    const QPointF b(40, 60); // behind a: b.x() < a.x() + 20
    const QPainterPath path = QtWire::route(a, b);

    REQUIRE(path.elementCount() == 6);
    REQUIRE(elementPoint(path, 0) == a);
    REQUIRE(elementPoint(path, 5) == b);
    REQUIRE(axisAlignedPath(path));
    REQUIRE(finitePath(path));

    const double mid_y = path.elementAt(2).y;
    REQUIRE(same(mid_y, 40.0));
    REQUIRE(same(mid_y, std::round(midY / Theme::GridSize) * Theme::GridSize));
    REQUIRE(same(path.elementAt(1).x, a.x() + 20)); // out stub
    REQUIRE(same(path.elementAt(1).y, a.y()));
    REQUIRE(same(path.elementAt(3).x, b.x() - 20)); // in stub
    REQUIRE(same(path.elementAt(3).y, mid_y));
    REQUIRE(same(path.elementAt(4).x, b.x() - 20));
    REQUIRE(same(path.elementAt(4).y, b.y()));
}

TEST_CASE("coincident wire endpoints are finite")
{
    guiApp();
    const QPointF p(37, 53);
    const QPainterPath path = QtWire::route(p, p);

    REQUIRE(path.elementCount() > 0);
    REQUIRE(finitePath(path));
    REQUIRE(axisAlignedPath(path));
    REQUIRE(elementPoint(path, 0) == p);
    REQUIRE(elementPoint(path, path.elementCount() - 1) == p);
    REQUIRE(std::isfinite(path.boundingRect().x()));
    REQUIRE(std::isfinite(path.boundingRect().y()));
    REQUIRE(std::isfinite(path.boundingRect().width()));
    REQUIRE(std::isfinite(path.boundingRect().height()));
}

TEST_CASE("component position snaps to grid in a scene")
{
    guiApp();
    QGraphicsScene scene;
    QtLed led("L");
    QtGate gate(BasicComponents::AND, "G");
    QtSwitch sw("S");
    scene.addItem(&led);
    scene.addItem(&gate);
    scene.addItem(&sw);

    led.setPos(QPointF(13, 27));
    gate.setPos(QPointF(-7, 33));
    sw.setPos(QPointF(26, 42));

    REQUIRE(led.pos() == QPointF(10, 30));
    REQUIRE(gate.pos() == QPointF(-10, 30));
    REQUIRE(sw.pos() == QPointF(30, 40));

    // A child pin follows its snapped owner and stays on a grid point.
    REQUIRE(led.inputPin(0)->scenePos() == QPointF(20, 50));
    REQUIRE(sw.outputPin(0)->scenePos() == QPointF(90, 60));
}

TEST_CASE("pin compatibility rules")
{
    guiApp();
    QtSwitch out1("A");
    QtSwitch out2("B");
    QtLed in1("L1");
    QtLed in2("L2");
    QtGate gate(BasicComponents::AND, "G");

    QtPin* output = out1.outputPin(0);
    QtPin* input = in1.inputPin(0);
    REQUIRE(output != nullptr);
    REQUIRE(input != nullptr);

    SECTION("opposite directions on different owners are accepted")
    {
        REQUIRE(output->canConnectTo(input));
        REQUIRE(input->canConnectTo(output));
    }

    SECTION("same-direction pins are rejected")
    {
        REQUIRE_FALSE(output->canConnectTo(out2.outputPin(0)));
        REQUIRE_FALSE(input->canConnectTo(in2.inputPin(0)));
    }

    SECTION("self, null and same-owner pairs are rejected")
    {
        REQUIRE_FALSE(output->canConnectTo(output));
        REQUIRE_FALSE(input->canConnectTo(input));
        REQUIRE_FALSE(output->canConnectTo(nullptr));
        REQUIRE_FALSE(input->canConnectTo(nullptr));
        REQUIRE_FALSE(gate.outputPin(0)->canConnectTo(gate.inputPin(0)));
        REQUIRE_FALSE(gate.inputPin(0)->canConnectTo(gate.outputPin(0)));
    }
}

TEST_CASE("graphics item casts are distinct")
{
    guiApp();
    QtSwitch sw("S");
    QtLed led("L");
    QtWire wire(sw.outputPin(0), led.inputPin(0));

    QtPin* pin = sw.outputPin(0);
    REQUIRE(qgraphicsitem_cast<QtPin*>(pin) == pin);
    REQUIRE(qgraphicsitem_cast<QtWire*>(&wire) == &wire);
    REQUIRE(qgraphicsitem_cast<QtComponent*>(&led) == &led);

    REQUIRE(qgraphicsitem_cast<QtWire*>(pin) == nullptr);
    REQUIRE(qgraphicsitem_cast<QtComponent*>(pin) == nullptr);
    REQUIRE(qgraphicsitem_cast<QtPin*>(&wire) == nullptr);
    REQUIRE(qgraphicsitem_cast<QtComponent*>(&wire) == nullptr);
    REQUIRE(qgraphicsitem_cast<QtPin*>(&led) == nullptr);
    REQUIRE(qgraphicsitem_cast<QtWire*>(&led) == nullptr);
}

TEST_CASE("view zoom stays within limits")
{
    guiApp();
    CircuitScene scene("zoom");
    CircuitView view(&scene);

    REQUIRE(same(view.transform().m11(), 1.0));

    for (int i = 0; i < 30; ++i)
        view.zoomIn();
    REQUIRE(view.transform().m11() <= 4.0 + 1e-9);
    REQUIRE(same(view.transform().m11(), 4.0));

    for (int i = 0; i < 60; ++i)
        view.zoomOut();
    REQUIRE(view.transform().m11() >= 0.25 - 1e-9);
    REQUIRE(same(view.transform().m11(), 0.25));

    view.resetZoom();
    REQUIRE(same(view.transform().m11(), 1.0));
    REQUIRE(same(view.transform().m22(), 1.0));
    REQUIRE(std::abs(view.transform().m12()) < 1e-9);
    REQUIRE(std::abs(view.transform().m21()) < 1e-9);

    view.zoomIn();
    REQUIRE(view.transform().m11() > 1.0);
    REQUIRE(scene.items().isEmpty());
    view.fitCircuit(); // empty scene: safe no-op, transform unchanged
    REQUIRE(same(view.transform().m11(), 1.2));
}

TEST_CASE("theme maps every logic state")
{
    guiApp();
    REQUIRE(colorsClose(Theme::stateColor(State::ON), Theme::On));
    REQUIRE(Theme::stateText(State::ON) == "1");
    REQUIRE(colorsClose(Theme::stateColor(State::OFF), Theme::Off));
    REQUIRE(Theme::stateText(State::OFF) == "0");
    REQUIRE(colorsClose(Theme::stateColor(State::Z), Theme::Z));
    REQUIRE(Theme::stateText(State::Z) == "Z");
    REQUIRE(colorsClose(Theme::stateColor(State::U), Theme::U));
    REQUIRE(Theme::stateText(State::U) == "U");
}

// CircuitScene and CircuitView carry Q_OBJECT; make AUTOMOC emit their
// metaobjects into this target (no build-file edits needed).
#include "../src/app/circuitscene/moc_circuitscene.cpp"
#include "../src/app/circuitview/moc_circuitview.cpp"
