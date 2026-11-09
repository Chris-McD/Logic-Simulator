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
#include "collabdialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

CollabDialog::CollabDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Collaborate"));

    hostRadio = new QRadioButton(tr("Host a session on this computer"));
    joinRadio = new QRadioButton(tr("Join a session"));
    hostRadio->setChecked(true);

    addressEdit = new QLineEdit;
    addressEdit->setPlaceholderText(tr("e.g. 192.168.1.20 or localhost"));

    portSpin = new QSpinBox;
    portSpin->setRange(1024, 65535);
    portSpin->setValue(kDefaultPort);

    auto *form = new QFormLayout;
    form->addRow(tr("Host address:"), addressEdit);
    form->addRow(tr("Port:"), portSpin);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    startButton = buttons->addButton(tr("Host"), QDialogButtonBox::AcceptRole);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(hostRadio);
    layout->addWidget(joinRadio);
    layout->addLayout(form);
    layout->addWidget(buttons);

    connect(hostRadio, &QRadioButton::toggled, this, &CollabDialog::updateForRole);
    connect(addressEdit, &QLineEdit::textChanged, this, &CollabDialog::updateForRole);
    updateForRole();
}

CollabDialog::SessionRole CollabDialog::sessionRole() const
{
    return hostRadio->isChecked() ? SessionRole::Host : SessionRole::Join;
}

namespace
{
/*****************************************************************************
 * Reads what the user typed as a URL, so "localhost", "192.168.1.20",
 * "ws://localhost" and "ws://localhost:12345" all work. A bare address
 * gets "ws://" put in front so it isn't mistaken for a path.
 *****************************************************************************/
QUrl parseAddress(const QString &typed)
{
    const QString text = typed.trimmed();
    if (text.isEmpty())
        return {};
    return QUrl(text.contains(QStringLiteral("://")) ? text
                                                     : QStringLiteral("ws://") + text);
}
} // namespace

QString CollabDialog::hostAddress() const
{
    if (sessionRole() == SessionRole::Host)
        return QStringLiteral("localhost");
    return parseAddress(addressEdit->text()).host();
}

quint16 CollabDialog::port() const
{
    // a port typed in the address ("host:4000") wins over the spin box
    if (sessionRole() == SessionRole::Join)
    {
        const int typedPort = parseAddress(addressEdit->text()).port();
        if (typedPort > 0)
            return static_cast<quint16>(typedPort);
    }
    return static_cast<quint16>(portSpin->value());
}

void CollabDialog::updateForRole()
{
    const bool joining = sessionRole() == SessionRole::Join;
    addressEdit->setEnabled(joining);
    startButton->setText(joining ? tr("Join") : tr("Host"));

    // can't join without an address that has a host in it
    startButton->setEnabled(!joining || !hostAddress().isEmpty());
}
