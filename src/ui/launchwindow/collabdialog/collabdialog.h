/****************************************************************************
 *
 * @file collabdialog.h
 * @author B. Landis
 * @date 2026-11-09
 *
 * @details
 * Defines the CollabDialog class of the GUI.
 * The window for starting a shared session: either host one on this
 * computer, or join someone else's by address and port.
 *
 ****************************************************************************/
#pragma once

#include <QDialog>

QT_BEGIN_NAMESPACE
class QLineEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
QT_END_NAMESPACE

/*****************************************************************************
 * @brief CollabDialog Class. Asks whether to host or join a session.
 * @details
 * Run it with exec(); on Accepted read sessionRole(), hostAddress() and
 * port().
 *****************************************************************************/
class CollabDialog : public QDialog
{
    Q_OBJECT

public:
    enum class SessionRole { Host, Join };

    /*************************************************************************
     * @brief Port used when the user doesn't pick one
     *************************************************************************/
    static constexpr quint16 kDefaultPort = 12345;

    explicit CollabDialog(QWidget *parent = nullptr);

    /*************************************************************************
     * @brief Whether the user chose to host or join
     *************************************************************************/
    SessionRole sessionRole() const;

    /*************************************************************************
     * @brief Address to join; "localhost" when hosting
     *************************************************************************/
    QString hostAddress() const;

    /*************************************************************************
     * @brief Port to host on or join
     *************************************************************************/
    quint16 port() const;

private:
    /*************************************************************************
     * @brief Enables the address field and relabels the OK button to match
     *        the chosen role
     *************************************************************************/
    void updateForRole();

    QRadioButton *hostRadio;
    QRadioButton *joinRadio;
    QLineEdit *addressEdit;
    QSpinBox *portSpin;
    QPushButton *startButton;
};
