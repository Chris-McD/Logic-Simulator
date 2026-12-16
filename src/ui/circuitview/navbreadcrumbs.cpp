/****************************************************************************
 *
 * @file navbreadcrumbs.cpp
 * @author Ninjune
 * @date 2026-12-16
 *
 * @details
 * Defines the NavBreadcrumbs class implementation of the GUI.
 *
 ****************************************************************************/
#include "ui/circuitview/navbreadcrumbs.h"
#include <QHBoxLayout>
#include <QPalette>
#include <QToolButton>
#include "ui/theme.h"

/*****************************************************************************
 * @brief NavBreadcrumbs constructor, lays the segments out in a row
 * @param[in] parent Parent widget for this strip
 *****************************************************************************/
NavBreadcrumbs::NavBreadcrumbs(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 2);
    layout->setSpacing(2);
}

/*****************************************************************************
 * @brief NavBreadcrumbs setSegments, rebuilds one button per segment
 * @param[in] segments Segment labels, root segment first
 * @details
 * The old buttons leave the layout and are deleted; each new button joins
 * the row layout, emits crumbClicked() with its own index when clicked, and
 * the strip resizes to the row's size hint so the segments paint and
 * hit-test instead of collapsing.
 *****************************************************************************/
void NavBreadcrumbs::setSegments(const QStringList& segments)
{
    for (QToolButton* button : findChildren<QToolButton*>())
    {
        layout()->removeWidget(button);
        delete button;
    }

    for (int i = 0; i < segments.size(); ++i)
    {
        auto* button = new QToolButton(this);
        button->setText(segments.at(i));
        button->setAutoRaise(true);
        button->setCursor(Qt::PointingHandCursor);
        // The strip sits on the dark canvas: the default palette's
        // near-black text is illegible there, so paint the glyph with
        // the theme's light text colour (ButtonText is the role the
        // style uses for a tool button's label).
        QPalette palette = button->palette();
        palette.setColor(QPalette::ButtonText, Theme::TEXT);
        button->setPalette(palette);
        layout()->addWidget(button);
        // Qt keeps a widget constructed under an already-visible parent
        // hidden until shown; without this, rebuilding while the strip is
        // visible leaves every button hidden and the layout collapses.
        button->show();
        connect(button, &QToolButton::clicked, this,
                [this, i] { emit crumbClicked(i); });
    }
    resize(sizeHint());
    layout()->activate(); // place the buttons inside the new size right away
}
