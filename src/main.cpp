// snitch — decide which programs may open network connections.

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QKeySequence>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

void printHelp() {
    QTextStream out(stdout);
    out << "Snitch — the Omarchy front end for opensnitchd.\n\n"
           "Usage: snitch [--background] [--demo] [--prompt] | --status [--json]\n\n"
           "  --background  Start intercepting with the window hidden (used at login)\n"
           "  --demo        Show sample rules and connections without opening a socket\n"
           "  --prompt      With --demo, also show the connection prompt\n"
           "  --allow-all   Allow unmatched connections without asking (saved for next launch)\n"
           "  --ask         Ask before unmatched connections again\n"
           "  --dump-rules  Print the rules the running window holds, as JSON\n"
           "  --dump-events Print the connections the running window has seen, as JSON\n"
           "  --status      Print the daemon socket and the rules on disk, no window\n"
           "  --json        With --status, print JSON\n"
           "  --help        Show this help\n"
           "  --version     Show the version\n\n"
           "opensnitchd talks to this window over the socket in\n"
           "/etc/opensnitchd/default-config.json (by default unix:///tmp/osui.sock).\n";
}

// Read-only and display-free: what an agent or a shell check can ask for.
int printStatus(bool json) {
    const QString configPath = QStringLiteral("/etc/opensnitchd/default-config.json");
    QFile configFile(configPath);
    QJsonObject config;
    if (configFile.open(QIODevice::ReadOnly))
        config = QJsonDocument::fromJson(configFile.readAll()).object();

    QString socket = config.value("Server").toObject().value("Address").toString();
    if (socket.isEmpty())
        socket = QStringLiteral("unix:///tmp/osui.sock");
    QString rulesPath = config.value("Rules").toObject().value("Path").toString();
    if (rulesPath.isEmpty())
        rulesPath = QStringLiteral("/etc/opensnitchd/rules");

    QJsonArray rules;
    int enabled = 0;
    const QFileInfoList files = QDir(rulesPath).entryInfoList({"*.json"}, QDir::Files, QDir::Name);
    for (const QFileInfo &info : files) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QJsonObject rule = QJsonDocument::fromJson(file.readAll()).object();
        const QJsonObject operation = rule.value("operator").toObject();
        QJsonObject row{
            {"name", rule.value("name").toString()},
            {"action", rule.value("action").toString()},
            {"duration", rule.value("duration").toString()},
            {"enabled", rule.value("enabled").toBool(true)},
            {"operand", operation.value("operand").toString()},
            {"data", operation.value("data").toString()},
        };
        if (row.value("enabled").toBool())
            ++enabled;
        rules.append(row);
    }

    QTextStream out(stdout);
    if (json) {
        QJsonObject root{
            {"version", "0.1.0"},
            {"socket", socket},
            {"rulesPath", rulesPath},
            {"rules", rules},
            {"enabled", enabled},
        };
        out << QJsonDocument(root).toJson(QJsonDocument::Indented);
    } else {
        out << "Snitch 0.1.0\n"
            << "socket " << socket << "\n"
            << "rules " << rules.size() << " (" << enabled << " enabled) in " << rulesPath << "\n";
        for (const QJsonValue &value : rules) {
            const QJsonObject rule = value.toObject();
            out << rule.value("name").toString() << "  " << rule.value("action").toString() << "  "
                << rule.value("duration").toString() << "  "
                << (rule.value("enabled").toBool() ? "on" : "off") << "  "
                << rule.value("operand").toString() << "=" << rule.value("data").toString() << "\n";
        }
    }
    return 0;
}

} // namespace

