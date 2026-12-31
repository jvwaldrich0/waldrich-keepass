// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "answers.h"

#include <QCoreApplication>

class Door;

// The entries for the search of the desktop, through Door and only while it lets other programs in: the title and the user name,
// and no recent ones. It is Door that copies.
class Finder : public Source
{
    Q_DECLARE_TR_FUNCTIONS(Finder)

public:
    explicit Finder(Door *door)
        : m_door(door)
    {
    }
    QList<RemoteAction> actions() const override;
    QList<Found> match(const QString &words, int most) const override;
    void run(const QString &id, const QString &action, const QString &token) override;

private:
    Door *const m_door;
};
