#include <QApplication>
#include <catch2/catch_session.hpp>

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