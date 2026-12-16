/****************************************************************************
 *
 * @file componentlibrary.cpp
 * @date 2026-11-19
 *
 * @details
 * Implementation of the ComponentLibrary declared in componentlibrary.h.
 *
 ****************************************************************************/

#include "ui/mainwindow/componentlibrary/componentlibrary.h"
#include <QContextMenuEvent>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QStyle>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{

constexpr int KIND_ROLE = Qt::UserRole;         // BasicComponents value, as int
constexpr int SUB_NAME_ROLE = Qt::UserRole + 1; // subcircuit name, as string

/*****************************************************************************
 * @brief The tree: drags carry the component kind or subcircuit name,
 *        Enter places it, right-click opens the entry's menu
 *****************************************************************************/
class LibraryTree : public QTreeWidget
{
public:
    std::function<void(QTreeWidgetItem*)> activate;
    std::function<std::unique_ptr<QMenu>(QTreeWidgetItem*)> build_menu;
protected:
    [[nodiscard]] QStringList mimeTypes() const override
    {
        return {QString::fromLatin1(ComponentLibrary::MIME_TYPE),
                QString::fromLatin1(ComponentLibrary::SUBCIRCUIT_MIME_TYPE)};
    }

    [[nodiscard]] QMimeData* mimeData(
        const QList<QTreeWidgetItem*>& items) const override
    {
        if (items.isEmpty())
            return nullptr; // folders don't drag
        const QTreeWidgetItem* item = items.first();
        const QVariant name = item->data(0, SUB_NAME_ROLE);
        if (name.isValid())
        {
            auto* mime = new QMimeData;
            mime->setData(ComponentLibrary::SUBCIRCUIT_MIME_TYPE,
                          name.toString().toUtf8());
            return mime;
        }
        if (!item->data(0, KIND_ROLE).isValid())
            return nullptr;
        auto* mime = new QMimeData;
        mime->setData(ComponentLibrary::MIME_TYPE,
                      QByteArray::number(item->data(0, KIND_ROLE).toInt()));
        return mime;
    }

    void keyPressEvent(QKeyEvent* e) override
    {
        if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) &&
            currentItem() && activate)
        {
            activate(currentItem());
            return;
        }
        QTreeWidget::keyPressEvent(e);
    }

    void contextMenuEvent(QContextMenuEvent* e) override
    {
        QTreeWidgetItem* item = itemAt(e->pos());
        if (item && build_menu)
        {
            std::unique_ptr<QMenu> menu = build_menu(item);
            if (menu)
            {
                menu->exec(e->globalPos());
                e->accept();
                return;
            }
        }
        QTreeWidget::contextMenuEvent(e);
    }
};

} // namespace

/*****************************************************************************
 * @brief ComponentLibrary constructor, builds the folders
 * @param[in] makeIcon Returns the icon for a kind
 * @param[in] parent Parent widget
 *****************************************************************************/
