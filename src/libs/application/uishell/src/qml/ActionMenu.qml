// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick

import QActionKit

import SVSCraft.UIComponents

Menu {
    DescriptiveAction.statusTip: ActionInstantiator.description

    delegate: MenuItem {
        DescriptiveText.statusTip: subMenu?.DescriptiveAction.statusTip
                                   ?? (action?.ActionInstantiator.runtimeAction
                                       ? action.ActionInstantiator.description
                                       : action?.DescriptiveAction.statusTip ?? "")
    }
}
