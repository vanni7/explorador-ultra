// Explorador Ultra — SPDX-License-Identifier: GPL-3.0-or-later
#include "eu/ui/ArchivePassword.h"

#include "eu/archive/Archive.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace eu::ui {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("eu::ui::ArchivePassword", text);
}

std::function<QString(const QString &, bool)> &testAsker()
{
    static std::function<QString(const QString &, bool)> asker;
    return asker;
}

} // namespace

void setArchivePasswordAsker(std::function<QString(const QString &archivePath, bool wrong)> asker)
{
    testAsker() = std::move(asker);
}

bool askArchivePassword(QWidget *parent, const QString &archivePath)
{
    const bool wrong = !archive::passwordFor(archivePath).isEmpty();
    QString password;
    if (testAsker()) {
        password = testAsker()(archivePath, wrong);
    } else {
        QDialog dialog(parent);
        dialog.setWindowTitle(tr("Comprimido con contraseña"));
        auto *layout = new QVBoxLayout(&dialog);
        const QString name = QFileInfo(archivePath).fileName();
        auto *label = new QLabel(wrong ? tr("La contraseña de «%1» no es correcta. Escríbela otra vez:").arg(name)
                                       : tr("«%1» está protegido con contraseña. Escríbela para abrirlo:").arg(name),
                                 &dialog);
        label->setWordWrap(true);
        layout->addWidget(label);
        auto *edit = new QLineEdit(&dialog);
        edit->setEchoMode(QLineEdit::Password);
        edit->setMinimumWidth(320);
        layout->addWidget(edit);
        auto *show = new QCheckBox(tr("Mostrar la contraseña"), &dialog);
        layout->addWidget(show);
        QObject::connect(show, &QCheckBox::toggled, edit, [edit](bool visible) {
            edit->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
        });
        auto *note = new QLabel(tr("Se recuerda solo mientras el programa esté abierto; no se guarda en el disco."),
                                &dialog);
        note->setWordWrap(true);
        note->setEnabled(false);
        layout->addWidget(note);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("Abrir"));
        buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));
        buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
        QObject::connect(edit, &QLineEdit::textChanged, buttons, [buttons](const QString &text) {
            buttons->button(QDialogButtonBox::Ok)->setEnabled(!text.isEmpty());
        });
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        edit->setFocus();
        if (dialog.exec() != QDialog::Accepted) {
            return false;
        }
        password = edit->text();
    }
    if (password.isEmpty()) {
        return false;
    }
    archive::setPassword(archivePath, password);
    return true;
}

} // namespace eu::ui