ComponentLibrary::ComponentLibrary(IconMaker make_icon, QWidget* parent)
    : QWidget(parent), make_icon_(std::move(make_icon))
{
    filter_ = new QLineEdit;
    filter_->setPlaceholderText(tr("Filter components"));
    filter_->setClearButtonEnabled(true);

    auto* t = new LibraryTree;
    tree_ = t;
    tree_->setHeaderHidden(true);
    tree_->setIconSize(QSize(36, 24));
    tree_->setRootIsDecorated(true);
    tree_->setAnimated(true);
    tree_->setDragEnabled(true);
    tree_->setDragDropMode(QAbstractItemView::DragOnly);
    tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    tree_->setUniformRowHeights(true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);
    layout->addWidget(filter_);
    layout->addWidget(tree_);

    // ----- Folders ---------------------------------------------------------
    QTreeWidgetItem* io = addFolder(tr("Input/Output"));
    addComponent(io, tr("Input (switch)"), BasicComponents::SWITCH,
                 tr("Click to toggle between 0 and 1"));
    addComponent(io, tr("Output (LED)"), BasicComponents::LED,
                 tr("Shows the value of its input"));

    QTreeWidgetItem* gates = addFolder(tr("Gates"));
    addComponent(gates, tr("NOT"), BasicComponents::NOT, tr("Inverter"));
    addComponent(gates, tr("Buffer"), BasicComponents::BUFFER,
                 tr("Passes its input through"));
    addComponent(gates, tr("AND"), BasicComponents::AND,
                 tr("1 when every input is 1"));
    addComponent(gates, tr("OR"), BasicComponents::OR,
                 tr("1 when any input is 1"));
    addComponent(gates, tr("NAND"), BasicComponents::NAND, tr("Inverted AND"));
    addComponent(gates, tr("NOR"), BasicComponents::NOR, tr("Inverted OR"));
    addComponent(gates, tr("XOR"), BasicComponents::XOR,
                 tr("1 when an odd number of inputs are 1"));
    addComponent(gates, tr("XNOR"), BasicComponents::XNOR, tr("Inverted XOR"));
    addComponent(gates, tr("Even parity"), BasicComponents::EVEN_PARITY,
                 tr("1 when an even number of inputs are 1"));
    addComponent(gates, tr("Odd parity"), BasicComponents::ODD_PARITY,
                 tr("1 when an odd number of inputs are 1"));

    // Filled by setSubcircuits(); hidden while there are no subcircuits.
    circuits_folder_ = addFolder(tr("Circuits"));
    circuits_folder_->setHidden(true);

    // ----- Signals ---------------------------------------------------------
    t->activate = [this](QTreeWidgetItem* item) {
        const QVariant name = item->data(0, SUB_NAME_ROLE);
        if (name.isValid())
            emit subcircuitPlaceRequested(name.toString());
        else if (const QVariant k = item->data(0, KIND_ROLE); k.isValid())
            emit placeRequested(static_cast<BasicComponents>(k.toInt()));
        else
            item->setExpanded(!item->isExpanded()); // Enter on a folder
    };
    t->build_menu = [this](QTreeWidgetItem* item) {
        return buildItemMenu(item);
    };
    connect(tree_, &QTreeWidget::itemActivated, this,
            [t](QTreeWidgetItem* item, int) { t->activate(item); });
    connect(filter_, &QLineEdit::textChanged, this,
            &ComponentLibrary::applyFilter);
}

/*****************************************************************************
 * @brief ComponentLibrary decodeKind reads a kind from drag data
 *****************************************************************************/
bool ComponentLibrary::decodeKind(const QByteArray& data, BasicComponents* kind)
{
    bool ok = false;
    const int k = data.toInt(&ok);
    if (!ok || k < static_cast<int>(BasicComponents::LED) ||
        k > static_cast<int>(BasicComponents::ODD_PARITY))
        return false;
    *kind = static_cast<BasicComponents>(k);
    return true;
}

QString ComponentLibrary::decodeSubcircuitName(const QByteArray& data)
{
    return QString::fromUtf8(data);
}

/*****************************************************************************
 * @brief ComponentLibrary setSubcircuits replaces the listed subcircuits
 *****************************************************************************/
void ComponentLibrary::setSubcircuits(const QStringList& names)
{
    qDeleteAll(circuits_folder_->takeChildren());
    for (const QString& name : names)
        addSubcircuit(name);
    circuits_folder_->setHidden(names.isEmpty());
    if (!filter_->text().isEmpty())
        applyFilter(filter_->text()); // keep the view consistent
}

/*****************************************************************************
 * @brief ComponentLibrary buildItemMenu builds the menu for a tree entry
 * @param[in] item Item found under the cursor
 * @return Menu with Rename / Delete / Edit definition for a subcircuit
 *         entry, nullptr for anything else
 *****************************************************************************/
std::unique_ptr<QMenu> ComponentLibrary::buildItemMenu(QTreeWidgetItem* item)
{
    const QVariant name = item->data(0, SUB_NAME_ROLE);
    if (!name.isValid())
        return nullptr; // only Circuits entries are managed here
    const QString sub = name.toString();

    auto menu = std::make_unique<QMenu>(this);
    connect(menu->addAction(tr("Rename")), &QAction::triggered, this,
            [this, sub] { renameFromMenu(sub); });
    connect(menu->addAction(tr("Delete")), &QAction::triggered, this,
            [this, sub] { deleteFromMenu(sub); });
    connect(menu->addAction(tr("Edit definition")), &QAction::triggered, this,
            [this, sub] { emit subcircuitEditDefRequested(sub); });
    return menu;
}

