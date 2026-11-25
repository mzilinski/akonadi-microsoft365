/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later

    Unit tests for the Akonadi mail item -> Graph message mapping.
*/

#include "mail/graphmailhandler.h"

#include <Akonadi/Item>
#include <Akonadi/MessageFlags>
#include <KMime/Message>

#include <QJsonObject>
#include <QTest>

using namespace Akonadi;

class GraphMailHandlerTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void shouldUseRfc822MimeType()
    {
        QCOMPARE(GraphMailHandler::mimeType(), KMime::Message::mimeType());
    }

    void shouldDecideWhatADraftEditMayDo()
    {
        using GraphMailHandler::DraftEdit;
        const auto message = [](bool isDraft, const QString &changeKey) {
            return QJsonObject{{QStringLiteral("isDraft"), isDraft}, {QStringLiteral("changeKey"), changeKey}};
        };
        const QString k1 = QStringLiteral("CK1");
        const QString k2 = QStringLiteral("CK2");
        QVERIFY(GraphMailHandler::draftEdit(message(true, k1), k1) == DraftEdit::Replace);
        QVERIFY(GraphMailHandler::draftEdit(message(true, k2), k1) == DraftEdit::KeepBoth);
        // Cached before the key was kept, or not stated by the server: no change to see.
        QVERIFY(GraphMailHandler::draftEdit(message(true, k2), QString()) == DraftEdit::Replace);
        QVERIFY(GraphMailHandler::draftEdit(message(true, QString()), k1) == DraftEdit::Replace);
        // Received mail is left alone, whatever its key; so is what makes no statement.
        QVERIFY(GraphMailHandler::draftEdit(message(false, k1), k1) == DraftEdit::NotADraft);
        QVERIFY(GraphMailHandler::draftEdit(message(false, k2), k1) == DraftEdit::NotADraft);
        QVERIFY(GraphMailHandler::draftEdit(QJsonObject(), k1) == DraftEdit::NotADraft);
    }

    void shouldMapFlagsToPatchBody()
    {
        Item item;
        item.setFlag(MessageFlags::Seen);
        item.setFlag(MessageFlags::Flagged);

        const QJsonObject body = GraphMailHandler::flagPatchBody(item, {MessageFlags::Seen, MessageFlags::Flagged});
        QCOMPARE(body.value(QLatin1String("isRead")).toBool(), true);
        QCOMPARE(body.value(QLatin1String("flag")).toObject().value(QLatin1String("flagStatus")).toString(), QStringLiteral("flagged"));
    }

    void shouldMapClearedFlagsToPatchBody()
    {
        const Item item;
        const QJsonObject body = GraphMailHandler::flagPatchBody(item, {MessageFlags::Seen, MessageFlags::Flagged});
        QCOMPARE(body.value(QLatin1String("isRead")).toBool(), false);
        QCOMPARE(body.value(QLatin1String("flag")).toObject().value(QLatin1String("flagStatus")).toString(), QStringLiteral("notFlagged"));
    }

    // Review 2026-11, C5: marking a message read sent "flag" too, and a completed
    // flag (which KDE has no flag for) became notFlagged.
    void shouldSendOnlyTheReadStateWhenOnlyItChanged()
    {
        Item item;
        item.setFlag(MessageFlags::Seen);
        const QJsonObject body = GraphMailHandler::flagPatchBody(item, {MessageFlags::Seen});
        QCOMPARE(body.value(QLatin1String("isRead")).toBool(), true);
        QVERIFY(!body.contains(QLatin1String("flag")));
    }

    void shouldSendOnlyTheFlagWhenOnlyItChanged()
    {
        Item item;
        item.setFlag(MessageFlags::Flagged);
        const QJsonObject body = GraphMailHandler::flagPatchBody(item, {MessageFlags::Flagged});
        QVERIFY(!body.contains(QLatin1String("isRead")));
        QCOMPARE(body.value(QLatin1String("flag")).toObject().value(QLatin1String("flagStatus")).toString(), QStringLiteral("flagged"));
    }

    // Review 2026-11, M2: Graph sends raw MIME without an envelope; Bcc recipients
    // that only the outbox item's AddressAttribute names would get nothing.
    void shouldAddTheEnvelopeBccWhenTheMimeHasNone()
    {
        KMime::Message msg;
        msg.to()->fromUnicodeString(QStringLiteral("to@example.org"));
        GraphMailHandler::addMissingBcc(msg, {QStringLiteral("hidden@example.org"), QStringLiteral("Other <other@example.org>")});
        QCOMPARE(msg.bcc()->addresses().size(), 2);
        QVERIFY(msg.encodedContent().contains("hidden@example.org"));
    }

    void shouldKeepABccTheMimeAlreadyHas()
    {
        KMime::Message msg;
        msg.bcc()->fromUnicodeString(QStringLiteral("kept@example.org"));
        GraphMailHandler::addMissingBcc(msg, {QStringLiteral("hidden@example.org")});
        QCOMPARE(msg.bcc()->addresses().size(), 1);
        QCOMPARE(QString::fromLatin1(msg.bcc()->addresses().first()), QStringLiteral("kept@example.org"));
    }

    void shouldSendNothingForFlagsGraphDoesNotKnow()
    {
        Item item;
        item.setFlag(MessageFlags::Replied);
        QVERIFY(GraphMailHandler::flagPatchBody(item, {MessageFlags::Replied}).isEmpty());
    }

    void shouldEncodeMimeAsBase64()
    {
        auto msg = std::make_shared<KMime::Message>();
        msg->subject()->fromUnicodeString(QStringLiteral("Hello"));
        msg->from()->fromUnicodeString(QStringLiteral("Alice <alice@example.com>"));
        msg->to()->fromUnicodeString(QStringLiteral("Bob <bob@example.com>"));
        msg->contentType()->setMimeType("text/plain");
        msg->setBody("Test body\n");
        msg->assemble();

        Item item;
        item.setMimeType(KMime::Message::mimeType());
        item.setPayload(msg);

        const auto [rawBody, contentType] = GraphMailHandler::createFromMime(item);
        QCOMPARE(contentType, QByteArray("text/plain"));

        const QByteArray mime = QByteArray::fromBase64(rawBody);
        QVERIFY(mime.contains("Subject: Hello"));
        QVERIFY(mime.contains("From: Alice <alice@example.com>"));
        // Graph expects CRLF line endings in the encoded MIME.
        QVERIFY(mime.contains("\r\n"));
    }

    void shouldReadMessageIdOfRawMime()
    {
        const QByteArray mime =
            "From: Alice <alice@example.com>\r\nMessage-ID: <abc.123@example.com>\r\nSubject: Hello\r\n\r\n"
            "Message-ID: <in.the.body@example.com>\r\n";
        QCOMPARE(GraphMailHandler::messageIdOfMime(mime), QStringLiteral("<abc.123@example.com>"));
    }

    void shouldReadMessageIdLikeAParsedMessage()
    {
        // The sent-copy reconciliation compares this with the id of the Akonadi payload.
        auto msg = std::make_shared<KMime::Message>();
        msg->messageID()->from7BitString("<same.form@example.com>");
        msg->subject()->fromUnicodeString(QStringLiteral("Hello"));
        msg->setBody("Test body\n");
        msg->assemble();

        QCOMPARE(GraphMailHandler::messageIdOfMime(msg->encodedContent(KMime::NewlineType::CRLF)), msg->messageID()->asUnicodeString());
    }

    void shouldReturnNoMessageIdWithoutHeader()
    {
        QVERIFY(GraphMailHandler::messageIdOfMime("Subject: Hello\r\n\r\nBody\r\n").isEmpty());
        QVERIFY(GraphMailHandler::messageIdOfMime(QByteArray()).isEmpty());
    }

    void shouldReturnEmptyWithoutPayload()
    {
        const Item item;
        const auto [rawBody, contentType] = GraphMailHandler::createFromMime(item);
        QVERIFY(rawBody.isEmpty());
        QVERIFY(contentType.isEmpty());
    }
};

QTEST_GUILESS_MAIN(GraphMailHandlerTest)

#include "graphmailhandlertest.moc"
