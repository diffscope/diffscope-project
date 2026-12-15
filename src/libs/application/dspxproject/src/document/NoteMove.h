// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_DSPXPROJECT_NOTEMOVE_H
#define DIFFSCOPE_DSPXPROJECT_NOTEMOVE_H

#include <optional>

#include <QList>
#include <QVariant>

namespace dspx {
    class Note;
    class SingingClip;
}

namespace DspxProject {

    enum class NoteMoveMode {
        Move,
        CopyAndMove,
    };

    /** Specifies target values. Positions use clip content ticks. Omitted fields retain their current values. */
    struct NoteMove {
        dspx::Note *note{};
        std::optional<int> position;
        std::optional<int> keyNumber;
        std::optional<int> length;
    };

    enum class NoteMoveResult {
        Changed,
        NoChange,
        InvalidInput,
        PositionOutOfRange,
        KeyNumberOutOfRange,
        LengthOutOfRange,
        TransactionConflict,
        WriteFailed,
    };

    /** Replacement samples on the clip's free edited pitch grid. Invalid variants clear samples. */
    struct EditedPitchPatch {
        dspx::SingingClip *clip{};
        int firstIndex{};
        QList<QVariant> values;
    };

}

#endif // DIFFSCOPE_DSPXPROJECT_NOTEMOVE_H
