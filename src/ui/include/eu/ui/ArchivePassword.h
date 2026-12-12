// Explorador Ultra — SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

#include <functional>

class QWidget;

namespace eu::ui {

/// Pide la contraseña de un comprimido cifrado y la deja guardada para esta
/// sesión (`archive::setPassword`): quien llama repite después lo que estaba
/// haciendo. Si ya había una guardada es que no era la buena, y se dice.
/// Devuelve false si el usuario cancela. Solo desde el hilo de la interfaz.
bool askArchivePassword(QWidget *parent, const QString &archivePath);

/// Para las pruebas: en vez de abrir el cuadro se llama a esta función, que
/// devuelve la contraseña (vacía = cancelar). `wrong`: la anterior falló.
void setArchivePasswordAsker(std::function<QString(const QString &archivePath, bool wrong)> asker);

} // namespace eu::ui
