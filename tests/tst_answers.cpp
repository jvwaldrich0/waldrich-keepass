// SPDX-License-Identifier: GPL-3.0-or-later
// What the search of the desktop gets from a vault: a sample, in a temporary HOME and on a bus of its own.
#include "app.h"
#include "door.h"
#include "finder.h"

#include "core/Database.h"
#include "crypto/Crypto.h"

#include <KRunner/ResultsModel>
#include <KRunner/RunnerManager>
#include <QClipboard>
#include <QDBusConnection>
#include <QGuiApplication>
#include <QMimeData>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

static const QString App_ = QStringLiteral(APP_ID);

class TestAnswers : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theOpenVault()
    {
        KRunner::ResultsModel model;
        model.runnerManager()->setAllowedRunners({App_});
        const auto find = [&](const QString &query) {
            model.setQueryString({}); // the same words are asked again
            QTest::qWait(1); // else KRunner takes the end of the last search for the end of this one
            model.setQueryString(query);
            (void)QTest::qWaitFor([&] { return !model.querying(); });
            QStringList out;
            for (int i = 0; i < model.rowCount(); ++i) {
                const auto one = model.getQueryMatch(model.index(i, 0));
                out << one.text() + u'|' + one.subtext();
            }
            return out;
        };
        QCOMPARE(find(u"bank"_s), QStringList()); // it isn't running, and nothing starts it
        QTemporaryDir dir;
        Vault vault(dir.filePath(u"data"_s));
        Clip clip;
        App app(&vault, &clip);
        Door door(&vault, &clip, &app);
        Finder finder(&door);
        Answers answers(&finder, App_);
        QVERIFY(door.claim());
        QSignalSpy asked(&door, &Door::asked);

        QSignalSpy opened(&vault, &Vault::opened);
        vault.create(dir.filePath(u"v.kdbx"_s), u"Samples"_s, u"sample"_s, {});
        QVERIFY(opened.wait(20'000));
        vault.database()->kdf()->setRounds(1);
        const QString group = vault.addGroup(u"Work"_s, {});
        const QString id = vault.save({}, {{u"title"_s, u"Bank of Ana"_s}, {u"username"_s, u"ana"_s}, {u"password"_s, u"canary-1"_s}, {u"notes"_s, u"canary-2"_s}, {u"url"_s, u"https://bank.example.com"_s}, {u"group"_s, group},
            {u"otp"_s, u"JBSW Y3DP EHPK 3PXP"_s}, {u"attributes"_s, QVariantList{QVariantMap{{u"name"_s, u"PIN"_s}, {u"value"_s, u"canary-3"_s}, {u"hidden"_s, true}}}}});
        vault.save({}, {{u"title"_s, u"Only a name"_s}});

        QVERIFY(!app.island()); // until the person allows it
        QCOMPARE(find(u"bank"_s), QStringList());
        finder.run(id, u"password"_s, {});
        finder.run(id, {}, {});
        QVERIFY(asked.isEmpty() && QGuiApplication::clipboard()->text().isEmpty());
        app.setIsland(true);

        QCOMPARE(find(u"only"_s), QStringList(u"Only a name|"_s));
        QVERIFY(model.getQueryMatch(model.index(0, 0)).actions().isEmpty());
        QCOMPARE(find(u"BANK ana"_s), QStringList(u"Bank of Ana|ana"_s)); // the title and the user name, and nothing else
        for (const QString &words : {u"canary"_s, u"example"_s, u"Work"_s, u"PIN"_s, u"JBSW"_s, u"notes:canary"_s, u"*"_s, u"b"_s})
            QCOMPARE(find(words), QStringList());
        QVERIFY(finder.recent(50).isEmpty());

        find(u"bank"_s);
        QCOMPARE(model.getQueryMatch(model.index(0, 0)).actions().size(), 2);
        QVERIFY(model.runAction(model.index(0, 0), 0));
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), u"canary-1"_s);
        QCOMPARE(QGuiApplication::clipboard()->mimeData()->data(u"x-kde-passwordManagerHint"_s), "secret");
        QCOMPARE(clip.seconds(), app.clipSeconds());
        clip.clear();
        QVERIFY(QGuiApplication::clipboard()->text().isEmpty());
        QVERIFY(model.runAction(model.index(0, 0), 1));
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), u"ana"_s);
        clip.clear();
        for (const QString &what : {u"code"_s, u"notes"_s, u"PIN"_s, u"Password"_s})
            finder.run(id, what, {});
        QVERIFY(QGuiApplication::clipboard()->text().isEmpty() && asked.isEmpty());
        model.run(model.index(0, 0));
        QTRY_COMPARE(asked.size(), 1);
        QCOMPARE(asked[0], (QVariantList{u"entry"_s, id}));

        vault.lock();
        QTRY_VERIFY_WITH_TIMEOUT(!vault.isOpen(), 15'000);
        QCOMPARE(find(u"bank"_s), QStringList());
        finder.run(id, u"password"_s, {});
        finder.run(id, {}, {});
        QVERIFY(QGuiApplication::clipboard()->text().isEmpty());
        QCOMPARE(asked.size(), 1); // it doesn't come up to ask for the vault
    }
};

int main(int argc, char *argv[])
{
    if (!qEnvironmentVariableIsSet("ANSWERS_HOME")) {
        QTemporaryDir home; // nothing of the person who runs this is read or written
        const QString plugins = home.filePath(u"data/krunner/dbusplugins"_s);
        if (!QDir().mkpath(plugins) || !QFile::copy(QStringLiteral(BUILD_DIR "/krunner/" APP_ID ".desktop"), plugins + QStringLiteral("/" APP_ID ".desktop")))
            qFatal("the desktop file can't be copied");
        QDir(home.path()).mkdir(u"run"_s, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        for (const auto &[name, folder] : {std::pair("HOME", ""), {"XDG_CONFIG_HOME", "/config"}, {"XDG_DATA_HOME", "/data"}, {"XDG_STATE_HOME", "/state"}, {"XDG_CACHE_HOME", "/cache"}, {"XDG_RUNTIME_DIR", "/run"}, {"XDG_DATA_DIRS", "/none"}, {"ANSWERS_HOME", ""}})
            qputenv(name, home.path().toUtf8() + folder);
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/nonexistent");
        qputenv("QT_QPA_PLATFORM", "offscreen");
        QStringList arguments{u"--"_s};
        for (int i = 0; i < argc; ++i)
            arguments << QString::fromLocal8Bit(argv[i]);
        return QProcess::execute(u"dbus-run-session"_s, arguments);
    }
    QGuiApplication app(argc, argv);
    app.setApplicationName(u"waldrich-keepass-test"_s);
    if (!Crypto::init())
        return 1;
    TestAnswers test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_answers.moc"
