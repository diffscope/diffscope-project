// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include <stdexcept>

#include <QSignalSpy>
#include <QTest>

#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>
#include <dspxproject/Document.h>
#include <transactional/TransactionController.h>

using DspxProject::Document;
using Core::TransactionController;

class DocumentBatchTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void nestedBatches() {
        Document document;
        auto *controller = document.transactionController();
        QCOMPARE(document.beginBatch(), Document::BatchId::Invalid);
        QVERIFY(!document.applyBatch(Document::BatchId::Invalid));
        QVERIFY(!document.discardBatch(Document::BatchId::Invalid));
        const auto transaction = controller->beginTransaction();
        QVERIFY(transaction != TransactionController::TransactionId::Invalid);
        auto *note = document.model()->createNote();
        QSignalSpy spy(note, &dspx::Note::lyricChanged);
        const auto original = note->lyric();
        const auto outer = document.beginBatch();
        QVERIFY(outer != Document::BatchId::Invalid);
        note->setLyric(QStringLiteral("a"));
        const auto inner = document.beginBatch();
        QVERIFY(inner != Document::BatchId::Invalid && inner != outer);
        note->setLyric(QStringLiteral("b"));
        QVERIFY(!document.applyBatch(outer));
        QVERIFY(!document.discardBatch(outer));
        QVERIFY(!controller->commitTransaction(transaction, QStringLiteral("edit")));
        QCOMPARE(note->lyric(), original);
        QCOMPARE(spy.size(), 0);
        QVERIFY(document.applyBatch(inner));
        QCOMPARE(note->lyric(), original);
        const auto discarded = document.beginBatch();
        note->setLyric(QStringLiteral("discarded"));
        QVERIFY(document.discardBatch(discarded));
        QVERIFY(!document.discardBatch(discarded));
        QVERIFY(document.applyBatch(outer));
        QCOMPARE(note->lyric(), QStringLiteral("b"));
        QCOMPARE(spy.size(), 1);
        const auto discardOuter = document.beginBatch();
        note->setLyric(QStringLiteral("c"));
        const auto applyInner = document.beginBatch();
        note->setLyric(QStringLiteral("d"));
        QVERIFY(document.applyBatch(applyInner));
        QVERIFY(document.discardBatch(discardOuter));
        QCOMPARE(note->lyric(), QStringLiteral("b"));
        QCOMPARE(spy.size(), 1);
        QVERIFY(controller->commitTransaction(transaction, QStringLiteral("edit")));
        QVERIFY(!document.applyBatch(outer));
        QCOMPARE(document.beginBatch(), Document::BatchId::Invalid);
    }

    void documentOwnershipAndAbort() {
        Document first;
        Document second;
        auto *firstController = first.transactionController();
        auto *secondController = second.transactionController();
        const auto firstTransaction = firstController->beginTransaction();
        const auto secondTransaction = secondController->beginTransaction();
        const auto firstBatch = first.beginBatch();
        const auto secondBatch = second.beginBatch();
        QVERIFY(firstBatch != Document::BatchId::Invalid && secondBatch != Document::BatchId::Invalid);
        QVERIFY(firstBatch != secondBatch);
        QVERIFY(!first.applyBatch(secondBatch));
        QVERIFY(!second.discardBatch(firstBatch));
        QVERIFY(firstController->abortTransaction(firstTransaction));
        QVERIFY(!first.applyBatch(firstBatch));
        QVERIFY(second.discardBatch(secondBatch));
        QVERIFY(secondController->abortTransaction(secondTransaction));
        const auto next = firstController->beginTransaction();
        const auto nextBatch = first.beginBatch();
        QVERIFY(nextBatch != Document::BatchId::Invalid && nextBatch != firstBatch);
        QVERIFY(!first.discardBatch(firstBatch));
        QVERIFY(firstController->abortTransaction(next));
    }

    void scopedBatchAndApplyFailure() {
        Document document;
        auto *controller = document.transactionController();
        const auto transaction = controller->beginTransaction();
        auto *note = document.model()->createNote();
        const auto original = note->lyric();
        QVERIFY(!document.beginScopedBatch([&] {
            note->setLyric(QStringLiteral("discarded"));
            return false;
        }));
        QCOMPARE(note->lyric(), original);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, document.beginScopedBatch([&]() -> bool {
            note->setLyric(QStringLiteral("discarded"));
            throw std::runtime_error("callback failed");
        }));
        QCOMPARE(note->lyric(), original);
        QVERIFY(document.beginScopedBatch([&] {
            note->setLyric(QStringLiteral("written"));
            return true;
        }));
        QCOMPARE(note->lyric(), QStringLiteral("written"));
        const auto batch = document.beginBatch();
        note->setLyric(QStringLiteral("will roll back"));
        note->setKeyNumber(-1);
        QVERIFY(!document.applyBatch(batch));
        QVERIFY(!controller->commitTransaction(transaction, QStringLiteral("failed")));
        QVERIFY(!document.discardBatch(batch));
        QVERIFY(controller->abortTransaction(transaction));
        QVERIFY(controller->canBeginTransaction());
    }

    void autoCommitWaitsForBatch() {
        Document document;
        auto *controller = document.transactionController();
        const auto transaction = controller->beginAutoCommitTransaction(1, QStringLiteral("edit"));
        QVERIFY(transaction != TransactionController::TransactionId::Invalid);
        auto *note = document.model()->createNote();
        const auto batch = document.beginBatch();
        QVERIFY(batch != Document::BatchId::Invalid);
        note->setLyric(QStringLiteral("a"));
        QTest::qWait(20);
        QVERIFY(controller->isTransactionActive());
        QVERIFY(!controller->canBeginTransaction());
        QVERIFY(!controller->canMoveCurrentStep());
        const auto signalConnection = connect(note, &dspx::Note::lyricChanged, this, [&] {
            QVERIFY(!controller->commitTransaction(transaction, QStringLiteral("reentrant")));
            QVERIFY(!controller->abortTransaction(transaction));
            QCOMPARE(document.beginBatch(), Document::BatchId::Invalid);
        });
        QVERIFY(document.applyBatch(batch));
        disconnect(signalConnection);
        QTRY_VERIFY(!controller->isTransactionActive());
        QCOMPARE(note->lyric(), QStringLiteral("a"));
    }

    void singleNoteMoveAndCopyUseBatch() {
        using DspxProject::NoteMoveMode;
        using DspxProject::NoteMoveResult;
        Document document;
        auto *controller = document.transactionController();
        auto *model = document.model();
        auto transaction = controller->beginTransaction();
        QVERIFY(transaction != TransactionController::TransactionId::Invalid);
        auto *track = model->createTrack();
        QVERIFY(model->tracks()->insertItem(0, track));
        auto *clip = model->createSingingClip();
        clip->setClipLength(4800);
        QVERIFY(track->clips()->insertItem(clip));
        auto *note = model->createNote();
        note->setPosition(0);
        note->setLength(240);
        note->setKeyNumber(60);
        QVERIFY(clip->notes()->insertItem(note));
        QVERIFY(controller->commitTransaction(transaction, QStringLiteral("initialize")));

        int moves = 0;
        const auto connection = connect(note, &dspx::Note::positionChanged, this, [&] {
            QCOMPARE(document.beginBatch(), Document::BatchId::Invalid);
            ++moves;
        });
        transaction = controller->beginTransaction();
        QCOMPARE(document.moveNotes({{.note = note, .position = 480}}, NoteMoveMode::Move, false), NoteMoveResult::Changed);
        QCOMPARE(note->position(), 480);
        QCOMPARE(moves, 1);
        QVERIFY(controller->commitTransaction(transaction, QStringLiteral("move")));

        transaction = controller->beginTransaction();
        QCOMPARE(document.moveNotes({{.note = note, .position = 960, .keyNumber = 61}}, NoteMoveMode::CopyAndMove, false), NoteMoveResult::Changed);
        QCOMPARE(moves, 2);
        QCOMPARE(clip->notes()->size(), 2);
        QCOMPARE(note->position(), 960);
        QCOMPARE(note->keyNumber(), 61);
        auto *copy = clip->notes()->firstItem();
        QVERIFY(copy != note);
        QCOMPARE(copy->position(), 480);
        QCOMPARE(copy->length(), 240);
        QCOMPARE(copy->keyNumber(), 60);
        QVERIFY(controller->commitTransaction(transaction, QStringLiteral("copy and move")));
        disconnect(connection);
    }
    void nonUndoableBatch() {
        Document document;
        auto *controller = document.transactionController();
        dspx::Note *note = nullptr;
        QVERIFY(document.withNonUndoableTransaction([&] {
            if (!document.hasActiveModelTransaction() || controller->canBeginTransaction() || controller->canAcquireReadLock())
                return false;
            note = document.model()->createNote();
            return document.beginScopedBatch([&] {
                note->setLyric(QStringLiteral("a"));
                return true;
            });
        }));
        QVERIFY(!document.hasActiveModelTransaction());
        QCOMPARE(controller->totalSteps(), 0);
        QCOMPARE(note->lyric(), QStringLiteral("a"));
    }
};

QTEST_GUILESS_MAIN(DocumentBatchTest)
#include "tst_DocumentBatch.moc"
