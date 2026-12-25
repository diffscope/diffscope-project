// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Templates as T
import QtQuick.Controls.impl as Impl
import QtQuick.Layouts
import QtQml.Models

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

Item {
    id: view
    property double navigationWidth: 320
    property bool useSplitView: true
    clip: true

    property var model: null
    property var currentIndex: packageListProxyModel.invalidIndex()
    property Component singerExtraDelegate: null
    property bool refreshing: false
    property string refreshError: ""
    property bool detailsReady: true
    property string detailError: ""
    property bool canUninstall: true
    property bool uninstalling: false
    property bool installing: false
    readonly property int currentPackageRow: packageListProxyModel.packageIndexForIndex(currentIndex)

    signal refreshRequested()
    signal installRequested()
    signal uninstallRequested(index: int)
    signal detailsRequested(index: int)
    signal detailRetryRequested()

    onCurrentPackageRowChanged: detailsRequested(currentPackageRow)
    onDetailsReadyChanged: {
        if (detailsReady && currentPackageRow >= 0)
            currentIndex = packageListProxyModel.entryIndex(packageListProxyModel.packageModelIndex(currentPackageRow))
    }

    function takePackageSelection(): var {
        if (currentPackageRow < 0)
            return null
        const selection = packageListProxyModel.packageData(currentPackageRow)
        currentIndex = packageListProxyModel.invalidIndex()
        return selection
    }

    function restorePackageSelection(selection: var) {
        if (selection) {
            const row = packageListProxyModel.findPackageIndex(selection.id, selection.version)
            currentIndex = packageListProxyModel.entryIndex(packageListProxyModel.packageModelIndex(row))
        }
    }

    PackageListProxyModel {
        id: packageListProxyModel
        sourceModel: view.model
    }

    component PackageCard: T.Button {
        id: packageCard
        required property var modelData
        required property int index
        required property Repeater repeater
        Accessible.role: Accessible.ListItem
        Layout.fillWidth: true
        height: 60
        highlighted: packageListProxyModel.packageIndexForIndex(view.currentIndex) === index
        onClicked: () => {
            view.currentIndex = packageListProxyModel.entryIndex(packageListProxyModel.packageModelIndex(packageCard.index))
        }
        Card {
            anchors.fill: parent
            atTop: packageCard.index === 0
            atBottom: packageCard.index === packageCard.repeater.count - 1
            property color _baseColor: view.useSplitView ? Theme.backgroundTertiaryColor : Theme.backgroundColor(view.ThemedItem.backgroundLevel)
            property color _unactiveColor: packageCard.highlighted ? Theme.controlCheckedColorChange.apply(_baseColor) : _baseColor
            property color color: packageCard.pressed ? Theme.controlPressedColorChange.apply(_unactiveColor) : packageCard.hovered ? Theme.controlHoveredColorChange.apply(_unactiveColor) : _unactiveColor
            Behavior on color {
                ColorAnimation {
                    duration: Theme.colorAnimationDuration
                    easing.type: Easing.OutCubic
                }
            }
            onColorChanged: background.color = color
            title: RowLayout {
                spacing: 4
                Label {
                    text: packageCard.modelData.name || packageCard.modelData.id
                    font.weight: Font.DemiBold
                }
                Label {
                    text: packageCard.modelData.version
                    ThemedItem.foregroundLevel: SVS.FL_Secondary
                }
            }
            subtitle: packageCard.modelData.vendor
            image: Rectangle {
                color: Theme.backgroundQuaternaryColor
                IconLabel {
                    anchors.centerIn: parent
                    icon.source: "image://fluent-system-icons/box?size=32&style=regular"
                    icon.color: Theme.foregroundSecondaryColor
                    icon.width: 32
                    icon.height: 32
                }
            }
        }

    }
    component SelectableLabel: TextEdit {
        readOnly: true
        textFormat: TextEdit.PlainText
        color: Theme.foregroundColor(ThemedItem.foregroundLevel)
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        selectionColor: Theme.textSelectionColor
        selectedTextColor: Theme.accentForegroundPrimaryColor
    }
    component InfoCard: Frame {
        id: card
        Layout.fillWidth: true
        padding: 8
        property string title: ""
        property string text: ""
        property var toolsModel: null
        background: Rectangle {
            color: Theme.backgroundPrimaryColor
            border.width: 1
            border.color: Theme.containerBorderColor
            radius: 4
        }
        RowLayout {
            spacing: 4
            anchors.fill: parent
            ColumnLayout {
                spacing: 4
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: card.title
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                SelectableLabel {
                    Layout.fillWidth: true
                    ThemedItem.foregroundLevel: SVS.FL_Secondary
                    text: card.text
                    wrapMode: Text.Wrap
                }
            }
            Repeater {
                model: card.toolsModel
            }
        }
    }

    component PackageDetailsPaneContent: ColumnLayout {
        id: pane
        spacing: 16
        required property var modelData
        required property int index
        required property real availableWidth
        readonly property var modelIndex: packageListProxyModel.packageModelIndex(index)
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            spacing: 16
            RowLayout {
                spacing: 8
                Layout.maximumHeight: implicitHeight
                Button {
                    icon.source: "image://fluent-system-icons/arrow_left?size=24"
                    text: qsTr("Back")
                    flat: true
                    display: AbstractButton.IconOnly
                    onClicked: view.currentIndex = packageListProxyModel.invalidIndex()
                }
                SelectableLabel {
                    text: pane.modelData.name || pane.modelData.id
                    font.pixelSize: 24
                    font.weight: Font.Medium

                    DescriptiveText.toolTip: qsTr("Package name")
                    Accessible.description: DescriptiveText.toolTip
                    DescriptiveText.activated: packageNameHoverHandler.hovered
                    HoverHandler {
                        id: packageNameHoverHandler
                    }
                }
                Item {
                    Layout.fillWidth: true
                }
                Button {
                    text: qsTr("Uninstall")
                    enabled: view.canUninstall && !view.refreshing && !view.uninstalling && !view.installing
                    icon.source: "image://fluent-system-icons/delete"
                    onClicked: view.uninstallRequested(pane.index)
                }
            }
            RowLayout {
                spacing: 16
                Layout.maximumHeight: implicitHeight
                SelectableLabel {
                    text: pane.modelData.vendor
                    DescriptiveText.toolTip: qsTr("Vendor")
                    Accessible.description: DescriptiveText.toolTip
                    DescriptiveText.activated: vendorHoverHandler.hovered
                    HoverHandler {
                        id: vendorHoverHandler
                    }
                }
                Rectangle {
                    Layout.fillHeight: true
                    width: 1
                    color: Theme.foregroundSecondaryColor
                }
                SelectableLabel {
                    text: pane.modelData.version
                    DescriptiveText.toolTip: qsTr("Version")
                    Accessible.description: DescriptiveText.toolTip
                    DescriptiveText.activated: versionHoverHandler.hovered
                    HoverHandler {
                        id: versionHoverHandler
                    }
                }
                Rectangle {
                    Layout.fillHeight: true
                    width: 1
                    color: Theme.foregroundSecondaryColor
                    visible: Boolean(pane.modelData.url)
                }
                LinkLabel {
                    visible: href.length !== 0
                    href: pane.modelData.url ?? ""
                    linkText: qsTr("Visit package homepage")
                    externalLink: true
                    onLinkActivated: (link) => Qt.openUrlExternally(link)
                }
            }
            SelectableLabel {
                text: pane.modelData.description
                Layout.maximumWidth: pane.availableWidth - 32
                DescriptiveText.toolTip: qsTr("Description")
                Accessible.description: DescriptiveText.toolTip
                DescriptiveText.activated: descriptionHoverHandler.hovered
                wrapMode: Text.Wrap
                HoverHandler {
                    id: descriptionHoverHandler
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                TabBar {
                    id: tabBar
                    ThemedItem.flat: true
                    currentIndex: {
                        if (packageListProxyModel.isSingerOrSingerRootIndex(view.currentIndex))
                            return 0
                        if (packageListProxyModel.isOtherContributionOrRootIndex(view.currentIndex))
                            return 1
                        if (packageListProxyModel.isPackageIndex(view.currentIndex))
                            return 2
                        if (packageListProxyModel.isDependencyRootIndex(view.currentIndex))
                            return 3
                        return -1
                    }
                    TabButton {
                        text: qsTr("Singers (%L1)").arg(singerListRepeater.count)
                        ThemedItem.tabIndicator: SVS.TI_Bottom
                        width: implicitWidth
                        onClicked: view.currentIndex = packageListProxyModel.singerModelIndexForIndex(view.currentIndex)
                    }
                    TabButton {
                        text: qsTr("Other Contributions (%L1)").arg(otherContributionListRepeater.count)
                        ThemedItem.tabIndicator: SVS.TI_Bottom
                        width: implicitWidth
                        onClicked: view.currentIndex = packageListProxyModel.otherContributionRootIndexForIndex(view.currentIndex)
                    }
                    TabButton {
                        text: qsTr("Details")
                        ThemedItem.tabIndicator: SVS.TI_Bottom
                        width: implicitWidth
                        onClicked: view.currentIndex = packageListProxyModel.packageModelIndexForIndex(view.currentIndex)
                    }
                    TabButton {
                        text: qsTr("Dependencies")
                        ThemedItem.tabIndicator: SVS.TI_Bottom
                        width: implicitWidth
                        onClicked: view.currentIndex = packageListProxyModel.dependencyRootIndexForIndex(view.currentIndex)
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Theme.separatorColor
                }
            }
        }
        StackLayout {
            currentIndex: tabBar.currentIndex
            Layout.fillWidth: true
            Layout.fillHeight: true
            Item {
                Label {
                    anchors.left: parent.left
                    anchors.leftMargin: 16
                    text: qsTr("This package does not contain any singers.")
                    visible: singerListRepeater.count === 0
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    anchors.topMargin: 0
                    spacing: 0
                    visible: singerListRepeater.count !== 0
                    ScrollView {
                        id: singerListScrollView
                        Layout.fillHeight: true
                        ColumnLayout {
                            id: singerListScrollViewContent
                            spacing: 8
                            Repeater {
                                id: singerListRepeater
                                model: DelegateModel {
                                    id: singerListModel
                                    model: packageListProxyModel
                                    rootIndex: packageListProxyModel.singerRootIndexForIndex(pane.modelIndex)
                                    delegate: T.Button {
                                        id: singerButton
                                        required property var modelData
                                        required property int index
                                        implicitWidth: implicitContentWidth + leftPadding + rightPadding
                                        implicitHeight: implicitContentHeight + topPadding + bottomPadding
                                        rightPadding: 8
                                        text: modelData.name || modelData.id
                                        contentItem: ColumnLayout {
                                            Rectangle {
                                                width: 66
                                                height: 66
                                                Layout.alignment: Qt.AlignHCenter
                                                color: Theme.backgroundTertiaryColor
                                                border.width: 1
                                                border.color: singerButton.highlighted ? Theme.accentColor : Theme.controlBorderColor
                                                Impl.IconImage {
                                                    anchors.centerIn: parent
                                                    source: "image://fluent-system-icons/mic?size=48&style=regular"
                                                    color: Theme.foregroundSecondaryColor
                                                    sourceSize.width: 48
                                                    sourceSize.height: 48
                                                    visible: !singerButton.modelData.avatarPath
                                                }
                                                Image {
                                                    asynchronous: true
                                                    width: 64
                                                    height: 64
                                                    anchors.centerIn: parent
                                                    source: singerButton.modelData.avatarPath ?? ""
                                                    mipmap: true
                                                }
                                            }
                                            Text {
                                                text: singerButton.text
                                                font: Theme.font
                                                color: singerButton.highlighted ? Theme.accentColor : Theme.foregroundPrimaryColor
                                                wrapMode: Text.Wrap
                                                Layout.maximumWidth: 66
                                                Layout.alignment: Qt.AlignHCenter
                                                horizontalAlignment: Text.AlignHCenter

                                            }
                                        }
                                        onClicked: view.currentIndex = packageListProxyModel.index(index, 0, singerListModel.rootIndex)
                                        highlighted: view.currentIndex.row === index
                                    }
                                }
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillHeight: true
                        width: 1
                        color: Theme.separatorColor
                    }
                    StackLayout {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        currentIndex: view.currentIndex.row
                        Repeater {
                            model: DelegateModel {
                                model: packageListProxyModel
                                rootIndex: packageListProxyModel.singerRootIndexForIndex(pane.modelIndex)
                                delegate: RowLayout {
                                    id: singerDetailView
                                    required property var modelData
                                    required property int index
                                    spacing: 8
                                    ScrollView {
                                        id: detailsScrollView
                                        contentWidth: availableWidth
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        ColumnLayout {
                                            width: detailsScrollView.width
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                Layout.leftMargin: 8
                                                spacing: 8
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 8
                                                    Rectangle {
                                                        width: 66
                                                        height: 66
                                                        Layout.alignment: Qt.AlignHCenter
                                                        color: Theme.backgroundTertiaryColor
                                                        border.width: 1
                                                        border.color: Theme.containerBorderColor
                                                        Impl.IconImage {
                                                            anchors.centerIn: parent
                                                            source: "image://fluent-system-icons/mic?size=48&style=regular"
                                                            color: Theme.foregroundSecondaryColor
                                                            sourceSize.width: 48
                                                            sourceSize.height: 48
                                                            visible: !singerDetailView.modelData.avatarPath
                                                        }
                                                        Image {
                                                            asynchronous: true
                                                            width: 64
                                                            height: 64
                                                            anchors.centerIn: parent
                                                            source: singerDetailView.modelData.avatarPath ?? ""
                                                            mipmap: true
                                                        }
                                                    }
                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        SelectableLabel {
                                                            text: singerDetailView.modelData.name || singerDetailView.modelData.id
                                                            font.pixelSize: 20
                                                            font.weight: Font.Medium

                                                            DescriptiveText.toolTip: qsTr("Singer name")
                                                            Accessible.description: DescriptiveText.toolTip
                                                            DescriptiveText.activated: singerNameHoverHandler.hovered
                                                            HoverHandler {
                                                                id: singerNameHoverHandler
                                                            }
                                                        }
                                                        Button {
                                                            icon.source: "image://fluent-system-icons/play_circle"
                                                            text: qsTr("Preview")
                                                            visible: Boolean(singerDetailView.modelData.demoAudioPath)
                                                            enabled: false
                                                        }
                                                    }
                                                }
                                                InfoCard {
                                                    title: qsTr("Identifier")
                                                    text: `${pane.modelData.id}=${pane.modelData.version}:singer/${singerDetailView.modelData.id}`
                                                }
                                                InfoCard {
                                                    title: qsTr("Interface")
                                                    text: singerDetailView.modelData.interfaceId ?? ""
                                                    visible: text.length > 0
                                                }
                                                InfoCard {
                                                    title: qsTr("API level")
                                                    text: singerDetailView.modelData.level ?? ""
                                                    visible: text.length > 0
                                                }
                                                InfoCard {
                                                    title: qsTr("Variant")
                                                    text: singerDetailView.modelData.variant ?? ""
                                                    visible: text.length > 0
                                                }
                                                InfoCard {
                                                    title: qsTr("Metadata error")
                                                    text: singerDetailView.modelData.metadataError ?? ""
                                                    visible: text.length > 0
                                                }
                                                StackLayout {
                                                    Layout.fillWidth: true
                                                    implicitHeight: item ? item.implicitHeight : 0
                                                    property Item item: null
                                                    readonly property Component delegate: view.singerExtraDelegate
                                                    onDelegateChanged: () => {
                                                        if (item) {
                                                            item.destroy()
                                                        }
                                                        item = delegate?.createObject(this, {
                                                            modelData: singerDetailView.modelData,
                                                            index: singerDetailView.index
                                                        }) ?? null
                                                    }
                                                    data: [item]
                                                }
                                                GroupBox {
                                                    id: advancedGroupBox
                                                    title: qsTr("Advanced")
                                                    Layout.fillWidth: true
                                                    ColumnLayout {
                                                        anchors.fill: parent
                                                        spacing: 8
                                                        InfoCard {
                                                            title: qsTr("Configuration file")
                                                            text: singerDetailView.modelData.path
                                                            toolsModel: ObjectModel {
                                                                ToolButton {
                                                                    icon.source: "image://fluent-system-icons/open"
                                                                    display: AbstractButton.IconOnly
                                                                    text: qsTr("Reveal in %1").arg(DesktopServices.fileManagerName)
                                                                    onClicked: () => {
                                                                        DesktopServices.reveal(singerDetailView.modelData.path)
                                                                    }
                                                                }
                                                            }
                                                        }
                                                        InfoCard {
                                                            title: qsTr("Demo audio")
                                                            text: singerDetailView.modelData.demoAudioPath ?? ""
                                                            visible: text.length > 0
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    Item {
                                        Layout.preferredWidth: 240
                                        Layout.fillHeight: true
                                        visible: Boolean(singerDetailView.modelData.backgroundPath)
                                        GroupBox {
                                            title: qsTr("Portrait")
                                            anchors.fill: parent
                                            Frame {
                                                anchors.fill: parent
                                                ThemedItem.backgroundLevel: SVS.BL_Tertiary
                                                Image {
                                                    asynchronous: true
                                                    anchors.fill: parent
                                                    anchors.margins: 8
                                                    source: singerDetailView.modelData.backgroundPath ?? ""
                                                    fillMode: Image.PreserveAspectFit
                                                    mipmap: true
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            Item {
                Label {
                    anchors.left: parent.left
                    anchors.leftMargin: 16
                    text: qsTr("This package does not contain any other contributions.")
                    visible: otherContributionListRepeater.count === 0
                }
                ScrollView {
                    id: otherContributionListScrollView
                    contentWidth: availableWidth
                    visible: otherContributionListRepeater.count !== 0
                    anchors.fill: parent
                    ColumnLayout {
                        width: otherContributionListScrollView.width
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 16
                            Layout.rightMargin: 16
                            Layout.bottomMargin: 16
                            spacing: 16
                            Repeater {
                                id: otherContributionListRepeater
                                model: DelegateModel {
                                    model: packageListProxyModel
                                    rootIndex: packageListProxyModel.otherContributionRootIndexForIndex(pane.modelIndex)
                                    delegate: InfoCard {
                                        id: otherContributionCard
                                        required property var modelData
                                        title: `${modelData.category}/${modelData.id}`
                                        text: modelData.path
                                        toolsModel: ObjectModel {
                                            ToolButton {
                                                icon.source: "image://fluent-system-icons/open"
                                                display: AbstractButton.IconOnly
                                                text: qsTr("Reveal in %1").arg(DesktopServices.fileManagerName)
                                                enabled: Boolean(otherContributionCard.modelData.path)
                                                onClicked: () => {
                                                    DesktopServices.reveal(otherContributionCard.modelData.path)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            ScrollView {
                id: detailsScrollView
                contentWidth: availableWidth
                ColumnLayout {
                    width: detailsScrollView.width
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.bottomMargin: 16
                        spacing: 16
                        InfoCard {
                            title: qsTr("Identifier")
                            text: pane.modelData.id
                        }
                        InfoCard {
                            title: qsTr("Readme file")
                            text: pane.modelData.readmePath ?? ""
                            visible: Boolean(pane.modelData.readmePath)
                            toolsModel: ObjectModel {
                                ToolButton {
                                    icon.source: "image://fluent-system-icons/open"
                                    display: AbstractButton.IconOnly
                                    text: qsTr("Open in %1").arg(DesktopServices.fileManagerName)
                                    onClicked: () => {
                                        DesktopServices.reveal(pane.modelData.readmePath)
                                    }
                                }
                            }
                        }
                        InfoCard {
                            title: qsTr("License file")
                            text: pane.modelData.licensePath ?? ""
                            visible: Boolean(pane.modelData.licensePath)
                            toolsModel: ObjectModel {
                                ToolButton {
                                    icon.source: "image://fluent-system-icons/open"
                                    display: AbstractButton.IconOnly
                                    text: qsTr("Open in %1").arg(DesktopServices.fileManagerName)
                                    onClicked: () => {
                                        DesktopServices.reveal(pane.modelData.licensePath)
                                    }
                                }
                            }
                        }
                        InfoCard {
                            title: qsTr("Installation time")
                            text: (new Date(pane.modelData.installationTime * 1000)).toLocaleString()
                        }
                        InfoCard {
                            title: qsTr("Installation location")
                            text: pane.modelData.path
                            toolsModel: ObjectModel {
                                ToolButton {
                                    icon.source: "image://fluent-system-icons/open"
                                    display: AbstractButton.IconOnly
                                    text: qsTr("Open in %1").arg(DesktopServices.fileManagerName)
                                    onClicked: () => {
                                        DesktopServices.reveal(pane.modelData.path)
                                    }
                                }
                            }
                        }
                    }
                }
            }
            ScrollView {
                id: dependencyScrollView
                contentWidth: availableWidth
                ColumnLayout {
                    width: dependencyScrollView.width
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.bottomMargin: 16
                        spacing: 4
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: qsTr("This package does not depend on any other packages.")
                            visible: dependencyRepeater.count === 0
                        }
                        Repeater {
                            id: dependencyRepeater
                            model: DelegateModel {
                                model: packageListProxyModel
                                rootIndex: packageListProxyModel.dependencyRootIndexForIndex(pane.modelIndex)
                                delegate: LinkLabel {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    href: "#"
                                    enabled: packageListProxyModel.findPackageIndex(modelData.id, modelData.version) >= 0
                                    linkText: `${modelData.id}=${modelData.version}`
                                    onLinkActivated: view.currentIndex = packageListProxyModel.entryIndex(packageListProxyModel.packageModelIndex(packageListProxyModel.findPackageIndex(modelData.id, modelData.version)))
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    component PackageListView : Rectangle {
        color: view.useSplitView ? Theme.backgroundTertiaryColor : Theme.backgroundColor(view.ThemedItem.backgroundLevel)
        ColumnLayout {
            anchors.fill: parent
            spacing: 8
            RowLayout {
                spacing: 8
                Layout.margins: 8
                Layout.fillWidth: true
                RowLayout {
                    Layout.fillWidth: true
                    TextField {
                        id: searchTextField
                        Layout.fillWidth: true
                        placeholderText: qsTr("Search")
                        ThemedItem.icon.source: "image://fluent-system-icons/search"
                        // TODO temporarily not to implement search, waiting for Qt 6.11 SortFilterProxyModel
                    }
                    ToolButton {
                        text: qsTr("Install Packages...")
                        icon.source: "image://fluent-system-icons/add"
                        display: AbstractButton.IconOnly
                        enabled: !view.refreshing && !view.uninstalling && !view.installing
                        onClicked: view.installRequested()
                    }
                    ToolButton {
                        id: refreshButton
                        text: qsTr("Refresh")
                        icon.source: "image://fluent-system-icons/arrow_sync"
                        display: AbstractButton.IconOnly
                        onClicked: view.refreshRequested()
                        enabled: !view.refreshing && !view.uninstalling && !view.installing
                        highlighted: view.refreshing
                        RotationAnimator {
                            target: refreshButton.contentItem
                            from: 0
                            to: 360
                            duration: 2000
                            loops: Animation.Infinite
                            running: view.refreshing
                            onStopped: refreshButton.contentItem.rotation = 0
                        }
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                visible: text.length > 0
                text: view.refreshError
                textFormat: Text.PlainText
                color: Theme.errorColor
                wrapMode: Text.Wrap
            }
            ScrollView {
                id: packagesScrollView
                contentWidth: availableWidth
                Layout.fillWidth: true
                Layout.fillHeight: true
                ColumnLayout {
                    width: packagesScrollView.width
                    spacing: 0
                    Label {
                        text: qsTr("No package")
                        ThemedItem.foregroundLevel: SVS.FL_Secondary
                        Layout.alignment: Qt.AlignHCenter
                        visible: !view.refreshing && view.refreshError.length === 0 && packageCollectionRepeater.count === 0
                    }
                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        Layout.rightMargin: 8
                        Repeater {
                            id: packageCollectionRepeater
                            model: packageListProxyModel
                            delegate: PackageCard {
                                repeater: packageCollectionRepeater
                            }
                        }
                    }
                }
            }
        }
    }
    component PackageDetailsView: Pane {
        id: packageDetailsPane
        required property bool active
        ThemedItem.backgroundLevel: view.ThemedItem.backgroundLevel
        topPadding: 16
        Loader {
            active: packageDetailsPane.active && view.currentPackageRow >= 0
            anchors.fill: parent
            sourceComponent: view.detailsReady ? detailsComponent : detailsStatusComponent
        }
        Component {
            id: detailsComponent
            PackageDetailsPaneContent {
                index: view.currentPackageRow
                modelData: packageListProxyModel.packageData(index)
                availableWidth: packageDetailsPane.width
            }
        }
        Component {
            id: detailsStatusComponent
            ColumnLayout {
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 16
                    ToolButton {
                        text: qsTr("Back")
                        icon.source: "image://fluent-system-icons/arrow_left?size=24"
                        display: AbstractButton.IconOnly
                        visible: !view.useSplitView
                        onClicked: view.currentIndex = packageListProxyModel.invalidIndex()
                    }
                    BusyIndicator {
                        running: view.detailError.length === 0
                        visible: running
                    }
                    Label {
                        Layout.fillWidth: true
                        text: view.detailError
                        visible: text.length > 0
                        textFormat: Text.PlainText
                        color: Theme.errorColor
                        wrapMode: Text.Wrap
                    }
                    Button {
                        visible: view.detailError.length > 0
                        enabled: !view.refreshing && !view.uninstalling && !view.installing
                        text: qsTr("Refresh")
                        onClicked: view.detailRetryRequested()
                    }
                    Button {
                        visible: view.detailError.length > 0
                        enabled: view.canUninstall && !view.refreshing && !view.uninstalling && !view.installing
                        text: qsTr("Uninstall")
                        onClicked: view.uninstallRequested(view.currentPackageRow)
                    }
                }
                Item {
                    Layout.fillHeight: true
                }
            }
        }
    }

    StackView {
        id: stackView
        visible: !view.useSplitView
        anchors.fill: parent
        initialItem: PackageListView {
        }
        readonly property Item detailsItem: PackageDetailsView {
            active: !view.useSplitView
        }
        readonly property bool hasDetailPage: !view.useSplitView && view.currentPackageRow >= 0
        onHasDetailPageChanged: () => {
            if (hasDetailPage) {
                push(detailsItem)
            } else if (depth > 1) {
                pop()
            }
        }
    }

    SplitView {
        id: splitView
        visible: view.useSplitView
        anchors.fill: parent
        PackageListView {
            SplitView.fillHeight: true
            SplitView.preferredWidth: view.navigationWidth
            onWidthChanged: () => {
                if (view.useSplitView)
                    GlobalHelper.setProperty(view, "navigationWidth", width)
            }
        }
        PackageDetailsView {
            active: view.useSplitView
            SplitView.fillHeight: true
        }
    }
}