int main(int argc, char *argv[]) {
    bool demo = qEnvironmentVariableIsSet("SNITCH_DEMO");
    bool demoPrompt = false;
    bool status = false;
    bool json = false;
    bool background = false;
    bool allowAll = false;
    bool ask = false;
    bool dumpRules = false;
    bool dumpEvents = false;
    for (int i = 1; i < argc; ++i) {
        const QString argument = QString::fromLocal8Bit(argv[i]);
        if (argument == "--help" || argument == "-h") {
            printHelp();
            return 0;
        }
        if (argument == "--version" || argument == "-V") {
            QTextStream(stdout) << "snitch 0.1.0\n";
            return 0;
        }
        if (argument == "--demo")
            demo = true;
        if (argument == "--prompt")
            demoPrompt = true;
        if (argument == "--status")
            status = true;
        if (argument == "--json")
            json = true;
        if (argument == "--background")
            background = true;
        if (argument == "--allow-all")
            allowAll = true;
        if (argument == "--ask")
            ask = true;
        if (argument == "--dump-rules")
            dumpRules = true;
        if (argument == "--dump-events")
            dumpEvents = true;
    }
    if (status)
        return printStatus(json);
    if (dumpRules || dumpEvents) {
        QLocalSocket socket;
        socket.connectToServer("snitch-instance");
        if (!socket.waitForConnected(500)) {
            QTextStream(stderr) << "Snitch is not running.\n";
            return 1;
        }
        socket.write(dumpRules ? "rules\n" : "events\n");
        socket.flush();
        QByteArray data;
        while (socket.state() == QLocalSocket::ConnectedState) {
            if (!socket.waitForReadyRead(1500))
                break;
            data += socket.readAll();
        }
        data += socket.readAll();
        if (data.isEmpty()) {
            QTextStream(stderr) << "The running Snitch did not answer. Restart it to pick up this command.\n";
            return 1;
        }
        QTextStream(stdout) << data;
        return 0;
    }
    if (allowAll || ask) {
        const QString path = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                             + QStringLiteral("/snitch/snitch.conf");
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSettings settings(path, QSettings::IniFormat);
        settings.setValue("promptsEnabled", !allowAll);
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            QTextStream(stderr) << "Could not write " << path << "\n";
            return 1;
        }
        QTextStream(stdout) << (allowAll ? "Snitch will allow unmatched connections without asking.\n"
                                         : "Snitch will ask before unmatched connections.\n");
        return 0;
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("snitch");
    app.setApplicationDisplayName("Snitch");
    app.setApplicationVersion("0.1.0");

    // Matches the window to snitch.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("snitch");
    app.setWindowIcon(QIcon::fromTheme("snitch", QIcon(":/snitch.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    const bool screenshot = qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");

    if (demo) {
        backend.loadDemo(demoPrompt);
    } else if (!screenshot || qEnvironmentVariableIsSet("SNITCH_LIVE")) {
        // Another instance only needs to bring the running window forward.
        QLocalSocket probe;
        probe.connectToServer("snitch-instance");
        if (probe.waitForConnected(300)) {
            probe.write("show");
            probe.waitForBytesWritten(300);
            return 0;
        }

        // Child of the application: a stack server would close its socket as
        // soon as this block ends. A killed instance leaves the socket file
        // behind, so clear it first; the probe above proved nobody answers.
        auto *instance = new QLocalServer(&app);
        QLocalServer::removeServer("snitch-instance");
        if (instance->listen("snitch-instance")) {
            QObject::connect(instance, &QLocalServer::newConnection, &app, [instance, window, &backend] {
                while (QLocalSocket *connection = instance->nextPendingConnection()) {
                    QObject::connect(connection, &QLocalSocket::readyRead, connection,
                                     [connection, window, &backend] {
                        const QByteArray request = connection->readAll().trimmed();
                        if (request == "rules" || request == "events") {
                            QJsonArray array;
                            const QVariantList list = request == "rules" ? backend.rules() : backend.events();
                            for (const QVariant &value : list)
                                array.append(QJsonObject::fromVariantMap(value.toMap()));
                            connection->write(QJsonDocument(array).toJson(QJsonDocument::Indented));
                            connection->flush();
                            connection->disconnectFromServer();
                            connection->deleteLater();
                            return;
                        }
                        connection->disconnectFromServer();
                        connection->deleteLater();
                        if (window) {
                            window->show();
                            window->raise();
                            window->requestActivate();
                        }
                    });
                }
            });
        } else {
            qWarning("snitch: could not listen for a second launch: %s",
                     qPrintable(instance->errorString()));
        }

        backend.start();
        if (background && window)
            window->setVisible(false);
    }

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
