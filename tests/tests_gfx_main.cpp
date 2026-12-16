#include <QApplication>
#include <QFile>
#include <QTemporaryDir>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include "./tests_gfx_support.h"
#include "ui/mainwindow/mainwindow.h"

TEST_CASE("demo circuit sets window title")
{
    guiApp();
    MainWindow win;
    win.loadDemo();
    CHECK(win.windowTitle() == QStringLiteral("Demo Circuit - LogiSim"));
}

TEST_CASE("new project and opened files keep their window titles")
{
    guiApp();
    MainWindow win;
    CHECK(win.windowTitle() == QStringLiteral("Untitled - LogiSim"));

    const QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("my_circuit.json"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(R"({"format": "logisim-save"})");
    file.close();

    REQUIRE(win.openProject(path));
    CHECK(win.windowTitle() == QStringLiteral("my_circuit - LogiSim"));
}

// Custom main for tests_gfx: the QApplication is a stack object in main, so
// it is destroyed before any static destructor runs (including QtNetwork's
// lazily created internal statics), avoiding the exit-time teardown crash.
// The offscreen platform is forced before Qt initialises its platform
// plugin so the binary runs without an env var.
int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    return Catch::Session().run(argc, argv);
}