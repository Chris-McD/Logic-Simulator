// File: theme.h
#pragma once
#include <QColor>

// Central place for every colour and size used by the renderer.
namespace Theme {
    inline const QColor Background {0x1e, 0x1f, 0x24};
    inline const QColor GridDot    {0x3a, 0x3d, 0x46};
    inline const QColor GridMajor  {0x4d, 0x51, 0x5c};
    inline const QColor Body       {0x2b, 0x2e, 0x37};
    inline const QColor Outline    {0xd8, 0xdc, 0xe4};
    inline const QColor High       {0x4a, 0xde, 0x80};   // logic 1
    inline const QColor Low        {0x6b, 0x72, 0x80};   // logic 0
    inline const QColor Accent     {0x60, 0xa5, 0xfa};   // selection / hover
    inline const QColor Text       {0xe5, 0xe7, 0xeb};

    constexpr double GridSize  = 10.0;
    constexpr double WireWidth = 2.5;
    constexpr double BodyPen   = 2.0;

    inline QColor signal(bool v) { return v ? High : Low; }
}

