// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_DSPXPROJECT_EDITEDPITCHMOVE_P_H
#define DIFFSCOPE_DSPXPROJECT_EDITEDPITCHMOVE_P_H

#include <dspxproject/NoteMove.h>

namespace SVS {
    class MusicTimeline;
}

namespace DspxProject {

    struct ResolvedNoteMove {
        dspx::Note *note{};
        int position{};
        int keyNumber{};
        int length{};
    };

    QList<EditedPitchPatch> planEditedPitchMove(dspx::SingingClip *clip, const QList<ResolvedNoteMove> &moves, bool copy, const SVS::MusicTimeline &timeline);
    bool applyEditedPitchMove(const QList<EditedPitchPatch> &patches);

}

#endif // DIFFSCOPE_DSPXPROJECT_EDITEDPITCHMOVE_P_H
