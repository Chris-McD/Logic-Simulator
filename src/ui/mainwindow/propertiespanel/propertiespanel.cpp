/****************************************************************************
 *
 * @author C. McDonald
 * @file propertiespanel.cpp
 * @date 2026-11-19
 *
 * @details
 * Implementation of the PropertiesPanel declared in propertiespanel.h.
 *
 ****************************************************************************/

#include "ui/mainwindow/propertiespanel/propertiespanel.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

/*****************************************************************************
 * @brief PropertiesPanel constructor, builds the widgets and follows the
 *        scene's selection
 * @param[in] scene Scene whose selection is shown and edited
 * @param[in] parent Parent widget
 *****************************************************************************/
PropertiesPanel::PropertiesPanel(CircuitScene* scene, QWidget* parent)
    : QWidget(parent), scene_(scene)
{
    stack_ = new QStackedWidget(this);

    // ----- Page 0: no single component selected ---------------------------
    empty_text_ = new QLabel;
    empty_text_->setAlignment(Qt::AlignCenter);
    empty_text_->setWordWrap(true);
    empty_text_->setEnabled(false); // greyed out
    stack_->addWidget(empty_text_);

    // ----- Page 1: one component ------------------------------------------
    auto* page = new QWidget;
    auto* page_layout = new QVBoxLayout(page);
    page_layout->setContentsMargins(0, 0, 0, 0);

    form_ = new QFormLayout;
    form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    type_value_ = new QLabel;
    form_->addRow(tr("Type:"), type_value_);

    label_edit_ = new QLineEdit;
    label_edit_->setPlaceholderText(tr("Label"));
    form_->addRow(tr("&Label:"), label_edit_);

    facing_box_ = new QComboBox;
    for (Facing f : {Facing::EAST, Facing::SOUTH, Facing::WEST, Facing::NORTH})
        facing_box_->addItem(facingName(f), static_cast<int>(f));
    form_->addRow(tr("&Facing:"), facing_box_);

    input_spin_ = new QSpinBox;
    input_spin_->setKeyboardTracking(false); // typed values commit once
    form_->addRow(tr("&Inputs:"), input_spin_);

    page_layout->addLayout(form_);

    negate_group_ = new QGroupBox(tr("Negate inputs"));
    negate_grid_ = new QGridLayout(negate_group_);
    page_layout->addWidget(negate_group_);
    page_layout->addStretch(1);

    stack_->addWidget(page);

    auto* outer = new QVBoxLayout(this);
    outer->addWidget(stack_);

    // ----- Edits -----------------------------------------------------------
    connect(label_edit_, &QLineEdit::editingFinished, this,
            &PropertiesPanel::commitLabel);
    connect(facing_box_, &QComboBox::activated, this,
            &PropertiesPanel::commitFacing);
    connect(input_spin_, &QSpinBox::valueChanged, this,
            &PropertiesPanel::commitInputCount);

    // ----- Follow the scene ------------------------------------------------
    followScene();

    refresh();
}

/*****************************************************************************
 * @brief PropertiesPanel setScene rebinds the panel to another scene
 * @param[in] scene Scene whose selection is shown and edited
 * @details
 * The previous scene may already be destroyed — a popped level is gone
 * before the rebind fires — so its subscriptions are dropped through the
 * connection handles, never by dereferencing the scene pointer.
 *****************************************************************************/
void PropertiesPanel::setScene(CircuitScene* scene)
{
    if (scene == scene_)
        return;
    QObject::disconnect(selection_conn_);
    QObject::disconnect(component_conn_);
    QObject::disconnect(undo_conn_);
    scene_ = scene;
    followScene();
    refresh();
}

/*****************************************************************************
 * @brief PropertiesPanel followScene subscribes to the current scene
 *****************************************************************************/
void PropertiesPanel::followScene()
{
    selection_conn_ = connect(scene_, &QGraphicsScene::selectionChanged, this,
                              &PropertiesPanel::scheduleRefresh);
    component_conn_ = connect(scene_, &CircuitScene::componentChanged, this,
                              &PropertiesPanel::scheduleRefresh);
    undo_conn_ = connect(scene_->undoStack(), &QUndoStack::indexChanged, this,
                         &PropertiesPanel::scheduleRefresh);
}

/*****************************************************************************
 * @brief PropertiesPanel focusLabel puts the cursor in the label field
 *****************************************************************************/
void PropertiesPanel::focusLabel()
{
    refresh();
    if (stack_->currentIndex() != 1)
        return;
    label_edit_->setFocus(Qt::OtherFocusReason);
    label_edit_->selectAll();
}

/*****************************************************************************
 * @brief PropertiesPanel scheduleRefresh queues one refresh
 * @details
 * Coalesces the burst of signals one edit causes (selectionChanged,
 * componentChanged, indexChanged) into one refresh, and keeps a checkbox
 * from being rebuilt inside its own toggled() signal.
 *****************************************************************************/
void PropertiesPanel::scheduleRefresh()
{
    if (refresh_queued_)
        return;
    refresh_queued_ = true;
    QTimer::singleShot(0, this, [this] {
        refresh_queued_ = false;
        refresh();
    });
}

/*****************************************************************************
 * @brief PropertiesPanel selectedComponent finds the single selected
 *        component
 * @return The component, or nullptr
 *****************************************************************************/
QtComponent* PropertiesPanel::selectedComponent() const
{
    const QList<QGraphicsItem*> sel = scene_->selectedItems();
    if (sel.size() != 1)
        return nullptr;
    return dynamic_cast<QtComponent*>(sel.first());
}

