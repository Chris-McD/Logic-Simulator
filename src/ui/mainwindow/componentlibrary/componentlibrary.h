/****************************************************************************
 *
 * @file componentlibrary.h
 * @date 2026-11-19
 *
 * @details
 * Defines the ComponentLibrary class of the GUI.
 * A Logisim-style tree of every component that can be placed, grouped in
 * folders (Input/Output, Gates, Circuits). Double-click or Enter places a
 * component in the middle of the view; dragging one onto the canvas places
 * it where it is dropped.
 *
 ****************************************************************************/

#pragma once
#include <QIcon>
#include <QWidget>
#include <functional>
#include <memory>
#include "core/utils.h"

QT_BEGIN_NAMESPACE
class QLineEdit;
class QMenu;
class QTreeWidget;
class QTreeWidgetItem;
QT_END_NAMESPACE

/*****************************************************************************
 * @brief ComponentLibrary Class. Tree of placeable components.
 * @details
 * Put it in a QDockWidget. The library does not create components: it
 * emits placeRequested() for double-click/Enter, and a drag carries the
 * kind as ComponentLibrary::MIME_TYPE for CircuitView to drop. MainWindow
 * makes the component in both cases, so naming (A, B, ... / Q0, Q1, ...)
 * stays in one place. The Circuits folder lists the project's subcircuits
 * (setSubcircuits()); activating one emits subcircuitPlaceRequested() and
 * dragging one carries its name as ComponentLibrary::SUBCIRCUIT_MIME_TYPE.
 * Right-clicking a Circuits entry offers Rename, Delete and Edit definition,
 * announced by subcircuitRenameRequested(), subcircuitDeleteRequested() and
 * subcircuitEditDefRequested().
 *****************************************************************************/
class ComponentLibrary : public QWidget
{
    Q_OBJECT
public:
    /// MIME type of a component dragged from the library; data is the
    /// BasicComponents value as a decimal string
    static constexpr const char* MIME_TYPE = "application/x-logicsim-component";

    /// MIME type of a subcircuit dragged from the library; data is the
    /// subcircuit's name as UTF-8
    static constexpr const char* SUBCIRCUIT_MIME_TYPE =
        "application/x-logicsim-subcircuit";

    /// Makes the icon shown for a kind
    using IconMaker = std::function<QIcon(BasicComponents)>;

    /*************************************************************************
     * @brief ComponentLibrary constructor, builds the folders
     * @param[in] makeIcon Returns the icon for a kind
     * @param[in] parent Parent widget
     *************************************************************************/
    explicit ComponentLibrary(IconMaker make_icon, QWidget* parent = nullptr);

    /*************************************************************************
     * @brief Replaces the listed subcircuits with @p names
     * @param[in] names The subcircuit names to list, in order
     * @details Refills the Circuits folder of the tree. Called whenever the
     *          project's subcircuit library changes (created, loaded,
     *          adopted, or cleared); an empty list empties the folder.
     *************************************************************************/
    void setSubcircuits(const QStringList& names);

    /*************************************************************************
     * @brief Reads the kind out of a drag's MIME data
     * @param[in] data The MIME data's bytes for MimeType
     * @param[out] kind The kind, if valid
     * @return false if the data is not a known kind
     *************************************************************************/
    static bool decodeKind(const QByteArray& data, BasicComponents* kind);

    /*************************************************************************
     * @brief Reads a subcircuit's name out of a drag's MIME data
     * @param[in] data The MIME data's bytes for SUBCIRCUIT_MIME_TYPE
     * @return The decoded name (UTF-8)
     *************************************************************************/
    [[nodiscard]] static QString decodeSubcircuitName(const QByteArray& data);

signals:
    /*************************************************************************
     * @brief The user double-clicked a component or pressed Enter on it
     *************************************************************************/
    void placeRequested(BasicComponents kind);

    /*************************************************************************
     * @brief The user double-clicked a subcircuit or pressed Enter on it
     * @param[in] name The subcircuit's name
     *************************************************************************/
    void subcircuitPlaceRequested(const QString& name);

    /*************************************************************************
     * @brief The user renamed a subcircuit through the entry's context menu
     * @param[in] from The entry's previous name
     * @param[in] to The name typed into the rename prompt
     *************************************************************************/
    void subcircuitRenameRequested(const QString& from, const QString& to);

    /*************************************************************************
     * @brief The user confirmed deleting a subcircuit through the entry's
     *        context menu
     * @param[in] name The subcircuit's name
     *************************************************************************/
    void subcircuitDeleteRequested(const QString& name);

    /*************************************************************************
     * @brief The user chose Edit definition on a subcircuit entry
     * @param[in] name The subcircuit's name
     *************************************************************************/
    void subcircuitEditDefRequested(const QString& name);
protected:
    /*************************************************************************
     * @brief Builds the context menu for a tree entry
     * @param[in] item The entry the user right-clicked
     * @return Menu with Rename / Delete / Edit definition for a subcircuit
     *         entry, nullptr for anything else
     *************************************************************************/
    std::unique_ptr<QMenu> buildItemMenu(QTreeWidgetItem* item);
private:
    /*************************************************************************
     * @brief Adds a folder (expanded) to the tree
     *************************************************************************/
    QTreeWidgetItem* addFolder(const QString& name);

    /*************************************************************************
     * @brief Adds a component to a folder
     *************************************************************************/
    void addComponent(QTreeWidgetItem* folder, const QString& name,
                      BasicComponents kind, const QString& tip);

    /*************************************************************************
     * @brief Adds a subcircuit entry to the Circuits folder
     *************************************************************************/
    void addSubcircuit(const QString& name);

    /*************************************************************************
     * @brief Prompts for a new name, then announces the rename request
     * @param[in] name The subcircuit's current name
     *************************************************************************/
    void renameFromMenu(const QString& name);

    /*************************************************************************
     * @brief Confirms the deletion, then announces the delete request
     * @param[in] name The subcircuit's name
     *************************************************************************/
    void deleteFromMenu(const QString& name);

    /*************************************************************************
     * @brief Hides components (and empty folders) not matching the filter
     *************************************************************************/
    void applyFilter(const QString& text);

    IconMaker make_icon_;
    QLineEdit* filter_;
    QTreeWidget* tree_;
    QTreeWidgetItem* circuits_folder_ = nullptr; ///< Lists the subcircuits
};
