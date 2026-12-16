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
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMimeData>
#include <QStyle>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{

constexpr int KIND_ROLE = Qt::UserRole; // BasicComponents value, as int

/*****************************************************************************
 * @brief The tree: drags carry the component kind, Enter places it
 *****************************************************************************/
class LibraryTree : public QTreeWidget
{
public:
    std::function<void(QTreeWidgetItem*)> activate;
protected:
    [[nodiscard]] QStringList mimeTypes() const override
    {
        return {QString::fromLatin1(ComponentLibrary::MIME_TYPE)};
    }

    [[nodiscard]] QMimeData* mimeData(
        const QList<QTreeWidgetItem*>& items) const override
    {
        if (items.isEmpty() || !items.first()->data(0, KIND_ROLE).isValid())
            return nullptr; // folders don't drag
        auto* mime = new QMimeData;
        mime->setData(
            ComponentLibrary::MIME_TYPE,
            QByteArray::number(items.first()->data(0, KIND_ROLE).toInt()));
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

    // ----- Signals ---------------------------------------------------------
    t->activate = [this](QTreeWidgetItem* item) {
        const QVariant k = item->data(0, KIND_ROLE);
        if (k.isValid())
            emit placeRequested(static_cast<BasicComponents>(k.toInt()));
        else
            item->setExpanded(!item->isExpanded()); // Enter on a folder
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
