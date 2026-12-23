// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_CROSSSINGERRESYNTHESIS_H
#define DIFFSCOPE_SYNTH_CROSSSINGERRESYNTHESIS_H

#include <optional>

#include <QJsonValue>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QPointer>
#include <QScopedPointer>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <dspxproject/SourcesSelection.h>
#include <synth/synthglobal.h>

namespace dspx {
    class SingingClip;
}

namespace Synth {

    namespace Internal {
        class SynthesisProjectAddOn;
    }

    class ProjectSynthesisContext;
    class SynthesisPiece;
    class CrossSingerResynthesisJobPrivate;

    struct SYNTH_EXPORT CrossSingerSource {
        enum Mode {
            CurrentClip,
            Custom,
        };

        Mode mode{CurrentClip};
        DspxProject::SourcesSelection selection;

        static CrossSingerSource currentClip() {
            return {CurrentClip, {}};
        }

        static CrossSingerSource custom(const DspxProject::SourcesSelection &selection) {
            return {Custom, selection};
        }

        bool isCurrentClip() const {
            return mode == CurrentClip;
        }

        bool operator==(const CrossSingerSource &other) const;
        bool operator!=(const CrossSingerSource &other) const {
            return !(*this == other);
        }
    };

    struct SYNTH_EXPORT CrossSingerParameterMapping {
        QString targetParameterId;
        CrossSingerSource source;
        QString sourceParameterId;
        QString architectureId;
        QString groupId;
    };

    struct SYNTH_EXPORT CrossSingerResynthesisPlan {
        std::optional<CrossSingerSource> pronunciation;
        std::optional<CrossSingerSource> phoneme;
        std::optional<CrossSingerSource> duration;
        QList<CrossSingerParameterMapping> parameters;
        bool readCache{true};
        bool writeCache{true};
    };

    struct SYNTH_EXPORT CrossSingerResynthesisPreview {
        enum class ErrorCode {
            None,
            InvalidTarget,
            UnavailableSinger,
            DependencyCycle,
            NoRunnableStages,
            TransactionConflict,
        };

        bool ready{};
        ErrorCode errorCode{ErrorCode::None};
        QString error;
        QStringList warnings;
        QList<SynthesisPiece *> pieces;
        int skippedPronunciationNoteCount{};
        int skippedPhonemeNoteCount{};
        int replacedEditedPronunciationNoteCount{};
        int replacedEditedPhonemeNoteCount{};
        QStringList replacedEditedParameters;
        QStringList fallbackParameters;
        QStringList skippedParameters;
        bool automaticDuration{};
    };

    struct SYNTH_EXPORT CrossSingerPieceResult {
        enum Status {
            Succeeded,
            Failed,
            Canceled,
            Skipped,
        };

        QUuid pieceId;
        QPointer<dspx::SingingClip> clip;
        Status status{Skipped};
        bool appliedResults{};
        QString errorMessage;
        QJsonValue errorPayload{QJsonValue::Undefined};
        QString diagnosticFilePath;
    };

    struct SYNTH_EXPORT CrossSingerResynthesisResult {
        bool changed{};
        int succeededPieceCount{};
        int failedPieceCount{};
        int canceledPieceCount{};
        QList<CrossSingerPieceResult> pieces;
    };

    class SYNTH_EXPORT CrossSingerResynthesisJob : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(CrossSingerResynthesisJob)
        Q_PROPERTY(bool running READ isRunning NOTIFY statusChanged)
        Q_PROPERTY(bool finished READ isFinished NOTIFY finished)
        Q_PROPERTY(bool canceled READ isCanceled NOTIFY statusChanged)
        Q_PROPERTY(double progress READ progress NOTIFY statusChanged)
        Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)

    public:
        ~CrossSingerResynthesisJob() override;

        bool isRunning() const;
        bool isFinished() const;
        bool isCanceled() const;
        double progress() const;
        QString statusText() const;
        CrossSingerResynthesisPreview::ErrorCode errorCode() const;
        QString errorMessage() const;
        CrossSingerResynthesisResult result() const;

        Q_INVOKABLE void cancel(bool discardPartialResults = false);

    Q_SIGNALS:
        void statusChanged();
        void finished();

    private:
        friend class ProjectSynthesisContext;
        friend class Internal::SynthesisProjectAddOn;

        explicit CrossSingerResynthesisJob(Internal::SynthesisProjectAddOn *controller,
                                           const QList<SynthesisPiece *> &pieces,
                                           const CrossSingerResynthesisPlan &plan,
                                           QObject *parent = nullptr);

        QScopedPointer<CrossSingerResynthesisJobPrivate> d_ptr;
    };

}

Q_DECLARE_METATYPE(Synth::CrossSingerSource)
Q_DECLARE_METATYPE(Synth::CrossSingerParameterMapping)
Q_DECLARE_METATYPE(Synth::CrossSingerResynthesisPlan)
Q_DECLARE_METATYPE(Synth::CrossSingerResynthesisPreview)
Q_DECLARE_METATYPE(Synth::CrossSingerPieceResult)
Q_DECLARE_METATYPE(Synth::CrossSingerResynthesisResult)

#endif // DIFFSCOPE_SYNTH_CROSSSINGERRESYNTHESIS_H
