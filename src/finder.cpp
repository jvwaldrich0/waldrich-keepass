// SPDX-License-Identifier: GPL-3.0-or-later
#include "finder.h"
#include "door.h"

#include <KWindowSystem>
#include <algorithm>

using namespace Qt::StringLiterals;

QList<RemoteAction> Finder::actions() const
{
    return {{u"password"_s, tr("Copy the password"), u"password-copy"_s}, {u"username"_s, tr("Copy the user name"), u"username-copy"_s}};
}

QList<Found> Finder::match(const QString &words, int most) const
{
    const QStringList all = words.split(u' ');
    QList<Found> out;
    for (const Item &item : m_door->named(words)) {
        // not by its site or group: they aren't told here
        const QString text = item.title + u'\n' + item.username;
        if (!std::ranges::all_of(all, [&](const QString &word) { return text.contains(word, Qt::CaseInsensitive); }))
            continue;
        QStringList actions;
        if (item.password)
            actions << u"password"_s;
        if (!item.username.isEmpty())
            actions << u"username"_s;
        out << Found{.id = item.id, .title = item.title, .subtitle = item.username, .close = item.title.startsWith(words, Qt::CaseInsensitive), .actions = actions};
    }
    std::ranges::stable_partition(out, &Found::close);
    return out.first(qMin<qsizetype>(most, out.size()));
}

void Finder::run(const QString &id, const QString &action, const QString &token)
{
    if (action == "password"_L1 || action == "username"_L1) {
        m_door->Copy(id, action);
    } else if (action.isEmpty()) {
        if (!token.isEmpty())
            KWindowSystem::setCurrentXdgActivationToken(token);
        m_door->reveal(id);
    }
}
