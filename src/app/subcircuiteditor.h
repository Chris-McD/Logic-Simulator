/****************************************************************************
 *
 * @file subcircuiteditor.h
 * @date 2026-11-25
 *
 * @details
 * Defines a compact modal editor for one subcircuit instance. The dialog owns
 * a private copy of the definition: changing a gate kind never reaches the
 * library entry or any other instance until the caller accepts the result.
 *
 ****************************************************************************/
// File: subcircuiteditor.h
#pragma once

// subcircuit.h uses `slots` as a variable name; Qt defines it as a macro.
#ifdef slots
#undef slots
#endif
#include "../subcircuit.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QString>
#include <QVBoxLayout>
#include <cstddef>
#include <vector>

/*****************************************************************************
 * @brief SubcircuitEditor Class. Modal editor for one instance's gates.
 * @details
 * Built from plain widgets (no nested QGraphicsScene). Each internal
 * SubComponent gets a combo box listing the gate kinds it can be changed to.
 * definition() reports the edited copy; the original definition is untouched.
 *****************************************************************************/
class SubcircuitEditor : public QDialog
{
public:
    /*************************************************************************
     * @brief Builds the dialog from a copy of an instance's definition
     * @param[in] def Definition to edit (copied, never shared)
     * @param[in] parent Optional parent widget
     *************************************************************************/
    explicit SubcircuitEditor(const SubcircuitDef& def,
                              QWidget* parent = nullptr)
        : QDialog(parent), p_def_(def)
    {
        setWindowTitle(QStringLiteral("Edit Subcircuit"));
        auto* layout = new QVBoxLayout(this);
        layout->addWidget(new QLabel(
            QString::fromStdString(def.name), this));

        for (std::size_t i = 0; i < p_def_.components.size(); ++i)
        {
            const SubComponent& comp = p_def_.components[i];
            auto* row = new QHBoxLayout();
            row->addWidget(new QLabel(
                QString::fromStdString(comp.label), this));
            auto* box = new QComboBox(this);
            for (BasicComponents kind : gateKinds())
            {
                box->addItem(gateKindName(kind));
                if (kind == comp.kind)
                    box->setCurrentIndex(box->count() - 1);
            }
            row->addWidget(box);
            layout->addLayout(row);
            p_kindBoxes_.push_back(box);
        }

        auto* buttons = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted,
                this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected,
                this, &QDialog::reject);
        layout->addWidget(buttons);
    }

    ~SubcircuitEditor() override = default;

    /*************************************************************************
     * @brief Returns the definition with every selected gate kind applied
     * @return An independent copy of the edited definition
     *************************************************************************/
    [[nodiscard]] SubcircuitDef definition() const
    {
        SubcircuitDef edited = p_def_;
        for (std::size_t i = 0; i < p_kindBoxes_.size() &&
                               i < edited.components.size(); ++i)
            edited.components[i].kind = gateKinds().at(
                static_cast<std::size_t>(p_kindBoxes_[i]->currentIndex()));
        return edited;
    }

private:
    /*************************************************************************
     * @brief Gate kinds offered by every combo box, in display order
     *************************************************************************/
    static const std::vector<BasicComponents>& gateKinds()
    {
        static const std::vector<BasicComponents> kinds {
            BasicComponents::NOT,
            BasicComponents::BUFFER,
            BasicComponents::AND,
            BasicComponents::NAND,
            BasicComponents::OR,
            BasicComponents::NOR,
            BasicComponents::XOR,
            BasicComponents::XNOR,
            BasicComponents::CONTROLLED_BUFFER,
            BasicComponents::CONTROLLED_INVERTER,
            BasicComponents::EVEN_PARITY,
            BasicComponents::ODD_PARITY
        };
        return kinds;
    }

    /*************************************************************************
     * @brief Human readable label for a gate kind
     *************************************************************************/
    static QString gateKindName(BasicComponents kind)
    {
        switch (kind)
        {
        case BasicComponents::NOT:
            return QStringLiteral("NOT");
        case BasicComponents::BUFFER:
            return QStringLiteral("BUFFER");
        case BasicComponents::AND:
            return QStringLiteral("AND");
        case BasicComponents::NAND:
            return QStringLiteral("NAND");
        case BasicComponents::OR:
            return QStringLiteral("OR");
        case BasicComponents::NOR:
            return QStringLiteral("NOR");
        case BasicComponents::XOR:
            return QStringLiteral("XOR");
        case BasicComponents::XNOR:
            return QStringLiteral("XNOR");
        case BasicComponents::CONTROLLED_BUFFER:
            return QStringLiteral("CONTROLLED BUFFER");
        case BasicComponents::CONTROLLED_INVERTER:
            return QStringLiteral("CONTROLLED INVERTER");
        case BasicComponents::EVEN_PARITY:
            return QStringLiteral("EVEN PARITY");
        case BasicComponents::ODD_PARITY:
            return QStringLiteral("ODD PARITY");
        default:
            break;
        }
        return QStringLiteral("BUFFER");
    }

    SubcircuitDef p_def_;                ///< Private copy being edited
    std::vector<QComboBox*> p_kindBoxes_; ///< One per internal component
};
