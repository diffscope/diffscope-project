// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls

import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import QActionKit

import DiffScope.UIShell
import DiffScope.Maintenance

ActionCollection {
    id: d

    required property MaintenanceAddOn addOn

    RuntimeAction {
        actionId: "org.diffscope.maintenance.diagnosis.generateDiagnosticReport"
        onTriggered: () => {
            d.addOn.generateDiagnosticReport()
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.diagnosis.openConfigDirectory"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.Config)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.diagnosis.openDataDirectory"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.Data)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.diagnosis.openStateDirectory"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.State)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.diagnosis.openCacheDirectory"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.Cache)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.diagnosis.openLogsDirectory"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.Logs)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.diagnosis.openBuiltinPluginsDirectory"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.BuiltinPlugins)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.diagnosis.openSystemPluginsDirectory"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.SystemPlugins)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.diagnosis.openUserPluginsDirectory"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.UserPlugins)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.getInvolved.reportIssue"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.Issue)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.getInvolved.contribute"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.Contribute)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.getInvolved.joinTheCommunity"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.Community)
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.update.checkForUpdates"
        onTriggered: () => {
            ApplicationUpdateChecker.checkForUpdates()
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.maintenance.update.viewReleaseLog"
        onTriggered: () => {
            d.addOn.reveal(MaintenanceAddOn.ReleaseLog)
        }
    }

}
