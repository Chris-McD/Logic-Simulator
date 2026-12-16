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
#include <QToolButton>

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
 * The old buttons are deleted; each new button emits crumbClicked() with
 * its own index when clicked.
 *****************************************************************************/
void NavBreadcrumbs::setSegments(const QStringList& segments)
{
    qDeleteAll(findChildren<QToolButton*>());

    for (int i = 0; i < segments.size(); ++i)
    {
        auto* button = new QToolButton(this);
        button->setText(segments.at(i));
        button->setAutoRaise(true);
        button->setCursor(Qt::PointingHandCursor);
        connect(button, &QToolButton::clicked, this,
                [this, i] { emit crumbClicked(i); });
    }
}