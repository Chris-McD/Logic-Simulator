/****************************************************************************
 *
 * @file componentlibrary.h
 * @date 2026-11-19
 *
 * @details
 * Defines the ComponentLibrary class of the GUI.
 * A Logisim-style tree of every component that can be placed, grouped in
 * folders (Input/Output, Gates). Double-click or Enter places a component
 * in the middle of the view; dragging one onto the canvas places it where
 * it is dropped.
 *
 ****************************************************************************/
// File: componentlibrary.h
#pragma once
#include <QIcon>
#include <QWidget>
#include <functional>

#include "../../utils.h"

QT_BEGIN_NAMESPACE
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;
QT_END_NAMESPACE

/*****************************************************************************
 * @brief ComponentLibrary Class. Tree of placeable components.
 * @details
 * Put it in a QDockWidget. The library does not create components: it
 * emits placeRequested() for double-click/Enter, and a drag carries the
 * kind as ComponentLibrary::MimeType for CircuitView to drop. MainWindow
 * makes the component in both cases, so naming (A, B, ... / Q0, Q1, ...)
 * stays in one place.
 *****************************************************************************/
class ComponentLibrary : public QWidget
{
    Q_OBJECT
public:
    /// MIME type of a component dragged from the library; data is the
    /// BasicComponents value as a decimal string
    static constexpr const char *MimeType = "application/x-logicsim-component";

    /// Makes the icon shown for a kind
    using IconMaker = std::function<QIcon(BasicComponents)>;

    /*************************************************************************
     * @brief ComponentLibrary constructor, builds the folders
     * @param[in] makeIcon Returns the icon for a kind
     * @param[in] parent Parent widget
     *************************************************************************/
    explicit ComponentLibrary(IconMaker makeIcon, QWidget *parent = nullptr);

    /*************************************************************************
     * @brief Reads the kind out of a drag's MIME data
     * @param[in] data The MIME data's bytes for MimeType
     * @param[out] kind The kind, if valid
     * @return false if the data is not a known kind
     *************************************************************************/
    static bool decodeKind(const QByteArray &data, BasicComponents *kind);

signals:
    /*************************************************************************
     * @brief The user double-clicked a component or pressed Enter on it
     *************************************************************************/
    void placeRequested(BasicComponents kind);

private:
    /*************************************************************************
     * @brief Adds a folder (expanded) to the tree
     *************************************************************************/
    QTreeWidgetItem *addFolder(const QString &name);

    /*************************************************************************
     * @brief Adds a component to a folder
     *************************************************************************/
    void addComponent(QTreeWidgetItem *folder, const QString &name,
                      BasicComponents kind, const QString &tip);

    /*************************************************************************
     * @brief Hides components (and empty folders) not matching the filter
     *************************************************************************/
    void applyFilter(const QString &text);

    IconMaker makeIcon;
    QLineEdit *filter;
    QTreeWidget *tree;
};
