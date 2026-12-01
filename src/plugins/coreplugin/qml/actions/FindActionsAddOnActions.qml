// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls

import QActionKit

import DiffScope.UIShell

ActionCollection {
    id: d

    required property QtObject addOn

    RuntimeAction {
        actionId: "org.diffscope.core.findActions"
        onTriggered: d.addOn.findActions()
    }

}
