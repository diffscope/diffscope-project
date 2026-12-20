// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_EFFECTSCONTEXT_H
#define DIFFSCOPE_AUDIO_EFFECTSCONTEXT_H

#include <memory>
#include <vector>

#include <QAbstractListModel>

namespace Core {
    class ProjectWindowInterface;
}

namespace dspx {
    class AudioDSP;
    class AudioDSPList;
}

namespace talcs {
    class PositionableMixerAudioSource;
}

namespace Audio {
    class EffectsUnit;
}

namespace Audio::Internal {

    class EffectsChainFilter;

    class EffectsContext : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(bool readingFilterConflict READ readingFilterConflict CONSTANT)

    public:
        enum Role {
            IdRole = Qt::UserRole + 1,
            NameRole,
            EnabledRole,
            KnownRole,
            EditorRole,
            ExpandedRole,
            ErrorRole,
        };

        explicit EffectsContext(Core::ProjectWindowInterface *windowHandle,
                                dspx::AudioDSPList *audioDSPList,
                                talcs::PositionableMixerAudioSource *mixer,
                                QObject *parent = nullptr);
        ~EffectsContext() override;

        bool readingFilterConflict() const;
        dspx::AudioDSPList *audioDSPList() const;

        int rowCount(const QModelIndex &parent = {}) const override;
        QVariant data(const QModelIndex &index, int role) const override;
        QHash<int, QByteArray> roleNames() const override;

        bool addEffect(const QString &id);
        bool removeEffect(int row);
        bool setEffectEnabled(int row, bool enabled);
        bool moveEffect(int row, int offset);
        bool resetEffect(int row);
        void setExpanded(int row, bool expanded);

        void refreshEffects();
        void setEffectsBypassed(bool bypassed);

    private:
        struct Entry;

        Entry *entryAt(int row) const;
        int indexOf(dspx::AudioDSP *item) const;
        void insertEntry(int index, dspx::AudioDSP *item);
        void removeEntries(int index, int count);
        void recreateUnit(Entry &entry);
        void createUnit(Entry &entry, EffectsUnit *existingUnit = nullptr);
        void updateAudioChain();
        void handleUnitUpdated(dspx::AudioDSP *item);
        void restoreUnitState(Entry &entry);

        Core::ProjectWindowInterface *m_windowHandle{};
        dspx::AudioDSPList *m_audioDSPList{};
        talcs::PositionableMixerAudioSource *m_mixer{};
        bool m_readingFilterConflict{};
        bool m_effectsBypassed{};
        std::unique_ptr<EffectsChainFilter> m_filter;
        std::vector<std::unique_ptr<Entry>> m_entries;
        dspx::AudioDSP *m_pendingItem{};
        EffectsUnit *m_pendingUnit{};
    };

}

#endif // DIFFSCOPE_AUDIO_EFFECTSCONTEXT_H
