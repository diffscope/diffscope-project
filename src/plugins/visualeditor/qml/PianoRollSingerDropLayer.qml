// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQuick

SingerDropArea {
    windowHandle: ViewLayer.windowHandle
    singingClip: ViewLayer.pianoRollPanelInterface?.editingClip ?? null
}
