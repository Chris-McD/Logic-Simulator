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
// File: propertiespanel.cpp
#include "propertiespanel.h"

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
PropertiesPanel::PropertiesPanel(CircuitScene *scene, QWidget *parent)
    : QWidget(parent), scene(scene)
{
    stack = new QStackedWidget(this);

    // ----- Page 0: no single component selected ---------------------------
    emptyText = new QLabel;
    emptyText->setAlignment(Qt::AlignCenter);
    emptyText->setWordWrap(true);
    emptyText->setEnabled(false); // greyed out
    stack->addWidget(emptyText);

    // ----- Page 1: one component ------------------------------------------
    auto *page = new QWidget;
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);

    form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    typeValue = new QLabel;
    form->addRow(tr("Type:"), typeValue);

    labelEdit = new QLineEdit;
    labelEdit->setPlaceholderText(tr("Label"));
    form->addRow(tr("&Label:"), labelEdit);

    facingBox = new QComboBox;
    for (Facing f : {Facing::East, Facing::South, Facing::West, Facing::North})
        facingBox->addItem(facingName(f), static_cast<int>(f));
    form->addRow(tr("&Facing:"), facingBox);

    inputSpin = new QSpinBox;
    inputSpin->setKeyboardTracking(false); // typed values commit once
    form->addRow(tr("&Inputs:"), inputSpin);

    pageLayout->addLayout(form);

    negateGroup = new QGroupBox(tr("Negate inputs"));
    negateGrid = new QGridLayout(negateGroup);
    pageLayout->addWidget(negateGroup);
    pageLayout->addStretch(1);

    stack->addWidget(page);

    auto *outer = new QVBoxLayout(this);
    outer->addWidget(stack);

    // ----- Edits -----------------------------------------------------------
    connect(labelEdit, &QLineEdit::editingFinished,
            this, &PropertiesPanel::commitLabel);
    connect(facingBox, &QComboBox::activated,
            this, &PropertiesPanel::commitFacing);
    connect(inputSpin, &QSpinBox::valueChanged,
            this, &PropertiesPanel::commitInputCount);

    // ----- Follow the scene ------------------------------------------------
    connect(scene, &QGraphicsScene::selectionChanged,
            this, &PropertiesPanel::scheduleRefresh);
    connect(scene, &CircuitScene::componentChanged,
            this, &PropertiesPanel::scheduleRefresh);
    connect(scene->undoStack(), &QUndoStack::indexChanged,
            this, &PropertiesPanel::scheduleRefresh);

    refresh();
}

/*****************************************************************************
 * @brief PropertiesPanel focusLabel puts the cursor in the label field
 *****************************************************************************/
void PropertiesPanel::focusLabel()
{
    refresh();
    if (stack->currentIndex() != 1)
        return;
    labelEdit->setFocus(Qt::OtherFocusReason);
    labelEdit->selectAll();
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
    if (refreshQueued)
        return;
    refreshQueued = true;
    QTimer::singleShot(0, this, [this] {
        refreshQueued = false;
        refresh();
    });
}

/*****************************************************************************
 * @brief PropertiesPanel selectedComponent finds the single selected
 *        component
 * @return The component, or nullptr
 *****************************************************************************/
QtComponent *PropertiesPanel::selectedComponent() const
{
    const QList<QGraphicsItem *> sel = scene->selectedItems();
    if (sel.size() != 1)
        return nullptr;
    return qgraphicsitem_cast<QtComponent *>(sel.first());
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
    return shown && shown->scene() == static_cast<const QGraphicsScene *>(scene);
}

/*****************************************************************************
 * @brief PropertiesPanel refresh re-reads the selected component
 *****************************************************************************/
void PropertiesPanel::refresh()
{
    QtComponent *c = selectedComponent();
    if (!c)
    {
        const int n = int(scene->selectedItems().size());
        emptyText->setText(n == 0
            ? tr("Select a component to see its properties.")
            : tr("%n items selected.\nSelect one component to edit it.",
                 nullptr, n));
        shown = nullptr;
        stack->setCurrentIndex(0);
        return;
    }

    const bool same = (c == shown);
    shown = c;
    stack->setCurrentIndex(1);

    // Nothing below is an edit by the user: keep the commit slots quiet.
    const QSignalBlocker b1(labelEdit);
    const QSignalBlocker b2(facingBox);
    const QSignalBlocker b3(inputSpin);

    typeValue->setText(c->typeName());

    // Don't overwrite what the user is typing because something else
    // (a switch toggle, say) caused a refresh.
    const QString label = QString::fromStdString(c->label());
    if (!(same && labelEdit->hasFocus()) || labelEdit->text() == label)
        labelEdit->setText(label);

    facingBox->setCurrentIndex(facingBox->findData(static_cast<int>(c->facing())));

    // Inputs: hidden for parts that have none (switches), read-only for
    // parts with a fixed count (NOT, buffers, LEDs).
    const int n = int(c->inputPins().size());
    const int lo = c->minInputs();
    const int hi = c->maxInputs();
    form->setRowVisible(inputSpin, hi > 0);
    inputSpin->setRange(lo, hi);
    inputSpin->setValue(n);
    inputSpin->setEnabled(lo != hi);
    inputSpin->setToolTip(lo == hi
        ? tr("This component always has %n input(s).", nullptr, lo)
        : tr("%1 to %2 inputs").arg(lo).arg(hi));

    // Negation: one checkbox per input.
    const bool canNegate = c->canNegateInputs() && n > 0;
    negateGroup->setVisible(canNegate);
    if (canNegate)
    {
        rebuildNegateBoxes(n);
        for (int i = 0; i < n; ++i)
        {
            const QSignalBlocker b(negateBoxes[i]);
            negateBoxes[i]->setChecked(c->isInputNegated(i));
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
    while (negateBoxes.size() > n)
        delete negateBoxes.takeLast();

    while (negateBoxes.size() < n)
    {
        const int i = int(negateBoxes.size());
        auto *box = new QCheckBox(tr("Input %1").arg(i + 1));
        box->setToolTip(tr("Invert input %1 before the gate sees it")
                            .arg(i + 1));
        connect(box, &QCheckBox::toggled, this,
                [this, i](bool on) { commitNegated(i, on); });
        negateGrid->addWidget(box, i / 2, i % 2);
        negateBoxes << box;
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
    const QString text = labelEdit->text();
    if (text.isEmpty())
    {
        const QSignalBlocker b(labelEdit);
        labelEdit->setText(QString::fromStdString(shown->label()));
        return;
    }
    scene->renameLabel(shown, text);
}

/*****************************************************************************
 * @brief PropertiesPanel commitFacing turns the component (undoable)
 * @param[in] comboIndex Index chosen in the facing combo box
 *****************************************************************************/
void PropertiesPanel::commitFacing(int comboIndex)
{
    if (!shownIsAlive())
        return;
    const auto f = static_cast<Facing>(facingBox->itemData(comboIndex).toInt());
    scene->setFacing(shown, f);
}

/*****************************************************************************
 * @brief PropertiesPanel commitInputCount changes the input count (undoable)
 * @param[in] n New input count
 *****************************************************************************/
void PropertiesPanel::commitInputCount(int n)
{
    if (!shownIsAlive())
        return;
    scene->setInputCount(shown, n);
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
    scene->setInputNegated(shown, index, negated);
}
