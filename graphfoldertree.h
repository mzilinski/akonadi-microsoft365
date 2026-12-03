/*
    SPDX-FileCopyrightText: 2026 Malte Zilinski <malte@zilinski.eu>
    SPDX-License-Identifier: LGPL-2.0-or-later

    What an incremental folder delta means for the collections already in Akonadi.

    Graph folder ids stay the same when a folder moves, so the resource uses global
    remote ids. CollectionSync, in an incremental sync, matches a changed or removed
    collection only among the local children of the parent it names: a folder that
    moved to another parent is not found there and is created a second time, and its
    old collection stays behind with all its mail. The resource therefore moves such
    collections itself before it hands the delta on, and turns each removed remote id
    into every local collection that carries it.
*/

#pragma once

#include <Akonadi/Collection>

#include <QList>
#include <QPair>

struct GraphFolderTreePlan {
    /// Local collection, and the local collection it is to be moved under.
    QList<QPair<Akonadi::Collection, Akonadi::Collection>> moves;
    /// Local collections to remove: the folders the server removed, a moved folder
    /// whose new parent is not here yet (it comes back with the delta), and extra
    /// copies of a changed folder left by an earlier sync.
    Akonadi::Collection::List removed;
};

/// @p locals are the resource's collections with their parents (remote ids set),
/// @p changed and @p removed the folder delta, with the parent's remote id set on
/// each changed folder.
GraphFolderTreePlan planFolderTree(const Akonadi::Collection::List &locals, const Akonadi::Collection::List &changed, const Akonadi::Collection::List &removed);
