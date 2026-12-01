// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick
import QtQuick.Controls

import QActionKit

import DiffScope.Synth
import DiffScope.UIShell

ActionCollection {
    id: d

    required property PackageManagerAddOn addOn

    RuntimeAction {
        actionId: "org.diffscope.synth.packageManager"
        onTriggered: () => {
            d.addOn.openPackageManager()
        }
    }
}
