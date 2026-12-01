// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml.Models

import SVSCraft
import SVSCraft.UIComponents

import QActionKit

import ChorusKit.AppCore

import DiffScope.UIShell
import DiffScope.Core

ProjectWindow {
    id: projectWindow

    required property ProjectWindowInterface windowHandle
    frameless: BehaviorPreference.uiBehavior & BehaviorPreference.UB_Frameless
    globalMenuModel: Qt.platform.os === "linux" || isMacOS
                     ? (windowHandle?.actionContext?.layoutModel("org.diffscope.core.mainMenu") ?? null)
                     : null
    useGlobalMenuWhenAvailable: titleBarStyle === ProjectWindow.Style_MacOS
                                || !(BehaviorPreference.uiBehavior & BehaviorPreference.UB_DisableGlobalMenu)
    useSeparatedMenu: !(BehaviorPreference.uiBehavior & BehaviorPreference.UB_MergeMenuAndTitleBar)
    titleBarStyle: isMacOS ? ProjectWindow.Style_MacOS : BehaviorPreference.projectWindowTitleBarStyle
    useLeftSystemButton: Boolean(BehaviorPreference.uiBehavior & BehaviorPreference.UB_UseLeftSystemButton)
    documentName: [
        ((BehaviorPreference.uiBehavior & BehaviorPreference.UB_FullPath) ? windowHandle.projectDocumentContext.fileLocker?.path : windowHandle.projectDocumentContext.fileLocker?.entryName) || windowHandle.projectDocumentContext.defaultDocumentName,
        !isMacOS && windowHandle.projectDocumentContext.fileLocker.fileModifiedSinceLastSave ? qsTr("Modified Externally") : "",
        !isMacOS && windowHandle.projectDocumentContext.document.transactionController.cleanStep !== windowHandle.projectDocumentContext.document.transactionController.currentStep ? qsTr("Unsaved") : "",
    ].filter(x => x).join(" - ")
    windowModified: windowHandle.projectDocumentContext.document.transactionController.cleanStep !== windowHandle.projectDocumentContext.document.transactionController.currentStep || windowHandle.projectDocumentContext.fileLocker.fileModifiedSinceLastSave

    icon: "image://appicon/dspx"

    WindowSystem.windowSystem: CoreInterface.windowSystem
    WindowSystem.id: "org.diffscope.core.projectwindow"

    menusModel: ObjectModel {
        property ActionInstantiator instantiator: ActionInstantiator {
            actionId: "org.diffscope.core.mainMenu"
            context: projectWindow.localMenuAllowed ? (projectWindow.windowHandle?.actionContext ?? null) : null
            menuComponent: ActionMenu {}
            separatorComponent: MenuSeparator {}
            onObjectAdded: (index, object) => {
                projectWindow.menusModel.insert(index, object)
            }
            onObjectRemoved: (index, object) => {
                projectWindow.menusModel.remove(index)
            }
        }
    }
    menusModelForMainMenu: ObjectModel {
        property ActionInstantiator instantiator: ActionInstantiator {
            actionId: "org.diffscope.core.mainMenu"
            context: projectWindow.localMenuAllowed ? (projectWindow.windowHandle?.actionContext ?? null) : null
            menuComponent: ActionMenu {}
            separatorComponent: MenuSeparator {}
            onObjectAdded: (index, object) => {
                projectWindow.menusModelForMainMenu.insert(index, object)
            }
            onObjectRemoved: (index, object) => {
                projectWindow.menusModelForMainMenu.remove(index)
            }
        }
    }
    component ToolButtonsObjectModel: ObjectModel {
        id: model
        property string actionId
        property ActionInstantiator instantiator: ActionInstantiator {
            actionId: model.actionId
            context: projectWindow.windowHandle.actionContext
            menuComponent: ActionMenu {}
            separatorComponent: ToolBarContainerSeparator {
            }
            stretchComponent: Item {
                visible: false
            }
            onObjectAdded: (index, object) => {
                model.insert(index, object)
            }
            onObjectRemoved: (index, object) => {
                model.remove(index)
            }
        }
    }
    leftToolButtonsModel: ToolButtonsObjectModel {
        actionId: "org.diffscope.core.mainToolBarLeft"
    }
    rightToolButtonsModel: ToolButtonsObjectModel {
        actionId: "org.diffscope.core.mainToolBarRight"
    }
    middleToolButtonsModel: ToolButtonsObjectModel {
        actionId: "org.diffscope.core.mainToolBarMiddle"
    }
    statusButtonsModel: ObjectModel {
        property ActionInstantiator instantiator: ActionInstantiator {
            actionId: "org.diffscope.core.mainStatusBar"
            context: projectWindow.windowHandle.actionContext
            separatorComponent: ToolBarContainerSeparator {
            }
            stretchComponent: ToolBarContainerStretch {
            }
            onObjectAdded: (index, object) => {
                projectWindow.statusButtonsModel.insert(index, object)
            }
            onObjectRemoved: (index, object) => {
                projectWindow.statusButtonsModel.remove(index)
            }
        }
    }

}

