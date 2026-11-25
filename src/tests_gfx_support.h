#pragma once

#include <QApplication>
#include <QColor>
#include <cstdlib>

// One process-wide QApplication for every gfx test, forced headless before Qt
// initialises its platform plugin so the binary runs without an env var.
inline QApplication& guiApp()
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    static int argc = 1;
    static char arg0[] = "tests_gfx";
    static char* argv[] = {arg0, nullptr};
    static QApplication app(argc, argv);
    return app;
}

// Antialiasing makes exact colour equality unreliable; compare channels with
// a small tolerance instead.
inline bool colorsClose(const QColor& a, const QColor& b, int tolerance = 12)
{
    return std::abs(a.red() - b.red()) <= tolerance &&
           std::abs(a.green() - b.green()) <= tolerance &&
           std::abs(a.blue() - b.blue()) <= tolerance &&
           std::abs(a.alpha() - b.alpha()) <= tolerance;
}
