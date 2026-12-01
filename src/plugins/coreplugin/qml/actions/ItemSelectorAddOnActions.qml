// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick.Controls

import QActionKit

import DiffScope.UIShell

ActionCollection {
    id: root

    required property QtObject addOn

    RuntimeAction {
        actionId: "org.diffscope.core.edit.itemSelector"
        onTriggered: root.addOn.showItemSelector()
    }
}
