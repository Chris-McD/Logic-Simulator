#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QGraphicsScene>
#include <QImage>
#include <QPainter>
#include <QSize>

#include "tests_gfx_support.h"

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
