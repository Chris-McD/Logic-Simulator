#pragma once

#include <QApplication>
#include <QColor>
#include <cstdlib>

// One process-wide QApplication for every gfx test. It is constructed on
// main's stack by tests_gfx_main.cpp (before Catch2 runs), so guiApp() just
// returns the existing instance instead of creating a second app.
inline QApplication& guiApp()
{
    return *static_cast<QApplication*>(QCoreApplication::instance());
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
