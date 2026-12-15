// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "EditedPitchMove_p.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

#include <QHash>
#include <QMap>
#include <QtMath>

#include <SVSCraftCore/MusicTime.h>
#include <SVSCraftCore/MusicTimeline.h>

#include <dspxmodelORM/FreeValueDataArray.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/Parameter.h>
#include <dspxmodelORM/ParameterMap.h>
#include <dspxmodelORM/Phoneme.h>
#include <dspxmodelORM/PhonemeSequence.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxproject/ClipboardData.h>
#include <dspxproject/private/FreeParameterResampling_p.h>
#include <singercatalog/ArchitectureInfo.h>

namespace DspxProject {

    namespace {
        constexpr int step = dspx::FreeValueDataArray::step();
        using Offset = std::pair<int, int>;

        struct Span {
            int start{};
            int end{};
            std::optional<Offset> offset;
        };

        struct Event {
            std::optional<Offset> offset;
            int count{};
        };

        struct NoteTiming {
            int onset{};
            int start{};
            int end{};
            bool rest{};
            std::optional<int> trimAt;
            std::optional<Offset> offset;
        };

        struct Anticipation {
            int start{};
            int end{};
            Offset offset;
            double millisecondsShift{};
        };

        struct Transfer {
            int sourceStart{};
            int sourceEnd{};
            int targetStart{};
            int targetEnd{};
            Offset offset;
            std::optional<double> millisecondsShift;
        };

        struct PitchTime {
            const SVS::MusicTimeline &timeline;
            int clipOrigin{};
            double lastMilliseconds{};

            PitchTime(const SVS::MusicTimeline &timeline, int clipOrigin)
                : timeline(timeline), clipOrigin(clipOrigin),
                  lastMilliseconds(timeline.create(0, 0, std::numeric_limits<int>::max()).millisecond()) {
            }

            double millisecondsAt(double tick) const {
                const double projectTick = clipOrigin + tick;
                const int wholeTick = static_cast<int>(std::clamp(projectTick, 0.0, static_cast<double>(std::numeric_limits<int>::max())));
                const double milliseconds = timeline.create(0, 0, wholeTick).millisecond();
                return milliseconds + (projectTick - wholeTick) * millisecondsPerTick(wholeTick);
            }

            double tickAt(double milliseconds) const {
                if (milliseconds < 0)
                    return milliseconds / millisecondsPerTick(0) - clipOrigin;

                const int lastTick = std::numeric_limits<int>::max();
                const int nearest = milliseconds >= lastMilliseconds ? lastTick : timeline.create(milliseconds).totalTick();
                const double difference = milliseconds - timeline.create(0, 0, nearest).millisecond();
                const int tempoTick = difference < 0 && nearest > 0 ? nearest - 1 : nearest;
                return static_cast<double>(nearest) - clipOrigin + difference / millisecondsPerTick(tempoTick);
            }

            double millisecondsPerTick(int projectTick) const {
                return 60000.0 / (timeline.ticksPerQuarterNote() * timeline.tempoAt(projectTick));
            }
        };

        using Events = QMap<int, QList<Event>>;

        void addSpan(Events &events, int start, int end, std::optional<Offset> offset = {}) {
            if (start < end) {
                events[start].append({offset, 1});
                events[end].append({offset, -1});
            }
        }

        QList<Span> partition(const Events &events) {
            QList<Span> spans;
            QMap<Offset, int> active;
            int protectedCount = 0;
            int start = 0;
            for (auto it = events.cbegin(); it != events.cend(); ++it) {
                const int end = it.key();
                if (start < end && (protectedCount || !active.isEmpty())) {
                    const auto offset = !protectedCount && active.size() == 1
                        ? std::optional(active.firstKey()) : std::nullopt;
                    if (!spans.isEmpty() && spans.back().end == start && spans.back().offset == offset)
                        spans.back().end = end;
                    else
                        spans.append({start, end, offset});
                }
                for (const auto &event : it.value()) {
                    if (event.offset) {
                        auto &count = active[*event.offset];
                        count += event.count;
                        if (count == 0)
                            active.remove(*event.offset);
                    } else {
                        protectedCount += event.count;
                    }
                }
                start = end;
            }
            return spans;
        }

