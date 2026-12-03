/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later

    Unit tests for what an incremental folder delta means for the local collections.
*/

#include "graphfoldertree.h"

#include <QTest>

#include <algorithm>

using namespace Akonadi;

namespace
{
Collection local(Collection::Id id, const QString &rid, const Collection &parent)
{
    Collection col(id);
    col.setRemoteId(rid);
    col.setName(rid);
    col.setParentCollection(parent);
    return col;
}

Collection remote(const QString &rid, const QString &parentRid, const QString &name = QString())
{
    Collection col;
    col.setRemoteId(rid);
    col.setName(name.isEmpty() ? rid : name);
    Collection parent;
    parent.setRemoteId(parentRid);
    col.setParentCollection(parent);
    return col;
}

Collection tombstone(const QString &rid)
{
    Collection col;
    col.setRemoteId(rid);
    return col;
}

QList<Collection::Id> ids(const Collection::List &cols)
{
    QList<Collection::Id> out;
    for (const Collection &col : cols) {
        out.append(col.id());
    }
    std::sort(out.begin(), out.end());
    return out;
}
}

class GraphFolderTreeTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void shouldMoveAFolderThatMovedToAnotherParent()
    {
        // "Schule" (with a subfolder) moved from the top under "Archiv".
        const Collection root = local(1, QStringLiteral("root"), Collection::root());
        const Collection archive = local(2, QStringLiteral("archive"), root);
        const Collection school = local(3, QStringLiteral("school"), root);
        const Collection teachers = local(4, QStringLiteral("teachers"), school);

        const auto plan = planFolderTree({root, archive, school, teachers}, {remote(QStringLiteral("school"), QStringLiteral("archive"))}, {});

        QCOMPARE(plan.moves.size(), 1);
        QCOMPARE(plan.moves.at(0).first.id(), school.id());
        QCOMPARE(plan.moves.at(0).second.id(), archive.id());
        QVERIFY(plan.removed.isEmpty());
    }

    void shouldMoveAFolderThatWasRenamedAndMoved()
    {
        // "01 - Hausbau" became "Hausbau" under "Archiv": moved here, renamed by the sync.
        const Collection root = local(1, QStringLiteral("root"), Collection::root());
        const Collection archive = local(2, QStringLiteral("archive"), root);
        const Collection house = local(3, QStringLiteral("house"), root);

        const auto plan = planFolderTree({root, archive, house}, {remote(QStringLiteral("house"), QStringLiteral("archive"), QStringLiteral("Hausbau"))}, {});

        QCOMPARE(plan.moves.size(), 1);
        QCOMPARE(plan.moves.at(0).first.id(), house.id());
        QCOMPARE(plan.moves.at(0).second.id(), archive.id());
    }

    void shouldLeaveAFolderThatStaysWhereItIs()
    {
        const Collection root = local(1, QStringLiteral("root"), Collection::root());
        const Collection inbox = local(2, QStringLiteral("inbox"), root);

        const auto plan = planFolderTree({root, inbox}, {remote(QStringLiteral("inbox"), QStringLiteral("root"), QStringLiteral("Renamed"))}, {});

        QVERIFY(plan.moves.isEmpty());
        QVERIFY(plan.removed.isEmpty());
    }

    void shouldLeaveANewFolderToTheSync()
    {
        const Collection root = local(1, QStringLiteral("root"), Collection::root());

        const auto plan = planFolderTree({root}, {remote(QStringLiteral("new"), QStringLiteral("root"))}, {});

        QVERIFY(plan.moves.isEmpty());
        QVERIFY(plan.removed.isEmpty());
    }

    void shouldDropAMovedFolderWhoseNewParentIsNotHereYet()
    {
        // Moved under a folder made in the same delta: the old copy goes, the sync makes
        // the folder again under its new parent.
        const Collection root = local(1, QStringLiteral("root"), Collection::root());
        const Collection school = local(3, QStringLiteral("school"), root);

        const auto plan =
            planFolderTree({root, school},
                           {remote(QStringLiteral("archive"), QStringLiteral("root")), remote(QStringLiteral("school"), QStringLiteral("archive"))},
                           {});

        QVERIFY(plan.moves.isEmpty());
        QCOMPARE(ids(plan.removed), QList<Collection::Id>{school.id()});
    }

    void shouldRemoveEveryCopyOfARemovedFolder()
    {
        // An earlier sync left the same folder twice; the server removed it: both go,
        // not only the one that happened to be read last.
        const Collection root = local(1, QStringLiteral("root"), Collection::root());
        const Collection archive = local(2, QStringLiteral("archive"), root);
        const Collection ghost = local(3, QStringLiteral("school"), root);
        const Collection copy = local(4, QStringLiteral("school"), archive);

        const auto plan = planFolderTree({root, archive, ghost, copy}, {}, {tombstone(QStringLiteral("school")), tombstone(QStringLiteral("gone"))});

        QCOMPARE(ids(plan.removed), (QList<Collection::Id>{ghost.id(), copy.id()}));
    }

    void shouldKeepOneCopyOfAChangedFolder()
    {
        // The copy under the right parent stays; the one left behind goes.
        const Collection root = local(1, QStringLiteral("root"), Collection::root());
        const Collection archive = local(2, QStringLiteral("archive"), root);
        const Collection ghost = local(3, QStringLiteral("school"), root);
        const Collection copy = local(4, QStringLiteral("school"), archive);

        const auto plan = planFolderTree({root, archive, ghost, copy}, {remote(QStringLiteral("school"), QStringLiteral("archive"))}, {});

        QVERIFY(plan.moves.isEmpty());
        QCOMPARE(ids(plan.removed), QList<Collection::Id>{ghost.id()});
    }
};

QTEST_GUILESS_MAIN(GraphFolderTreeTest)

#include "graphfoldertreetest.moc"
