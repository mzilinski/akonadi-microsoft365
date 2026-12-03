/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "graphfoldertree.h"

#include <QHash>
#include <QSet>

using namespace Akonadi;

GraphFolderTreePlan planFolderTree(const Collection::List &locals, const Collection::List &changed, const Collection::List &removed)
{
    GraphFolderTreePlan plan;
    QMultiHash<QString, Collection> byRid;
    for (const Collection &col : locals) {
        if (!col.remoteId().isEmpty()) {
            byRid.insert(col.remoteId(), col);
        }
    }
    QSet<Collection::Id> taken; // local collections already planned for
    auto remove = [&plan, &taken](const Collection &col) {
        if (!taken.contains(col.id())) {
            taken.insert(col.id());
            plan.removed.append(col);
        }
    };

    for (const Collection &col : removed) {
        const auto copies = byRid.values(col.remoteId());
        for (const Collection &local : copies) {
            remove(local);
        }
    }

    for (const Collection &remote : changed) {
        const auto copies = byRid.values(remote.remoteId());
        if (copies.isEmpty()) {
            continue; // a new folder: CollectionSync creates it
        }
        const QString parentRid = remote.parentCollection().remoteId();
        // Keep the copy that is already under the right parent, else the first one.
        Collection keep = copies.constFirst();
        for (const Collection &local : copies) {
            if (local.parentCollection().remoteId() == parentRid) {
                keep = local;
                break;
            }
        }
        for (const Collection &local : copies) {
            if (local.id() != keep.id()) {
                remove(local);
            }
        }
        if (taken.contains(keep.id()) || keep.parentCollection().remoteId() == parentRid) {
            continue;
        }
        const auto parents = byRid.values(parentRid);
        if (parents.isEmpty()) {
            // The new parent arrives with this delta: let the folder be made again there.
            remove(keep);
            continue;
        }
        taken.insert(keep.id());
        plan.moves.append({keep, parents.constFirst()});
    }
    return plan;
}