        int ceilIndex(int tick) {
            return tick / step + (tick % step != 0);
        }

        int ceilTick(double tick, int minimum, int maximum) {
            const double bounded = std::clamp(tick, static_cast<double>(minimum), static_cast<double>(maximum));
            const double nearest = std::round(bounded);
            return static_cast<int>(std::abs(bounded - nearest) < 1e-6 ? nearest : std::ceil(bounded));
        }

        bool isRest(const dspx::Note *note) {
            auto pronunciation = note->editedPronunciation();
            if (pronunciation.isEmpty())
                pronunciation = note->originalPronunciation();
            if (pronunciation.isEmpty())
                pronunciation = note->lyric();
            return pronunciation == QStringLiteral("SP") || pronunciation == QStringLiteral("AP");
        }

        int articulationStart(const dspx::Note *note, int onset, int end, const PitchTime &time) {
            if (note->lyric() == QStringLiteral("-"))
                return onset;
            const auto *edited = note->editedPhonemes();
            const auto *phonemes = edited->size() ? edited : note->originalPhonemes();
            const auto *first = phonemes->firstItem();
            if (!first || !first->start() || onset == end)
                return onset;

            const double tick = time.tickAt(time.millisecondsAt(onset) + first->start());
            const int start = qRound(std::clamp(tick, 0.0, static_cast<double>(end)));
            return start < end ? start : onset;
        }

        NoteTiming timingForNote(const dspx::Note *note, int onset, int length, const PitchTime &time) {
            const int end = onset + std::min(length, std::numeric_limits<int>::max() - onset);
            const bool rest = isRest(note);
            return {onset, rest ? onset : articulationStart(note, onset, end, time), end, rest, {}, {}};
        }

        Events articulationEvents(QList<NoteTiming> &notes) {
            notes.removeIf([](const NoteTiming &note) { return note.start >= note.end; });
            std::ranges::stable_sort(notes, {}, &NoteTiming::onset);
            Events events;
            for (qsizetype index = 0; index < notes.size(); ++index) {
                auto &note = notes[index];
                if (index + 1 < notes.size()) {
                    const auto &next = notes.at(index + 1);
                    // A following phoneme can take over before the preceding note ends.
                    if (note.end <= next.onset && next.start > note.start &&
                        (next.start < note.end || (!note.rest && note.end == next.onset))) {
                        note.end = next.start;
                    }
                }
                const int end = std::clamp(note.trimAt.value_or(note.end), note.start, std::max(note.start, note.end));
                addSpan(events, note.start, end, note.offset);
                addSpan(events, end, note.end);
            }
            return events;
        }

        QList<Span> pitchRanges(const QList<QVariant> &values, const QList<Span> &noteRanges) {
            QList<Span> ranges;
            const auto append = [&ranges](int start, int end, std::optional<Offset> offset) {
                if (start >= end)
                    return;
                if (!ranges.isEmpty() && ranges.back().end == start && ranges.back().offset == offset)
                    ranges.back().end = end;
                else
                    ranges.append({start, end, offset});
            };
            const int count = static_cast<int>(std::min<qsizetype>(values.size(), std::numeric_limits<int>::max() / step + 1));
            auto first = noteRanges.cbegin();
            for (int index = 0; index < count;) {
                if (!values.at(index).isValid()) {
                    ++index;
                    continue;
                }
                const int start = index * step;
                do {
                    ++index;
                } while (index < count && values.at(index).isValid());
                const int end = (index - 1) * step + 1;

                while (first != noteRanges.cend() && first->end <= start)
                    ++first;
                if (first == noteRanges.cend())
                    break;
                auto last = first;
                while (last != noteRanges.cend() && last->start < end)
                    ++last;
                if (first == last)
                    continue;

                // TODO: Refine pitch ownership at transitions shared by notes with different moves.
                int previousEnd = start;
                auto previousOffset = first->offset;
                for (auto it = first; it != last; ++it) {
                    const int rangeStart = std::max(start, it->start);
                    const int rangeEnd = std::min(end, it->end);
                    append(previousEnd, rangeStart, previousOffset == it->offset ? previousOffset : std::nullopt);
                    append(rangeStart, rangeEnd, it->offset);
                    previousEnd = rangeEnd;
                    previousOffset = it->offset;
                }
                append(previousEnd, end, previousOffset);
            }
            return ranges;
        }

