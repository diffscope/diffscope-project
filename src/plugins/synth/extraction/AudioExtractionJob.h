// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_AUDIOEXTRACTIONJOB_H
#define DIFFSCOPE_SYNTH_AUDIOEXTRACTIONJOB_H

#include <QJsonValue>
#include <QObject>
#include <QScopedPointer>
#include <QString>

#include <synth/AudioExtractionTypes.h>
#include <synth/synthglobal.h>

namespace Synth {

    class AudioExtractionJobPrivate;
    class AudioExtractionService;

    class SYNTH_EXPORT AudioExtractionJob : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(AudioExtractionJob)
        Q_PROPERTY(Synth::AudioExtractionType type READ type CONSTANT)
        Q_PROPERTY(bool running READ isRunning NOTIFY progressChanged)
        Q_PROPERTY(bool finished READ isFinished NOTIFY finished)
        Q_PROPERTY(bool canceled READ isCanceled NOTIFY progressChanged)
        Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
        Q_PROPERTY(bool progressDeterminate READ isProgressDeterminate NOTIFY progressChanged)
        Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY finished)
        Q_PROPERTY(QJsonValue errorPayload READ errorPayload NOTIFY finished)

    public:
        ~AudioExtractionJob() override;

        AudioExtractionType type() const;
        AudioExtractorInfo extractor() const;
        bool isRunning() const;
        bool isFinished() const;
        bool isCanceled() const;
        double progress() const;
        bool isProgressDeterminate() const;
        QString errorMessage() const;
        QJsonValue errorPayload() const;
        const AudioExtractionResult &result() const;

        Q_INVOKABLE void cancel();

    Q_SIGNALS:
        void progressChanged();
        void finished();

    private:
        friend class AudioExtractionService;

        explicit AudioExtractionJob(AudioExtractionType type, const AudioExtractorInfo &extractor,
                                    const AudioExtractionInput &input, const AudioSeparationOptions &separation,
                                    QObject *parent = nullptr);

        QScopedPointer<AudioExtractionJobPrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_SYNTH_AUDIOEXTRACTIONJOB_H