/*****************************************************************************
 * @brief PropertiesPanel shownIsAlive checks the shown component is still in
 *        the scene
 * @details
 * A component taken out by delete or undo is kept alive by its command, but
 * is no longer in the scene and must not be edited.
 *****************************************************************************/
bool PropertiesPanel::shownIsAlive() const
{
    return shown_ &&
           shown_->scene() == static_cast<const QGraphicsScene*>(scene_);
}

/*****************************************************************************
 * @brief PropertiesPanel refresh re-reads the selected component
 *****************************************************************************/
void PropertiesPanel::refresh()
{
    QtComponent* c = selectedComponent();
    if (!c)
    {
        const int n = int(scene_->selectedItems().size());
        empty_text_->setText(
            n == 0 ? tr("Select a component to see its properties.")
                   : tr("%n items selected.\nSelect one component to edit it.",
                        nullptr, n));
        shown_ = nullptr;
        stack_->setCurrentIndex(0);
        return;
    }

    const bool same = (c == shown_);
    shown_ = c;
    stack_->setCurrentIndex(1);

    // Nothing below is an edit by the user: keep the commit slots quiet.
    const QSignalBlocker b1(label_edit_);
    const QSignalBlocker b2(facing_box_);
    const QSignalBlocker b3(input_spin_);

    type_value_->setText(c->typeName());

    // Don't overwrite what the user is typing because something else
    // (a switch toggle, say) caused a refresh.
    const QString label = QString::fromStdString(c->label());
    if (!(same && label_edit_->hasFocus()) || label_edit_->text() == label)
        label_edit_->setText(label);

    facing_box_->setCurrentIndex(
        facing_box_->findData(static_cast<int>(c->facing())));

    // Inputs: hidden for parts that have none (switches), read-only for
    // parts with a fixed count (NOT, buffers, LEDs).
    const int n = int(c->inputPins().size());
    const int lo = c->minInputs();
    const int hi = c->maxInputs();
    form_->setRowVisible(input_spin_, hi > 0);
    input_spin_->setRange(lo, hi);
    input_spin_->setValue(n);
    input_spin_->setEnabled(lo != hi);
    input_spin_->setToolTip(
        lo == hi ? tr("This component always has %n input(s).", nullptr, lo)
                 : tr("%1 to %2 inputs").arg(lo).arg(hi));

    // Negation: one checkbox per input.
    const bool can_negate = c->canNegateInputs() && n > 0;
    negate_group_->setVisible(can_negate);
    if (can_negate)
    {
        rebuildNegateBoxes(n);
        for (int i = 0; i < n; ++i)
        {
            const QSignalBlocker b(negate_boxes_[i]);
            negate_boxes_[i]->setChecked(c->isInputNegated(i));
        }
    }
}

/*****************************************************************************
 * @brief PropertiesPanel rebuildNegateBoxes makes one checkbox per input
 * @param[in] n Number of inputs
 * @details
 * Existing boxes are kept and only the difference is added or removed, so
 * a box keeps focus across a refresh. Laid out in two columns.
 *****************************************************************************/
void PropertiesPanel::rebuildNegateBoxes(int n)
{
    while (negate_boxes_.size() > n)
        delete negate_boxes_.takeLast();

    while (negate_boxes_.size() < n)
    {
        const int i = int(negate_boxes_.size());
        auto* box = new QCheckBox(tr("Input %1").arg(i + 1));
        box->setToolTip(
            tr("Invert input %1 before the gate sees it").arg(i + 1));
        connect(box, &QCheckBox::toggled, this,
                [this, i](bool on) { commitNegated(i, on); });
        negate_grid_->addWidget(box, i / 2, i % 2);
        negate_boxes_ << box;
    }
}

// ===========================================================================
// Edits
// ===========================================================================

/*****************************************************************************
 * @brief PropertiesPanel commitLabel renames the component (undoable)
 * @details
 * Runs when editing finishes (Enter or focus leaves), not on every
 * keystroke, so a rename is one undo step. An empty label is refused.
 *****************************************************************************/
void PropertiesPanel::commitLabel()
{
    if (!shownIsAlive())
        return;
    const QString text = label_edit_->text();
    if (text.isEmpty())
    {
        const QSignalBlocker b(label_edit_);
        label_edit_->setText(QString::fromStdString(shown_->label()));
        return;
    }
    scene_->renameLabel(shown_, text);
}

/*****************************************************************************
 * @brief PropertiesPanel commitFacing turns the component (undoable)
 * @param[in] comboIndex Index chosen in the facing combo box
 *****************************************************************************/
void PropertiesPanel::commitFacing(int combo_index)
{
    if (!shownIsAlive())
        return;
    const auto f =
        static_cast<Facing>(facing_box_->itemData(combo_index).toInt());
    scene_->setFacing(shown_, f);
}

/*****************************************************************************
 * @brief PropertiesPanel commitInputCount changes the input count (undoable)
 * @param[in] n New input count
 *****************************************************************************/
void PropertiesPanel::commitInputCount(int n)
{
    if (!shownIsAlive())
        return;
    scene_->setInputCount(shown_, n);
}

/*****************************************************************************
 * @brief PropertiesPanel commitNegated negates one input (undoable)
 * @param[in] index Input index
 * @param[in] negated true to invert the input
 *****************************************************************************/
void PropertiesPanel::commitNegated(int index, bool negated)
{
    if (!shownIsAlive())
        return;
    scene_->setInputNegated(shown_, index, negated);
}