        dspx::FreeValueDataArray *editedPitch(dspx::SingingClip *clip) {
            auto *parameter = clip->parameters()->item(QStringLiteral("pitch"));
            return parameter ? parameter->freeEdited() : nullptr;
        }
    }

    QList<EditedPitchPatch> planEditedPitchMove(dspx::SingingClip *clip, const QList<ResolvedNoteMove> &moves, bool copy, const SVS::MusicTimeline &timeline) {
        const auto *array = editedPitch(clip);
        if (!array || !array->size() || std::ranges::none_of(moves, [](const auto &move) {
                return move.position != move.note->position() || move.keyNumber != move.note->keyNumber();
            }))
            return {};

        QHash<const dspx::Note *, ResolvedNoteMove> targets;
        for (const auto &move : moves)
            targets.insert(move.note, move);

        const PitchTime time{timeline, clip->start()};
        QList<NoteTiming> sourceNotes;
        QList<NoteTiming> targetNotes;
        for (auto *note = clip->notes()->firstItem(); note; note = note->nextItem()) {
            auto source = timingForNote(note, note->position(), note->length(), time);
            const auto it = targets.constFind(note);
            auto target = source;
            if (it != targets.cend()) {
                target = timingForNote(note, it->position, it->length, time);
                if (!source.rest && it->length > 0 && note->length() > 0 &&
                    (it->position != source.onset || it->keyNumber != note->keyNumber())) {
                    source.offset = Offset{it->position - source.onset, it->keyNumber - note->keyNumber()};
                    target.offset = source.offset;
                    if (it->length < note->length())
                        source.trimAt = source.onset + std::min(it->length, source.end - source.onset);
                }
            }
            if (copy && it != targets.cend()) {
                auto original = source;
                original.trimAt.reset();
                original.offset.reset();
                targetNotes.append(original);
            }
            sourceNotes.append(source);
            targetNotes.append(target);
        }

        const auto sourceNoteRanges = partition(articulationEvents(sourceNotes));
        auto targetEvents = articulationEvents(targetNotes);
        const auto targetNoteRanges = partition(targetEvents);
        const auto values = array->items();

        QList<Anticipation> anticipations;
        if (timeline.tempi().size() > 1) {
            for (const auto &note : sourceNotes) {
                if (!note.offset || !note.offset->first)
                    continue;
                const int end = std::min({note.onset, note.end, note.trimAt.value_or(note.end)});
                if (note.start < end) {
                    const double shift = time.millisecondsAt(note.onset + note.offset->first) - time.millisecondsAt(note.onset);
                    anticipations.append({note.start, end, *note.offset, shift});
                }
            }
            std::ranges::stable_sort(anticipations, {}, &Anticipation::start);
        }

        QList<Transfer> transfers;
        const auto addTransfer = [&](int start, int end, const Offset &offset, std::optional<double> millisecondsShift = {}) {
            if (start >= end)
                return;
            const auto mapTick = [&](double tick, bool reverse) {
                const int direction = reverse ? -1 : 1;
                return millisecondsShift
                    ? time.tickAt(time.millisecondsAt(tick) + direction * *millisecondsShift)
                    : tick + direction * static_cast<double>(offset.first);
            };
            const int lastTick = std::numeric_limits<int>::max();
            start = ceilTick(mapTick(0, true), start, end);
            end = ceilTick(mapTick(lastTick, true), start, end);
            if (start >= end)
                return;
            const int targetStart = ceilTick(mapTick(start, false), 0, lastTick);
            const int targetEnd = ceilTick(mapTick(end, false), 0, lastTick);
            if (targetStart >= targetEnd)
                return;
            transfers.append({start, end, targetStart, targetEnd, offset, millisecondsShift});
            addSpan(targetEvents, targetStart, targetEnd, offset);
        };

        const auto sourcePitchRanges = pitchRanges(values, sourceNoteRanges);
        auto firstAnticipation = anticipations.cbegin();
        for (const auto &range : sourcePitchRanges) {
            if (!range.offset)
                continue;
            while (firstAnticipation != anticipations.cend() && firstAnticipation->end <= range.start)
                ++firstAnticipation;

            int position = range.start;
            for (auto it = firstAnticipation; it != anticipations.cend() && it->start < range.end; ++it) {
                if (it->offset != range.offset || it->end <= position)
                    continue;
                const int start = std::max(position, it->start);
                const int end = std::min(range.end, it->end);
                addTransfer(position, start, *range.offset);
                addTransfer(start, end, *range.offset, it->millisecondsShift);
                position = end;
            }
            addTransfer(position, range.end, *range.offset);
        }
        if (transfers.isEmpty())
            return {};

        QMap<int, QVariant> changes;
        auto remainingValues = values;
        if (!copy) {
            for (const auto &transfer : transfers) {
                const int first = ceilIndex(transfer.sourceStart);
                const int end = qMin(ceilIndex(transfer.sourceEnd), array->size());
                for (int index = first; index < end; ++index) {
                    if (values.at(index).isValid()) {
                        changes.insert(index, {});
                        remainingValues[index].clear();
                    }
                }
            }
        }
        for (const auto &range : pitchRanges(remainingValues, targetNoteRanges)) {
            if (!range.offset)
                addSpan(targetEvents, range.start, range.end);
        }
        const auto targetsByTime = partition(targetEvents);
        for (const auto &transfer : transfers) {
            const auto [timeShift, keyShift] = transfer.offset;
            const auto data = FreeParameterResampling::capture(array, transfer.sourceStart, transfer.sourceEnd);
            auto target = std::ranges::upper_bound(targetsByTime, transfer.targetStart, {}, &Span::end);
            const int endIndex = ceilIndex(transfer.targetEnd);
            for (int index = ceilIndex(transfer.targetStart); index < endIndex; ++index) {
                const int tick = index * step;
                while (target != targetsByTime.cend() && target->end <= tick)
                    ++target;
                if (target == targetsByTime.cend())
                    break;
                if (target->start > tick || target->offset != transfer.offset)
                    continue;
                const double sourceTick = transfer.millisecondsShift
                    ? time.tickAt(time.millisecondsAt(tick) - *transfer.millisecondsShift)
                    : tick - timeShift;
                const auto value = FreeParameterResampling::sample(data, sourceTick - transfer.sourceStart);
                if (!value.isValid())
                    continue;
                const auto shifted = keyShift
                    ? QVariant(SingerCatalog::ParameterInfo::toDspxModelValue(
                          SingerCatalog::ParameterInfo::fromDspxModelValue(value.toInt()) + keyShift / 128.0))
                    : value;
                changes.insert(index, shifted);
            }
        }

        QList<EditedPitchPatch> patches;
        for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
            if (patches.isEmpty() || patches.back().firstIndex + patches.back().values.size() != it.key())
                patches.append({clip, it.key(), {}});
            patches.back().values.append(it.value());
        }
        return patches;
    }

    bool applyEditedPitchMove(const QList<EditedPitchPatch> &patches) {
        for (const auto &patch : patches) {
            auto *array = editedPitch(patch.clip);
            if (!array)
                return false;
            if (array->size() < patch.firstIndex &&
                !array->splice(array->size(), 0, QList<QVariant>(patch.firstIndex - array->size())))
                return false;
            const int count = std::min(static_cast<int>(patch.values.size()), array->size() - patch.firstIndex);
            if (!array->splice(patch.firstIndex, count, patch.values))
                return false;
        }
        return true;
    }

}
