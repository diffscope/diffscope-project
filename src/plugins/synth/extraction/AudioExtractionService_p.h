// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_AUDIOEXTRACTIONSERVICE_P_H
#define DIFFSCOPE_SYNTH_AUDIOEXTRACTIONSERVICE_P_H

#include <synth/AudioExtractionService.h>

namespace Synth {

    class AudioExtractionServicePrivate {
        Q_DECLARE_PUBLIC(AudioExtractionService)

    public:
        explicit AudioExtractionServicePrivate(AudioExtractionService *q) : q_ptr(q) {}

        AudioExtractionService *q_ptr{};
    };

}

#endif // DIFFSCOPE_SYNTH_AUDIOEXTRACTIONSERVICE_P_H
