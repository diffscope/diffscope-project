// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Templates as T

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.Core
import DiffScope.SingerCatalog

T.Button {
    id: control

    property string architectureId
    property var singerTree: []
    property bool hasSources: false
    property bool multipleClips: false

    readonly property bool architectureMissing: hasSources
                                               && Boolean(architectureId)
                                               && !architectureInfoProvider.exists
    readonly property var missingSingerIds: architectureMissing ? [] : singerNameResolver.missingSingerIds
    readonly property bool hasSingerResolutionWarning: architectureMissing || missingSingerIds.length > 0
    readonly property string cardTitle: multipleClips
                                        ? qsTr("Multiple singing clips")
                                        : !hasSources
                                          ? qsTr("No singer")
                                          : singerNameResolver.displayName
    readonly property string cardSubtitle: multipleClips
                                          ? ""
                                          : !hasSources
                                            ? qsTr("Tap to set the singer")
                                            : architectureInfoProvider.info.name || architectureId

    implicitWidth: 300
    implicitHeight: 60
    text: cardTitle
    Accessible.description: cardSubtitle

    function showSingerResolutionWarning() {
        if (architectureMissing) {
            control.MessageBox.warning(
                qsTr("Singer architecture unavailable"),
                qsTr('The singer architecture "%1" is not registered. Singer information cannot be resolved.')
                    .arg(control.architectureId)
            )
            return
        }
        if (missingSingerIds.length === 0)
            return

        const architectureName = architectureInfoProvider.info.name || qsTr("Unnamed architecture")
        const heading = architectureInfoProvider.exists
                        ? qsTr('The following singers are not registered in architecture "%1":')
                            .arg(architectureName)
                        : qsTr("The following singers could not be found:")
        const singerList = "<ul>"
                           + missingSingerIds.map(singerId => "<li>" + singerId + "</li>").join("")
                           + "</ul>"
        control.MessageBox.warning(
            qsTr("Singer information unavailable"),
            heading + singerList
        )
    }

    ArchitectureInfoProvider {
        id: architectureInfoProvider
        registry: CoreInterface.singerRegistry
        architectureId: control.architectureId
    }

    QtObject {
        id: singerNameResolver

        property int providerRevision: 0
        property bool providerRefreshScheduled: false

        readonly property var singerEntries: flattenSingerTree(control.singerTree, "")
        readonly property string displayName: formatRootSingerTree(control.singerTree)
        property var missingSingerIds: []
        onSingerEntriesChanged: scheduleProviderRefresh()

        readonly property Instantiator singerNameInstantiator: Instantiator {
            model: control.architectureMissing ? [] : singerNameResolver.singerEntries
            onObjectAdded: singerNameResolver.scheduleProviderRefresh()
            onObjectRemoved: singerNameResolver.scheduleProviderRefresh()

            delegate: SingerInfoProvider {
                id: singerInfoProvider

                required property var modelData
                readonly property var entry: modelData
                readonly property string resolvedName: info.name || singerId

                registry: CoreInterface.singerRegistry
                architectureId: control.architectureId
                singerId: entry?.singerId ?? ""

                Component.onCompleted: singerNameResolver.scheduleProviderRefresh()
                onArchitectureIdChanged: singerNameResolver.scheduleProviderRefresh()
                onSingerIdChanged: singerNameResolver.scheduleProviderRefresh()
                onInfoChanged: singerNameResolver.scheduleProviderRefresh()
                onExistsChanged: singerNameResolver.scheduleProviderRefresh()
            }
        }

        function scheduleProviderRefresh() {
            if (providerRefreshScheduled)
                return
            providerRefreshScheduled = true
            missingSingerIds = []
            Qt.callLater(() => {
                providerRefreshScheduled = false
                ++providerRevision
                const resolvedMissingSingerIds = findMissingSingerIds(singerEntries)
                if (!providerRefreshScheduled)
                    missingSingerIds = resolvedMissingSingerIds
            })
        }

        function isSingerGroup(node) {
            return typeof node !== "string"
                    && node !== null
                    && node !== undefined
                    && typeof node.length === "number"
        }

        function flattenSingerTree(tree, parentPath) {
            if (!isSingerGroup(tree))
                return []

            let result = []
            for (let index = 0; index < tree.length; ++index) {
                const node = tree[index]
                const path = parentPath ? parentPath + "/" + index : String(index)
                if (typeof node === "string") {
                    result.push({
                        path: path,
                        singerId: node
                    })
                } else if (isSingerGroup(node)) {
                    result = result.concat(flattenSingerTree(node, path))
                }
            }
            return result
        }

        function resolvedSingerName(path, singerId) {
            providerRevision
            const provider = providerForEntry(path, singerId)
            return provider ? provider.resolvedName : singerId
        }

        function providerForEntry(path, singerId) {
            for (let index = 0; index < singerNameInstantiator.count; ++index) {
                const provider = singerNameInstantiator.objectAt(index)
                const entry = provider?.entry
                if (entry
                        && entry.path === path
                        && entry.singerId === singerId
                        && provider.singerId === singerId
                        && provider.architectureId === control.architectureId) {
                    return provider
                }
            }
            return null
        }

        function findMissingSingerIds(entries) {
            let missingIds = []
            for (let index = 0; index < entries.length; ++index) {
                const entry = entries[index]
                const singerId = entry.singerId
                if (singerId === "")
                    continue
                const provider = providerForEntry(entry.path, singerId)
                if (provider && !provider.exists && !missingIds.includes(singerId))
                    missingIds.push(singerId)
            }
            return missingIds
        }

        function formatSingerNode(node, path) {
            if (typeof node === "string")
                return resolvedSingerName(path, node)
            if (!isSingerGroup(node))
                return ""

            let names = []
            for (let index = 0; index < node.length; ++index) {
                const childPath = path ? path + "/" + index : String(index)
                names.push(formatSingerNode(node[index], childPath))
            }
            return qsTr("Mixed singer (%1)").arg(names.join(qsTr(", ")))
        }

        function formatRootSingerTree(tree) {
            if (!isSingerGroup(tree))
                return ""

            singerNameInstantiator.count
            let names = []
            for (let index = 0; index < tree.length; ++index)
                names.push(formatSingerNode(tree[index], String(index)))
            if (names.length > 1)
                return qsTr("Mixed singer (%1)").arg(names.join(qsTr(", ")))
            return names.length === 1 ? names[0] : ""
        }
    }

    contentItem: Card {
        id: singerCard

        LayoutMirroring.enabled: control.mirrored
        LayoutMirroring.childrenInherit: true

        property color _baseColor: Theme.backgroundColor(control.ThemedItem.backgroundLevel)
        property color color: control.pressed
                              ? Theme.controlPressedColorChange.apply(_baseColor)
                              : control.hovered
                                ? Theme.controlHoveredColorChange.apply(_baseColor)
                                : _baseColor

        Behavior on color {
            ColorAnimation {
                duration: Theme.colorAnimationDuration
                easing.type: Easing.OutCubic
            }
        }

        Binding {
            target: singerCard.background
            property: "color"
            value: singerCard.color
        }

        Binding {
            target: singerCard.background
            property: "border.color"
            value: control.visualFocus ? Theme.navigationColor : Theme.controlBorderColor
        }

        image: Item {
            SingerAvatar {
                anchors.fill: parent
                visible: control.hasSources
                architectureId: control.architectureId
                singerTree: control.singerTree
            }

            Rectangle {
                anchors.fill: parent
                visible: !control.hasSources
                color: Theme.backgroundQuaternaryColor

                IconLabel {
                    anchors.centerIn: parent
                    icon.source: `image://fluent-system-icons/${control.multipleClips ? "mic" : "mic_off"}?size=32&style=regular`
                    icon.color: Theme.foregroundSecondaryColor
                    icon.width: 32
                    icon.height: 32
                }
            }
        }

        title: Label {
            text: control.cardTitle
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        subtitle: Label {
            text: control.cardSubtitle
            visible: Boolean(text)
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        toolBar: ToolButton {
            visible: control.hasSingerResolutionWarning
            display: AbstractButton.IconOnly
            text: qsTr("Singer information warning")
            icon.source: "image://fluent-system-icons/warning"
            icon.color: Theme.warningColor
            icon.width: 20
            icon.height: 20
            onClicked: control.showSingerResolutionWarning()
        }
    }
}
