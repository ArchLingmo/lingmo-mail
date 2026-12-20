/*
 * Copyright (C) 2026 LingmoOS Team.
 *
 * Author:     devalexandre <alexandre@dev2learn.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

import QtQuick
import QtQuick.Controls
import LingmoUI.CompatibleModule 3.0 as LingmoUI

// Password input with an eye button to check what was typed. It always starts
// hidden, and hides again when the text is cleared or the form is disabled.
TextField {
    id: control

    property bool revealed: false

    echoMode: revealed ? TextInput.Normal : TextInput.Password
    passwordCharacter: "•"
    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                      | (revealed ? Qt.ImhNone : Qt.ImhHiddenText)
    rightPadding: eye.width + LingmoUI.Units.smallSpacing * 2

    onTextChanged: if (text.length === 0) revealed = false
    onEnabledChanged: if (!enabled) revealed = false
    onVisibleChanged: if (!visible) revealed = false

    LingmoUI.IconButton {
        id: eye
        anchors.right: parent.right
        anchors.rightMargin: LingmoUI.Units.smallSpacing
        anchors.verticalCenter: parent.verticalCenter
        size: Math.min(LingmoUI.Units.smallControlHeight, control.height - 4)
        iconName: control.revealed ? "password-show-off" : "password-show-on"
        tipText: control.revealed ? qsTr("Ocultar senha") : qsTr("Mostrar senha")
        enabled: control.text.length > 0
        onClicked: {
            control.revealed = !control.revealed
            control.forceActiveFocus()
        }
    }
}
