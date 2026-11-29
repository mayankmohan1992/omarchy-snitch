#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include <atomic>
#include <chrono>
#include <thread>

#include <grpcpp/grpcpp.h>

#include "backend.h"
#include "ui.grpc.pb.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class SnitchTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void demoFillsTheWindow() {
        Backend backend("/nonexistent/snitch.sock");
        backend.loadDemo(false);
        QCOMPARE(backend.ruleCount(), 5);
        QCOMPARE(backend.eventCount(), 8);
        QVERIFY(backend.connected());
        QVERIFY(backend.listening());
        QCOMPARE(backend.daemonVersion(), QString("1.7.2"));
        QVERIFY(!backend.promptActive());
        QCOMPARE(backend.events().first().toMap().value("process").toString(), QString("firefox"));
    }

    void promptAnswersAndCloses() {
        Backend backend("/nonexistent/snitch.sock");
        backend.loadDemo(true);
        QVERIFY(backend.promptActive());
        QCOMPARE(backend.prompt().value("process").toString(), QString("firefox"));
        backend.answerPrompt("deny", "once");
        QVERIFY(!backend.promptActive());
        // A "once" answer applies to that connection and is not a rule.
        QCOMPARE(backend.ruleCount(), 5);

        backend.loadDemo(true);
        backend.answerPrompt("allow", "always");
        QVERIFY(!backend.promptActive());
        QCOMPARE(backend.ruleCount(), 6);
        QCOMPARE(backend.rules().last().toMap().value("action").toString(), QString("allow"));
    }

    void offlineChangesAreRefused() {
        Backend backend("/nonexistent/snitch.sock");
        QVERIFY(!backend.setRuleEnabled("anything", false));
        QVERIFY(!backend.lastError().isEmpty());
        backend.dismissError();
        QVERIFY(backend.lastError().isEmpty());
        const QString problem = backend.saveRule({{"processPath", "/usr/bin/x"}});
        QVERIFY(!problem.isEmpty());
    }

    void uiServiceSpeaksToADaemon() {
        QTemporaryDir dir;
        const QString address = "unix://" + dir.path() + "/osui.sock";
        Backend backend(address);
        QVERIFY2(backend.listen(address), qPrintable(backend.lastError()));

        auto channel = grpc::CreateChannel(address.toStdString(), grpc::InsecureChannelCredentials());
        auto stub = protocol::UI::NewStub(channel);
        QVERIFY(channel->WaitForConnected(std::chrono::system_clock::now() + std::chrono::seconds(5)));

        // Subscribe, with one rule the daemon already has on disk.
        protocol::ClientConfig config;
        config.set_name("test-host");
        config.set_version("6.12.1");
        config.set_config(R"({"DefaultAction":"allow","InterceptUnknown":false})");
        auto *existing = config.add_rules();
        existing->set_name("allow-test");
        existing->set_action("allow");
        existing->set_duration("always");
        existing->set_enabled(true);
        existing->mutable_operator_()->set_type("simple");
        existing->mutable_operator_()->set_operand("process.path");
        existing->mutable_operator_()->set_data("/usr/bin/test");

        {
            grpc::ClientContext context;
            protocol::ClientConfig reply;
            QVERIFY(stub->Subscribe(&context, config, &reply).ok());
            QCOMPARE(QString::fromStdString(reply.name()), QString("test-host"));
        }
        QTRY_VERIFY(backend.connected());
        QTRY_COMPARE(backend.ruleCount(), 1);
        QCOMPARE(backend.rules().first().toMap().value("name").toString(), QString("allow-test"));

        // A ping carries the daemon version and the connections since the last one.
        protocol::PingRequest ping;
        ping.set_id(42);
        auto *stats = ping.mutable_stats();
        stats->set_daemon_version("1.7.2");
        stats->set_connections(3);
        stats->set_accepted(2);
        auto *event = stats->add_events();
        event->set_time("2026-11-29 10:00:00");
        event->set_unixnano(1);
        event->mutable_connection()->set_protocol("tcp");
        event->mutable_connection()->set_process_path("/usr/bin/firefox");
        event->mutable_connection()->set_dst_host("example.com");
        event->mutable_connection()->set_dst_ip("93.184.216.34");
        event->mutable_connection()->set_dst_port(443);
        {
            grpc::ClientContext context;
            protocol::PingReply reply;
            QVERIFY(stub->Ping(&context, ping, &reply).ok());
            QCOMPARE(reply.id(), quint64(42));
        }
        QTRY_COMPARE(backend.eventCount(), 1);
        const QVariantMap seen = backend.events().first().toMap();
        QCOMPARE(seen.value("process").toString(), QString("firefox"));
        QCOMPARE(seen.value("dst").toString(), QString("example.com"));
        QCOMPARE(seen.value("dstPort").toInt(), 443);
        QCOMPARE(backend.stats().value("connections").toULongLong(), quint64(3));
        QVERIFY(backend.protocolWarning().isEmpty());

        // A daemon outside the vendored protocol warns instead of failing silently.
        protocol::PingRequest future;
        future.set_id(43);
        future.mutable_stats()->set_daemon_version("9.9.9");
        {
            grpc::ClientContext context;
            protocol::PingReply reply;
            QVERIFY(stub->Ping(&context, future, &reply).ok());
        }
        QTRY_VERIFY(!backend.protocolWarning().isEmpty());
        protocol::PingRequest current;
        current.set_id(44);
        current.mutable_stats()->set_daemon_version("1.7.2");
        {
            grpc::ClientContext context;
            protocol::PingReply reply;
            QVERIFY(stub->Ping(&context, current, &reply).ok());
        }
        QTRY_VERIFY(backend.protocolWarning().isEmpty());

        // The daemon asks and waits; the window decides.
        protocol::Connection connection;
        connection.set_protocol("tcp");
        connection.set_process_path("/usr/bin/curl");
        connection.add_process_args("curl");
        connection.set_dst_host("example.com");
        connection.set_dst_port(443);
        protocol::Rule verdict;
        grpc::Status askStatus;
        std::thread asker([&] {
            grpc::ClientContext context;
            context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(10));
            askStatus = stub->AskRule(&context, connection, &verdict);
        });
        QTRY_VERIFY_WITH_TIMEOUT(backend.promptActive(), 5000);
        QCOMPARE(backend.prompt().value("process").toString(), QString("curl"));
        backend.answerPrompt("deny", "always");
        asker.join();
        QVERIFY(askStatus.ok());
        QCOMPARE(QString::fromStdString(verdict.action()), QString("deny"));
        QCOMPARE(QString::fromStdString(verdict.duration()), QString("always"));
        QCOMPARE(QString::fromStdString(verdict.operator_().operand()), QString("process.path"));
        QTRY_COMPARE(backend.ruleCount(), 2);

        // With prompts off, an AskRule is answered at once with allow-once and
        // no card is shown; this is what default_timeout=0 did in the old UI.
        backend.setPromptsEnabled(false);
        protocol::Rule autoVerdict;
        grpc::Status autoStatus;
        std::atomic<bool> autoDone{false};
        std::thread autoAsker([&] {
            grpc::ClientContext context;
            context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(5));
            autoStatus = stub->AskRule(&context, connection, &autoVerdict);
            autoDone = true;
        });
        QTRY_VERIFY_WITH_TIMEOUT(autoDone.load(), 3000);
        autoAsker.join();
        QVERIFY(autoStatus.ok());
        QCOMPARE(QString::fromStdString(autoVerdict.action()), QString("allow"));
        QCOMPARE(QString::fromStdString(autoVerdict.duration()), QString("until restart"));
        QVERIFY(!backend.promptActive());
        QCOMPARE(backend.ruleCount(), 3);
        QCOMPARE(backend.rules().last().toMap().value("name").toString(), QString("allow-curl"));
        backend.setPromptsEnabled(true);

        // Rule changes travel out on the notification stream.
        grpc::ClientContext noteContext;
        auto notes = stub->Notifications(&noteContext);
        protocol::NotificationReply hello;
        QVERIFY(notes->Write(hello));
        QTRY_VERIFY_WITH_TIMEOUT(backend.streamOpen(), 5000);

        QVERIFY(backend.setRuleEnabled("allow-test", false));
        std::atomic<bool> read{false};
        protocol::Notification note;
        std::thread reader([&] { read = notes->Read(&note); });
        QTRY_VERIFY_WITH_TIMEOUT(read.load(), 5000);
        reader.join();
        QCOMPARE(note.type(), protocol::DISABLE_RULE);
        QCOMPARE(QString::fromStdString(note.rules(0).name()), QString("allow-test"));

        const QString problem = backend.saveRule({
            {"action", "deny"}, {"duration", "always"}, {"processPath", "/usr/bin/bad"},
            {"destPort", "443"}, {"protocol", "tcp"}});
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        std::atomic<bool> readNew{false};
        protocol::Notification created;
        std::thread newReader([&] { readNew = notes->Read(&created); });
        QTRY_VERIFY_WITH_TIMEOUT(readNew.load(), 5000);
        newReader.join();
        QCOMPARE(created.type(), protocol::CHANGE_RULE);
        QCOMPARE(QString::fromStdString(created.rules(0).name()), QString("deny-bad"));
        QCOMPARE(QString::fromStdString(created.rules(0).operator_().type()), QString("list"));
        QCOMPARE(created.rules(0).operator_().list_size(), 3);

        notes->WritesDone();
        notes->Finish();
        QTRY_VERIFY(!backend.connected());
        backend.stop();
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.path() + "/unused.sock");
        backend.loadDemo(false);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *rules = item(window->contentItem(), "rulesList");
        QVERIFY(rules);
        QVERIFY(rules->isVisible());

        QTest::keyClick(window, Qt::Key_2);
        auto *events = item(window->contentItem(), "eventsList");
        QVERIFY(events);
        QTRY_VERIFY(events->isVisible());

        QTest::keyClick(window, Qt::Key_3);
        auto *alerts = item(window->contentItem(), "alertsList");
        QVERIFY(alerts);
        QTRY_VERIFY(alerts->isVisible());

        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        backend.loadDemo(true);
        QTRY_VERIFY(backend.promptActive());
        auto *overlay = item(window->contentItem(), "promptOverlay");
        QVERIFY(overlay);
        QVERIFY(overlay->isVisible());
        QTest::keyClick(window, Qt::Key_D);
        QTRY_VERIFY(!backend.promptActive());
        QVERIFY(!overlay->isVisible());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(SnitchTests)
#include "snitch_tests.moc"
