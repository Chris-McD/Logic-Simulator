/****************************************************************************
 *
 * @file collabdialog.cpp
 * @author B. Landis
 * @date 2026-11-09
 *
 * @details
 * Implements the CollabDialog class. See collabdialog.h.
 *
 ****************************************************************************/
#include "ui/launchwindow/collabdialog/collabdialog.h"
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

CollabDialog::CollabDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Collaborate"));

    host_radio_ = new QRadioButton(tr("Host a session on this computer"));
    join_radio_ = new QRadioButton(tr("Join a session"));
    host_radio_->setChecked(true);

    address_edit_ = new QLineEdit;
    address_edit_->setPlaceholderText(tr("e.g. 192.168.1.20 or localhost"));

    port_spin_ = new QSpinBox;
    port_spin_->setRange(1024, 65535);
    port_spin_->setValue(K_DEFAULT_PORT);

    auto* form = new QFormLayout;
    form->addRow(tr("Host address:"), address_edit_);
    form->addRow(tr("Port:"), port_spin_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    start_button_ =
        buttons->addButton(tr("Host"), QDialogButtonBox::AcceptRole);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(host_radio_);
    layout->addWidget(join_radio_);
    layout->addLayout(form);
    layout->addWidget(buttons);

    connect(host_radio_, &QRadioButton::toggled, this,
            &CollabDialog::updateForRole);
    connect(address_edit_, &QLineEdit::textChanged, this,
            &CollabDialog::updateForRole);
    updateForRole();
}

CollabDialog::SessionRole CollabDialog::sessionRole() const
{
    return host_radio_->isChecked() ? SessionRole::HOST : SessionRole::JOIN;
}

namespace
{
/*****************************************************************************
 * Reads what the user typed as a URL, so "localhost", "192.168.1.20",
 * "ws://localhost" and "ws://localhost:12345" all work. A bare address
 * gets "ws://" put in front so it isn't mistaken for a path.
 *****************************************************************************/
QUrl parseAddress(const QString& typed)
{
    const QString text = typed.trimmed();
    if (text.isEmpty())
        return {};
    return {text.contains(QStringLiteral("://"))
                ? text
                : QStringLiteral("ws://") + text};
}
} // namespace

QString CollabDialog::hostAddress() const
{
    if (sessionRole() == SessionRole::HOST)
        return QStringLiteral("localhost");
    return parseAddress(address_edit_->text()).host();
}

quint16 CollabDialog::port() const
{
    // a port typed in the address ("host:4000") wins over the spin box
    if (sessionRole() == SessionRole::JOIN)
    {
        const int typed_port = parseAddress(address_edit_->text()).port();
        if (typed_port > 0)
            return static_cast<quint16>(typed_port);
    }
    return static_cast<quint16>(port_spin_->value());
}

void CollabDialog::updateForRole()
{
    const bool joining = sessionRole() == SessionRole::JOIN;
    address_edit_->setEnabled(joining);
    start_button_->setText(joining ? tr("Join") : tr("Host"));

    // can't join without an address that has a host in it
    start_button_->setEnabled(!joining || !hostAddress().isEmpty());
}
