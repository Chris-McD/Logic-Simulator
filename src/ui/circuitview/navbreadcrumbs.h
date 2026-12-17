/****************************************************************************
 *
 * @file navbreadcrumbs.h
 * @author Ninjune
 * @date 2026-12-16
 *
 * @details
 * Declares the drill-down breadcrumb trail: a strip of clickable segment
 * buttons (root segment first) pinned to the circuit view's top-left
 * corner, hidden while the root scene shows.
 *
 ****************************************************************************/
#pragma once

#include <QStringList>
#include <QWidget>

/*****************************************************************************
 * @brief The breadcrumb trail above the canvas
 * @details
 * One flat button per path segment, root segment first. Clicking a segment
 * emits crumbClicked() with its index, asking the view to close every
 * level above it. The view owns the visibility: the trail hides while the
 * root scene shows.
 *****************************************************************************/
class NavBreadcrumbs : public QWidget
{
    Q_OBJECT
public:
    explicit NavBreadcrumbs(QWidget* parent = nullptr);

    /*************************************************************************
     * @brief Rebuilds the segment buttons for the navigation path
     * @param[in] segments Segment labels, root segment first
     *************************************************************************/
    void setSegments(const QStringList& segments);

Q_SIGNALS:
    /*************************************************************************
     * @brief A segment was clicked
     * @param[in] index Index of the clicked segment (0 = root)
     *************************************************************************/
    void crumbClicked(int index);
};