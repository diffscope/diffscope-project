// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import DiffScope.UIShell
import DiffScope.DspxModel as DspxModel
import DiffScope.SingerCatalog

PropertyEditorGroupBox {
    id: groupBox
    required property ProjectWindowInterface windowHandle
    required property QtObject propertyMapper

    readonly property QtObject selectionModel:
        windowHandle?.projectDocumentContext.document.selectionModel ?? null
    readonly property QtObject anchorNodeSequence:
        selectionModel?.anchorNodeSelectionModel.anchorNodeSequenceWithSelectedItems ?? null
    readonly property QtObject parameter: anchorNodeSequence?.parameter ?? null
    readonly property QtObject parameterMap: parameter?.parameterMap ?? null
    readonly property QtObject singingClip: parameterMap?.singingClip ?? null
    readonly property string parameterId: {
        const map = parameterMap
        if (!map || !parameter)
            return ""
        for (const key of map.keys) {
            if (map.item(key) === parameter)
                return key
        }
        return ""
    }
    property int transactionId: 0

    title: qsTr("Parameter Anchor")

    function beginTransaction(): bool {
        transactionId = windowHandle.projectDocumentContext.document.transactionController.beginTransaction()
        if (!transactionId) {
            console.warn("The parameter anchor edit transaction could not be started.")
            windowHandle.sendOperationConflictNotification()
        }
        return transactionId !== 0
    }

    function commitTransaction() {
        if (!transactionId)
            return
        windowHandle.projectDocumentContext.document.transactionController.commitTransaction(
            transactionId, qsTr("Editing %Ln parameter anchor(s)", "", selectionModel?.selectedCount ?? 0))
        transactionId = 0
    }

    Component.onDestruction: {
        if (transactionId)
            windowHandle?.projectDocumentContext?.document?.transactionController?.abortTransaction(transactionId)
    }

    ParameterInfoProvider {
        id: parameterInfoProvider
        registry: CoreInterface.singerRegistry
        architectureId: groupBox.singingClip?.sources?.category ?? ""
        parameterId: groupBox.parameterId
        transform: groupBox.anchorNodeSequence?.role === DspxModel.AnchorNodeSequence.Transform
    }

    ColumnLayout {
        width: parent.width

        RowLayout {
            Layout.fillWidth: true
            visible: !parameterInfoProvider.exists
            IconImage {
                source: "image://fluent-system-icons/warning"
                sourceSize: Qt.size(16, 16)
                color: Theme.foregroundPrimaryColor
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("The selected parameter is not registered for this singer architecture.")
                wrapMode: Text.Wrap
            }
        }

        FormGroup {
            Layout.fillWidth: true
            label: qsTr("Position")
            columnItem: TextField {
                text: groupBox.propertyMapper?.position === undefined ? "" :
                    GlobalHelper.musicTimelineTextFromValue(
                        groupBox.windowHandle?.projectTimeline.musicTimeline ?? null,
                        groupBox.propertyMapper.position, 1, 1, 3)
                readOnly: true
                ThemedItem.flat: true
            }
        }

        FormGroup {
            Layout.fillWidth: true
            label: qsTr("Value")
            columnItem: DoubleSpinBox {
                id: valueSpinBox
                readonly property var parameterInfo: parameterInfoProvider.exists ? parameterInfoProvider.info : null
                readonly property var normalizedValue: parameterInfoProvider.valueFromDspx(
                    groupBox.propertyMapper?.value)
                readonly property var displayValue: normalizedValue === undefined || normalizedValue === null
                    ? undefined : parameterInfo?.invokeToDisplayValue(normalizedValue)
                readonly property double normalizedModelStep: parameterInfoProvider.valueFromDspx(1)
                readonly property var zeroEndpoint: spinBoxEndpoint(0.0, normalizedModelStep)
                readonly property var oneEndpoint: spinBoxEndpoint(1.0, 1.0 - normalizedModelStep)
                readonly property double modelValue: displayValue === undefined
                    ? from : Math.max(from, Math.min(to, displayValue))

                enabled: parameterInfoProvider.exists
                decimals: 3
                from: Math.min(zeroEndpoint.bound, oneEndpoint.bound)
                to: Math.max(zeroEndpoint.bound, oneEndpoint.bound)
                value: modelValue
                stepSize: 0.001
                contentItem.visible: displayValue !== undefined

                function spinBoxEndpoint(normalizedEndpoint: double, adjacentNormalizedValue: double): var {
                    const info = parameterInfo
                    const display = info?.invokeToDisplayValue(normalizedEndpoint) ?? 0.0
                    if (Number.isFinite(display))
                        return { display: display, bound: display }
                    const adjacentDisplay = info.invokeToDisplayValue(adjacentNormalizedValue)
                    const bound = (Math.round(adjacentDisplay / stepSize) + Math.sign(display)) * stepSize
                    return { display: display, bound: bound }
                }

                function displayValueFromSpinBox(value: double): double {
                    if (!Number.isFinite(zeroEndpoint.display) && Math.abs(value - zeroEndpoint.bound) < stepSize / 2.0)
                        return zeroEndpoint.display
                    if (!Number.isFinite(oneEndpoint.display) && Math.abs(value - oneEndpoint.bound) < stepSize / 2.0)
                        return oneEndpoint.display
                    return value
                }

                textFromValue: function(value, decimals, locale) {
                    const mappedValue = displayValueFromSpinBox(value)
                    if (mappedValue === -Infinity)
                        return "−∞"
                    if (mappedValue === Infinity)
                        return "∞"
                    return Number(mappedValue).toLocaleString(locale, "f", decimals)
                }
                valueFromText: function(text, locale) {
                    const valueText = String(text).trim()
                    if (valueText === "−∞" || valueText === "-∞")
                        return displayValueFromSpinBox(from) === -Infinity ? from : value
                    if (valueText === "∞")
                        return displayValueFromSpinBox(to) === Infinity ? to : value
                    const parsed = Number.fromLocaleString(locale, valueText)
                    return isNaN(parsed) ? 0 : parsed
                }

                onValueModified: {
                    const normalized = parameterInfoProvider.valueFromDisplay(displayValueFromSpinBox(value))
                    if (normalized === undefined || normalized === null)
                        return
                    const continuous = spinBoxHelper.editing
                    if (!continuous)
                        groupBox.beginTransaction()
                    if (!groupBox.transactionId) {
                        GlobalHelper.setProperty(valueSpinBox, "value", modelValue)
                        return
                    }
                    groupBox.propertyMapper.value = parameterInfoProvider.valueToDspx(normalized)
                    if (!continuous)
                        groupBox.commitTransaction()
                }

                SpinBoxPressedHelper {
                    id: spinBoxHelper
                    spinBox: valueSpinBox
                    onPressed: groupBox.beginTransaction()
                    onReleased: groupBox.commitTransaction()
                }
            }
        }

        FormGroup {
            Layout.fillWidth: true
            label: qsTr("Interpolation")
            columnItem: ComboBox {
                id: interpolationCombo
                enabled: parameterInfoProvider.exists
                textRole: "text"
                valueRole: "value"
                model: [
                    { text: qsTr("None"), value: DspxModel.AnchorNode.None },
                    { text: qsTr("Linear"), value: DspxModel.AnchorNode.Linear },
                    { text: qsTr("Hermite"), value: DspxModel.AnchorNode.Hermite }
                ]
                Component.onCompleted: currentValue = Qt.binding(() => groupBox.propertyMapper?.interpolationMode)
                onActivated: index => {
                    if (!groupBox.beginTransaction()) {
                        GlobalHelper.setProperty(interpolationCombo, "currentValue", groupBox.propertyMapper?.interpolationMode)
                        return
                    }
                    groupBox.propertyMapper.interpolationMode = valueAt(index)
                    groupBox.commitTransaction()
                }
            }
        }
    }
}