/*****************************************************************************
 * @brief ComponentLibrary renameFromMenu prompts for a new name (the same
 *        mechanism as the canvas Rename), then announces the request
 * @param[in] name The subcircuit's current name
 *****************************************************************************/
void ComponentLibrary::renameFromMenu(const QString& name)
{
    bool ok = false;
    const QString text =
        QInputDialog::getText(this, tr("Rename Subcircuit"), tr("New name:"),
                              QLineEdit::Normal, name, &ok);
    if (ok && !text.isEmpty() && text != name)
        emit subcircuitRenameRequested(name, text);
}

/*****************************************************************************
 * @brief ComponentLibrary deleteFromMenu confirms the deletion (existing
 *        instances are unaffected), then announces the request
 * @param[in] name The subcircuit's name
 *****************************************************************************/
void ComponentLibrary::deleteFromMenu(const QString& name)
{
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, tr("Delete Subcircuit"),
        tr("Delete \"%1\"? Existing instances are unaffected.").arg(name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer == QMessageBox::Yes)
        emit subcircuitDeleteRequested(name);
}

/*****************************************************************************
 * @brief ComponentLibrary addSubcircuit adds a subcircuit entry to the
 *        Circuits folder
 *****************************************************************************/
void ComponentLibrary::addSubcircuit(const QString& name)
{
    auto* item = new QTreeWidgetItem(circuits_folder_, {name});
    item->setData(0, SUB_NAME_ROLE, name);
    item->setIcon(0, style()->standardIcon(QStyle::SP_FileIcon));
    item->setToolTip(
        0, tr("%1\nDouble-click to add, or drag onto the canvas").arg(name));
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable |
                   Qt::ItemIsDragEnabled);
}

/*****************************************************************************
 * @brief ComponentLibrary addFolder adds an expanded folder
 *****************************************************************************/
QTreeWidgetItem* ComponentLibrary::addFolder(const QString& name)
{
    auto* item = new QTreeWidgetItem(tree_, {name});
    item->setIcon(0, style()->standardIcon(QStyle::SP_DirIcon));
    item->setFlags(Qt::ItemIsEnabled); // not selectable, not draggable
    QFont f = item->font(0);
    f.setBold(true);
    item->setFont(0, f);
    item->setExpanded(true);
    return item;
}

/*****************************************************************************
 * @brief ComponentLibrary addComponent adds a component to a folder
 *****************************************************************************/
void ComponentLibrary::addComponent(QTreeWidgetItem* folder,
                                    const QString& name, BasicComponents kind,
                                    const QString& tip)
{
    auto* item = new QTreeWidgetItem(folder, {name});
    item->setData(0, KIND_ROLE, static_cast<int>(kind));
    item->setIcon(0, make_icon_(kind));
    item->setToolTip(
        0, tr("%1\nDouble-click to add, or drag onto the canvas").arg(tip));
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable |
                   Qt::ItemIsDragEnabled);
}

/*****************************************************************************
 * @brief ComponentLibrary applyFilter shows only components whose name
 *        contains the text; folders with no match are hidden
 *****************************************************************************/
void ComponentLibrary::applyFilter(const QString& text)
{
    for (int f = 0; f < tree_->topLevelItemCount(); ++f)
    {
        QTreeWidgetItem* folder = tree_->topLevelItem(f);
        bool any = false;
        for (int i = 0; i < folder->childCount(); ++i)
        {
            QTreeWidgetItem* item = folder->child(i);
            const bool match =
                item->text(0).contains(text, Qt::CaseInsensitive);
            item->setHidden(!match);
            any |= match;
        }
        folder->setHidden(!any);
        if (any && !text.isEmpty())
            folder->setExpanded(true);
    }
}
