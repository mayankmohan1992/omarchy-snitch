#include "backend.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>

#include <algorithm>

#include "uiserver.h"

namespace {

QString text(const std::string &value) {
    return QString::fromStdString(value);
}

QString baseName(const QString &path) {
    const QString name = QFileInfo(path).fileName();
    return name.isEmpty() ? path : name;
}

QString processName(const QString &path, const QStringList &args) {
    if (!path.isEmpty())
        return baseName(path);
    if (!args.isEmpty())
        return baseName(args.constFirst());
    return QString();
}

QString slug(QString value) {
    value = value.toLower();
    value.replace(QRegularExpression("[^a-z0-9]+"), "-");
    while (value.startsWith('-'))
        value.remove(0, 1);
    while (value.endsWith('-'))
        value.chop(1);
    return value;
}

QString destination(const QString &host, const QString &ip) {
    return host.isEmpty() ? ip : host;
}

// The operands the rule editor can show and change. Anything else is kept as
// an advanced rule: it can be enabled, disabled or deleted, but not rewritten
// into something simpler by accident.
// The vendored proto is from OpenSnitch 1.8.0 and is byte-identical to 1.7.2
// and the current 1.9.0 master. A known minor is fine; anything else may have
// changed a field or an action.
constexpr auto kBuiltForVersion = "1.8.0";
constexpr int kBuiltForMajor = 1;
constexpr int kBuiltForMinorMin = 7;
constexpr int kBuiltForMinorMax = 9;

bool compatibleDaemonVersion(const QString &version) {
    static const QRegularExpression pattern(QStringLiteral("^v?(\\d+)\\.(\\d+)"));
    const QRegularExpressionMatch match = pattern.match(version);
    if (!match.hasMatch())
        return true;
    const int minor = match.captured(2).toInt();
    return match.captured(1).toInt() == kBuiltForMajor
           && minor >= kBuiltForMinorMin && minor <= kBuiltForMinorMax;
}

const QSet<QString> &editableOperands() {
    static const QSet<QString> operands{"process.path", "dest.host", "dest.ip", "dest.port", "protocol"};
    return operands;
}

bool isAdvanced(const RuleData &rule) {
    if (rule.operatorType != "simple" && rule.operatorType != "list")
        return true;
    QSet<QString> seen;
    for (const RuleCondition &condition : rule.conditions) {
        if (!editableOperands().contains(condition.operand))
            return true;
        if (seen.contains(condition.operand))
            return true;
        seen.insert(condition.operand);
    }
    return false;
}

RuleData fromProtocol(const protocol::Rule &rule) {
    RuleData data;
    data.name = text(rule.name());
    data.description = text(rule.description());
    data.action = text(rule.action());
    data.duration = text(rule.duration());
    data.enabled = rule.enabled();
    data.precedence = rule.precedence();
    data.nolog = rule.nolog();
    data.created = rule.created();
    data.operatorType = text(rule.operator_().type());
    data.operatorOperand = text(rule.operator_().operand());
    data.operatorData = text(rule.operator_().data());
    data.operatorSensitive = rule.operator_().sensitive();
    if (data.operatorType == "list") {
        for (const protocol::Operator &item : rule.operator_().list()) {
            data.conditions.append({text(item.type()), text(item.operand()), text(item.data()), item.sensitive()});
        }
    } else {
        data.conditions.append({data.operatorType, data.operatorOperand, data.operatorData,
                               data.operatorSensitive});
    }
    return data;
}

protocol::Rule toProtocol(const RuleData &rule) {
    protocol::Rule result;
    result.set_name(rule.name.toStdString());
    result.set_description(rule.description.toStdString());
    result.set_enabled(rule.enabled);
    result.set_precedence(rule.precedence);
    result.set_nolog(rule.nolog);
    result.set_created(rule.created > 0 ? rule.created : QDateTime::currentSecsSinceEpoch());
    result.set_action(rule.action.toStdString());
    result.set_duration(rule.duration.toStdString());
    auto *op = result.mutable_operator_();
    op->set_sensitive(rule.operatorSensitive);
    if (rule.operatorType == "list") {
        op->set_type("list");
        op->set_operand("list");
        op->set_data("");
        for (const RuleCondition &condition : rule.conditions) {
            auto *item = op->add_list();
            item->set_type(condition.type.toStdString());
            item->set_operand(condition.operand.toStdString());
            item->set_data(condition.data.toStdString());
            item->set_sensitive(condition.sensitive);
        }
    } else {
        op->set_type(rule.operatorType.toStdString());
        op->set_operand(rule.operatorOperand.toStdString());
        op->set_data(rule.operatorData.toStdString());
    }
    return result;
}

QVariantMap ruleMap(const RuleData &rule) {
    QVariantMap map;
    map["name"] = rule.name;
    map["description"] = rule.description;
    map["action"] = rule.action;
    map["duration"] = rule.duration;
    map["enabled"] = rule.enabled;
    map["created"] = rule.created;
    map["advanced"] = isAdvanced(rule);

    for (const RuleCondition &condition : rule.conditions) {
        if (condition.operand == "process.path")
            map["processPath"] = condition.data;
        else if (condition.operand == "dest.host")
            map["destHost"] = condition.data;
        else if (condition.operand == "dest.ip")
            map["destIp"] = condition.data;
        else if (condition.operand == "dest.port")
            map["destPort"] = condition.data;
        else if (condition.operand == "protocol")
            map["protocol"] = condition.data;
    }

    QVariantList conditions;
    for (const RuleCondition &condition : rule.conditions) {
        QVariantMap item;
        item["type"] = condition.type;
        item["operand"] = condition.operand;
        item["data"] = condition.data;
        item["sensitive"] = condition.sensitive;
        conditions.append(item);
    }
    map["conditions"] = conditions;
    return map;
}

QString autostartPath() {
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
           + QStringLiteral("/autostart/snitch.desktop");
}

QString daemonSocketAddress() {
    QFile file("/etc/opensnitchd/default-config.json");
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonObject server =
            QJsonDocument::fromJson(file.readAll()).object().value("Server").toObject();
        const QString address = server.value("Address").toString();
        if (!address.isEmpty())
            return address;
    }
    return "unix:///tmp/osui.sock";
}

QString socketPath(const QString &address) {
    if (address.startsWith("unix://"))
        return address.mid(7);
    if (address.startsWith("unix:"))
        return address.mid(5);
    return {};
}

QString alertType(const protocol::Alert &alert) {
    switch (alert.type()) {
    case protocol::Alert::ERROR:
        return QStringLiteral("error");
    case protocol::Alert::WARNING:
        return QStringLiteral("warning");
    case protocol::Alert::INFO:
    default:
        return QStringLiteral("info");
    }
}

QString alertText(const protocol::Alert &alert) {
    if (!alert.text().empty())
        return text(alert.text());
    if (alert.has_conn()) {
        const protocol::Connection &connection = alert.conn();
        return QStringLiteral("%1 %2:%3")
            .arg(text(connection.protocol()).toUpper(), destination(text(connection.dst_host()), text(connection.dst_ip())))
            .arg(connection.dst_port());
    }
    if (alert.has_proc())
        return text(alert.proc().path());
    if (alert.has_rule())
        return text(alert.rule().name());
    return {};
}

} // namespace

Backend::Backend(QObject *parent) : Backend(QString(), parent) {}

Backend::Backend(const QString &socketOverride, QObject *parent)
    : QObject(parent),
      m_settings(QSettings::IniFormat, QSettings::UserScope, "snitch", "snitch") {
    const bool useUserSettings = socketOverride.isEmpty();
    m_useUserSettings = useUserSettings;
    if (useUserSettings) {
        m_promptTimeout = std::clamp(m_settings.value("promptTimeout", 20).toInt(), 5, 110);
        m_defaultAction = m_settings.value("defaultAction", "allow").toString() == "deny" ? "deny" : "allow";
        m_notificationsEnabled = m_settings.value("notifications", true).toBool();
        m_startAtLogin = QFile::exists(autostartPath());
        m_promptsEnabled = m_settings.value("promptsEnabled", true).toBool();
        m_socketAddress = daemonSocketAddress();
    } else {
        m_socketAddress = socketOverride;
    }

    m_promptTimer.setInterval(1000);
    m_promptTimer.setSingleShot(false);
    connect(&m_promptTimer, &QTimer::timeout, this, [this] {
        if (m_prompt.isEmpty())
            return;
        if (m_promptSeconds > 0) {
            --m_promptSeconds;
            emit promptSecondsChanged();
        }
        if (m_promptSeconds <= 0)
            answerPrompt(m_defaultAction, "once");
    });

    wireServer();
    applySettingsToServer();
}

Backend::~Backend() {
    if (m_server)
        m_server->stop();
}

void Backend::wireServer() {
    UiServer::Callbacks callbacks;
    callbacks.onSubscribe = [this](const protocol::ClientConfig &config) {
        protocol::ClientConfig copy = config;
        QMetaObject::invokeMethod(
            this, [this, copy] { handleSubscribe(copy); }, Qt::QueuedConnection);
    };
    callbacks.onPing = [this](const protocol::PingRequest &request) {
        protocol::PingRequest copy = request;
        QMetaObject::invokeMethod(
            this, [this, copy] { handlePing(copy); }, Qt::QueuedConnection);
    };
    callbacks.onAlert = [this](const protocol::Alert &alert) {
        protocol::Alert copy = alert;
        QMetaObject::invokeMethod(
            this, [this, copy] { handleAlert(copy); }, Qt::QueuedConnection);
    };
    callbacks.onAsk = [this](std::uint64_t id, const protocol::Connection &connection) {
        protocol::Connection copy = connection;
        QMetaObject::invokeMethod(
            this, [this, id, copy] { handleAsk(id, copy); }, Qt::QueuedConnection);
    };
    callbacks.onReply = [this](const protocol::NotificationReply &reply) {
        if (reply.code() == protocol::ERROR) {
            const QString message = text(reply.data());
            QMetaObject::invokeMethod(
                this,
                [this, message] {
                    setError(message.isEmpty() ? tr("opensnitchd rejected the last change.")
                                               : tr("opensnitchd rejected the last change: %1").arg(message));
                },
                Qt::QueuedConnection);
        }
    };
    callbacks.onStream = [this](bool open) {
        QMetaObject::invokeMethod(
            this,
            [this, open] {
                if (m_streamOpen == open)
                    return;
                m_streamOpen = open;
                emit streamOpenChanged();
                if (!open && m_connected) {
                    m_connected = false;
                    emit connectedChanged();
                    setStatus(tr("opensnitchd disconnected."));
                    if (!m_prompt.isEmpty())
                        finishPrompt();
                }
            },
            Qt::QueuedConnection);
    };

    m_server = std::make_unique<UiServer>(std::move(callbacks));
}

void Backend::applySettingsToServer() {
    if (!m_server)
        return;
    m_server->setDefaultAction(m_defaultAction.toStdString());
    m_server->setAskTimeout(m_promptTimeout);
}

void Backend::start() {
    if (m_listening)
        return;
    if (m_demo) {
        setStatus(tr("Demo mode does not intercept."));
        return;
    }
    // The daemon's configuration may have changed since the last connect.
    if (m_useUserSettings)
        m_socketAddress = daemonSocketAddress();
    if (m_socketAddress.isEmpty())
        m_socketAddress = daemonSocketAddress();
    listen(m_socketAddress);
}

void Backend::stop() {
    if (m_server)
        m_server->stop();
    const QString path = socketPath(m_socketAddress);
    if (!path.isEmpty() && !path.startsWith('@'))
        QFile::remove(path);

    const bool wasListening = m_listening;
    const bool wasConnected = m_connected;
    m_listening = false;
    m_connected = false;
    m_streamOpen = false;
    m_prompts.clear();
    if (!m_prompt.isEmpty())
        finishPrompt();
    if (wasListening)
        emit listeningChanged();
    if (wasConnected)
        emit connectedChanged();
    emit streamOpenChanged();
}

void Backend::reconnect() {
    stop();
    start();
}

bool Backend::listen(const QString &address) {
    if (address.isEmpty()) {
        setError(tr("No OpenSnitch socket address is configured."));
        return false;
    }
    if (m_listening)
        stop();

    m_socketAddress = address;
    emit socketAddressChanged();

    const QString path = socketPath(address);
    if (!path.isEmpty() && !path.startsWith('@') && !address.startsWith("unix-abstract:")) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        if (QFile::exists(path)) {
            // A UI that crashed leaves its socket behind. Only remove it when
            // nothing answers there, so a running UI is never stolen from.
            QLocalSocket probe;
            probe.connectToServer(path);
            if (probe.waitForConnected(250)) {
                probe.abort();
                setError(tr("Another OpenSnitch UI is already listening on %1.").arg(path));
                return false;
            }
            probe.abort();
            QFile::remove(path);
        }
    }

    std::string error;
    if (!m_server->start(address.toStdString(), &error)) {
        setError(text(error));
        return false;
    }
    if (!path.isEmpty() && !path.startsWith('@') && !address.startsWith("unix-abstract:")) {
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                        | QFileDevice::ReadGroup);
    }

    m_listening = true;
    m_lastError.clear();
    emit lastErrorChanged();
    emit listeningChanged();
    setStatus(tr("Listening for opensnitchd on %1.").arg(address));
    return true;
}

void Backend::notifyPrompt() {
    if (!m_notificationsEnabled || m_prompt.isEmpty())
        return;
    const QString process = m_prompt.value("process").toString();
    const QString host = m_prompt.value("dst").toString();
    const int port = m_prompt.value("dstPort").toInt();

    QDBusMessage message = QDBusMessage::createMethodCall(
        "org.freedesktop.Notifications", "/org/freedesktop/Notifications",
        "org.freedesktop.Notifications", "Notify");
    QVariantMap hints;
    hints["urgency"] = 2;
    hints["category"] = "network";
    message << QStringLiteral("Snitch") << QVariant::fromValue<uint>(0) << QStringLiteral("dialog-warning")
            << tr("New outgoing connection")
            << tr("%1 is connecting to %2 on port %3").arg(process, host).arg(port)
            << QStringList{} << hints << 8000;
    QDBusConnection::sessionBus().send(message);
}

void Backend::dismissError() {
    if (m_lastError.isEmpty())
        return;
    m_lastError.clear();
    emit lastErrorChanged();
}

void Backend::setError(const QString &error) {
    m_lastError = error;
    emit lastErrorChanged();
}

void Backend::setStatus(const QString &status) {
    m_statusMessage = status;
    emit statusMessageChanged();
}

void Backend::handleSubscribe(const protocol::ClientConfig &config) {
    m_connected = true;
    m_daemonName = text(config.name());
    m_firewallRunning = config.isfirewallrunning();

    const QJsonObject json = QJsonDocument::fromJson(QByteArray::fromStdString(config.config())).object();
    m_daemonConfig.clear();
    m_daemonConfig["defaultAction"] = json.value("DefaultAction").toString();
    m_daemonConfig["interceptUnknown"] = json.value("InterceptUnknown").toBool();
    m_daemonConfig["firewall"] = json.value("Firewall").toString();
    m_daemonConfig["rulesPath"] = json.value("Rules").toObject().value("Path").toString();
    m_daemonConfig["procMonitor"] = json.value("ProcMonitorMethod").toString();
    m_daemonConfig["logLevel"] = json.value("LogLevel").toInt();

    m_ruleData.clear();
    for (const protocol::Rule &rule : config.rules())
        m_ruleData.append(fromProtocol(rule));
    m_stats["rules"] = m_ruleData.size();

    emit connectedChanged();
    emit streamOpenChanged();
    emit daemonChanged();
    emit statsChanged();
    rebuildRules();
    setStatus(tr("Connected to %1.").arg(m_daemonName.isEmpty() ? tr("opensnitchd") : m_daemonName));
}

void Backend::handlePing(const protocol::PingRequest &request) {
    const protocol::Statistics &stats = request.stats();
    QVariantMap next;
    next["connections"] = QVariant::fromValue<qulonglong>(stats.connections());
    next["accepted"] = QVariant::fromValue<qulonglong>(stats.accepted());
    next["dropped"] = QVariant::fromValue<qulonglong>(stats.dropped());
    next["ignored"] = QVariant::fromValue<qulonglong>(stats.ignored());
    next["ruleHits"] = QVariant::fromValue<qulonglong>(stats.rule_hits());
    next["ruleMisses"] = QVariant::fromValue<qulonglong>(stats.rule_misses());
    next["rules"] = QVariant::fromValue<qulonglong>(stats.rules());
    next["uptime"] = QVariant::fromValue<qulonglong>(stats.uptime());
    next["dnsResponses"] = QVariant::fromValue<qulonglong>(stats.dns_responses());
    m_stats = next;

    const QString daemon = text(stats.daemon_version());
    if (!daemon.isEmpty()) {
        if (daemon != m_daemonVersion) {
            m_daemonVersion = daemon;
            emit daemonChanged();
        }
        const QString warning = compatibleDaemonVersion(daemon)
            ? QString()
            : tr("Snitch was built for OpenSnitch %1; the daemon is %2. Rebuild Snitch from the matching proto/ui.proto if rules or prompts misbehave.").arg(QString::fromLatin1(kBuiltForVersion), daemon);
        if (warning != m_protocolWarning) {
            m_protocolWarning = warning;
            emit protocolWarningChanged();
        }
    }

    const int events = stats.events_size();
    if (events > 0) {
        QVariantList fresh;
        fresh.reserve(events);
        for (int i = events - 1; i >= 0; --i) {
            const protocol::Event &event = stats.events(i);
            const protocol::Connection &connection = event.connection();
            const QStringList args = [&] {
                QStringList list;
                for (const std::string &arg : connection.process_args())
                    list << text(arg);
                return list;
            }();

            QVariantMap map;
            map["time"] = text(event.time());
            map["timeMs"] = QVariant::fromValue<qint64>(event.unixnano() / 1000000);
            map["process"] = processName(text(connection.process_path()), args);
            map["path"] = text(connection.process_path());
            map["args"] = args;
            map["cmdline"] = args.join(' ');
            map["cwd"] = text(connection.process_cwd());
            map["pid"] = QVariant::fromValue<qulonglong>(connection.process_id());
            map["uid"] = QVariant::fromValue<qulonglong>(connection.user_id());
            map["src"] = text(connection.src_ip());
            map["srcPort"] = connection.src_port();
            map["dstHost"] = text(connection.dst_host());
            map["dstIp"] = text(connection.dst_ip());
            map["dst"] = destination(text(connection.dst_host()), text(connection.dst_ip()));
            map["dstPort"] = connection.dst_port();
            map["protocol"] = text(connection.protocol()).toUpper();
            if (event.has_rule()) {
                map["action"] = text(event.rule().action());
                map["rule"] = text(event.rule().name());
            } else {
                map["action"] = QStringLiteral("ignored");
                map["rule"] = QString();
            }
            fresh.append(map);
        }
        fresh.append(m_events);
        while (fresh.size() > 500)
            fresh.removeLast();
        m_events = fresh;
        emit eventsChanged();
    }
    emit statsChanged();
}

void Backend::handleAlert(const protocol::Alert &alert) {
    QVariantMap map;
    map["time"] = QDateTime::currentDateTime().toString("HH:mm:ss");
    map["type"] = alertType(alert);
    map["priority"] = static_cast<int>(alert.priority());
    map["text"] = alertText(alert);
    if (alert.has_conn()) {
        const protocol::Connection &connection = alert.conn();
        const QStringList args = [&] {
            QStringList list;
            for (const std::string &arg : connection.process_args())
                list << text(arg);
            return list;
        }();
        map["process"] = processName(text(connection.process_path()), args);
        map["path"] = text(connection.process_path());
        map["dst"] = destination(text(connection.dst_host()), text(connection.dst_ip()));
        map["dstPort"] = connection.dst_port();
        map["protocol"] = text(connection.protocol()).toUpper();
    }
    m_alerts.prepend(map);
    while (m_alerts.size() > 200)
        m_alerts.removeLast();
    emit alertsChanged();
}

void Backend::handleAsk(std::uint64_t id, const protocol::Connection &connection) {
    const QStringList args = [&] {
        QStringList list;
        for (const std::string &arg : connection.process_args())
            list << text(arg);
        return list;
    }();
    const QString processPath = text(connection.process_path());
    const QString process = processName(processPath, args);
    const QString host = destination(text(connection.dst_host()), text(connection.dst_ip()));

    // The same behaviour the old UI got from default_timeout=0: answer yes
    // immediately, without a dialog and without saving a rule.
    if (!m_promptsEnabled) {
        // The old UI's zero timeout kept the default action ("allow") and its
        // default duration ("until restart"): one silent rule per app, kept in
        // memory for the session, so later connections do not even ask.
        const bool kept = !processPath.isEmpty();
        QString base = slug(process);
        if (base.isEmpty())
            base = QStringLiteral("app");
        protocol::Rule rule;
        rule.set_name((kept ? uniqueRuleName(QStringLiteral("allow-%1").arg(base))
                            : QStringLiteral("snitch-auto")).toStdString());
        rule.set_created(QDateTime::currentSecsSinceEpoch());
        rule.set_enabled(true);
        rule.set_action("allow");
        rule.set_duration(kept ? "until restart" : "once");
        auto *op = rule.mutable_operator_();
        op->set_type("simple");
        op->set_operand(kept ? "process.path" : "true");
        op->set_data(processPath.toStdString());
        op->set_sensitive(false);
        m_server->answer(id, rule);
        if (kept) {
            m_ruleData.append(fromProtocol(rule));
            rebuildRules();
            m_stats["rules"] = m_ruleData.size();
            emit statsChanged();
        }
        setStatus(tr("Allowed %1 to %2:%3 without asking.").arg(process, host).arg(connection.dst_port()));
        return;
    }

    QVariantMap checksums;
    for (const auto &entry : connection.process_checksums())
        checksums[text(entry.first)] = text(entry.second);
    QVariantList tree;
    for (const protocol::StringInt &item : connection.process_tree()) {
        QVariantMap node;
        node["pid"] = item.value();
        node["name"] = text(item.key());
        tree.append(node);
    }

    PendingPrompt prompt;
    prompt.id = id;
    prompt.processPath = processPath;
    prompt.info["id"] = QVariant::fromValue<qulonglong>(id);
    prompt.info["process"] = process;
    prompt.info["path"] = prompt.processPath;
    prompt.info["args"] = args;
    prompt.info["cmdline"] = args.join(' ');
    prompt.info["cwd"] = text(connection.process_cwd());
    prompt.info["pid"] = QVariant::fromValue<qulonglong>(connection.process_id());
    prompt.info["uid"] = QVariant::fromValue<qulonglong>(connection.user_id());
    prompt.info["src"] = text(connection.src_ip());
    prompt.info["srcPort"] = connection.src_port();
    prompt.info["dstHost"] = text(connection.dst_host());
    prompt.info["dstIp"] = text(connection.dst_ip());
    prompt.info["dst"] = host;
    prompt.info["dstPort"] = connection.dst_port();
    prompt.info["protocol"] = text(connection.protocol()).toUpper();
    prompt.info["checksums"] = checksums;
    prompt.info["tree"] = tree;
    m_prompts.append(prompt);

    if (m_prompt.isEmpty())
        showNextPrompt();
}

void Backend::showNextPrompt() {
    if (!m_prompt.isEmpty() || m_prompts.isEmpty())
        return;
    const PendingPrompt next = m_prompts.takeFirst();
    m_prompt = next.info;
    m_promptSeconds = m_promptTimeout;
    if (m_promptTimeout > 0)
        m_promptTimer.start();
    emit promptChanged();
    emit promptActiveChanged();
    emit promptSecondsChanged();
    emit promptShown();
}

void Backend::finishPrompt() {
    if (m_prompt.isEmpty())
        return;
    m_promptTimer.stop();
    m_prompt.clear();
    emit promptChanged();
    emit promptActiveChanged();
    if (!m_prompts.isEmpty())
        showNextPrompt();
}

void Backend::answerPrompt(const QString &verdict, const QString &duration) {
    if (m_prompt.isEmpty())
        return;

    QString action = verdict == "allow" || verdict == "reject" ? verdict : "deny";
    QString length = duration;
    if (length != "always" && length != "until restart" && length != "once")
        length = "once";

    const std::uint64_t id = m_prompt.value("id").toULongLong();
    const QString processPath = m_prompt.value("path").toString();
    const QString name = processName(processPath, m_prompt.value("args").toStringList());

    RuleData rule;
    rule.name = length == "once" ? QStringLiteral("snitch-once-%1").arg(id)
                                 : uniqueRuleName(QStringLiteral("%1-%2").arg(action, slug(name).isEmpty() ? QStringLiteral("app") : slug(name)));
    rule.description = tr("Created from a connection by %1.").arg(name.isEmpty() ? tr("an app") : name);
    rule.action = action;
    rule.duration = length;
    rule.enabled = true;
    rule.created = QDateTime::currentSecsSinceEpoch();
    rule.operatorType = "simple";
    rule.operatorOperand = processPath.isEmpty() ? QStringLiteral("true") : QStringLiteral("process.path");
    rule.operatorData = processPath;
    rule.conditions.append({rule.operatorType, rule.operatorOperand, rule.operatorData, false});

    m_server->answer(id, toProtocol(rule));
    if (length != "once") {
        m_ruleData.append(rule);
        rebuildRules();
        m_stats["rules"] = m_ruleData.size();
        emit statsChanged();
    }
    setStatus(length == "once" ? tr("Answered once.") : tr("Rule saved for %1.").arg(rule.name));
    finishPrompt();
}

QString Backend::uniqueRuleName(const QString &base, const QString &except) const {
    QSet<QString> names;
    for (const RuleData &rule : m_ruleData)
        if (rule.name != except)
            names.insert(rule.name);
    QString candidate = base;
    int suffix = 2;
    while (names.contains(candidate))
        candidate = QStringLiteral("%1-%2").arg(base).arg(suffix++);
    return candidate;
}

RuleData *Backend::findRule(const QString &name) {
    for (RuleData &rule : m_ruleData)
        if (rule.name == name)
            return &rule;
    return nullptr;
}

void Backend::rebuildRules() {
    m_rules.clear();
    for (const RuleData &rule : m_ruleData)
        m_rules.append(ruleMap(rule));
    emit rulesChanged();
}

bool Backend::sendRuleNotification(protocol::Action action, const RuleData &rule) {
    protocol::Notification notification;
    notification.set_id(static_cast<std::uint64_t>(m_nextNotificationId++));
    notification.set_type(action);
    *notification.add_rules() = toProtocol(rule);
    if (!m_server || !m_server->send(notification)) {
        setError(tr("Not connected to opensnitchd, so the change was not sent."));
        return false;
    }
    return true;
}

QString Backend::saveRule(const QVariantMap &rule) {
    const QString processPath = rule.value("processPath").toString().trimmed();
    const QString destHost = rule.value("destHost").toString().trimmed();
    const QString destIp = rule.value("destIp").toString().trimmed();
    const QString destPort = rule.value("destPort").toString().trimmed();
    const QString protocol = rule.value("protocol").toString().trimmed().toLower();

    QList<RuleCondition> conditions;
    if (!processPath.isEmpty())
        conditions.append({"simple", "process.path", processPath, false});
    if (!destHost.isEmpty())
        conditions.append({"simple", "dest.host", destHost, false});
    if (!destIp.isEmpty())
        conditions.append({"simple", "dest.ip", destIp, false});
    bool portOk = false;
    const int port = destPort.toInt(&portOk);
    if (portOk && port > 0 && port <= 65535)
        conditions.append({"simple", "dest.port", QString::number(port), false});
    if (protocol == "tcp" || protocol == "udp")
        conditions.append({"simple", "protocol", protocol, false});
    if (conditions.isEmpty())
        return tr("Give the rule at least one condition: a process, a host, an address, a port or a protocol.");

    QString action = rule.value("action").toString();
    if (action != "allow" && action != "deny" && action != "reject")
        action = "allow";
    QString duration = rule.value("duration").toString();
    if (duration != "once" && duration != "until restart" && duration != "always")
        duration = "until restart";

    QString name = rule.value("name").toString().trimmed();
    const bool editing = rule.value("editing").toBool();
    RuleData *existing = editing && !name.isEmpty() ? findRule(name) : nullptr;
    if (editing && !existing)
        return tr("That rule is no longer in the list. Reconnect to refresh it.");
    if (!editing && !name.isEmpty() && findRule(name))
        return tr("A rule named %1 already exists.").arg(name);
    if (name.isEmpty()) {
        QString base = slug(processPath.isEmpty() ? destHost : baseName(processPath));
        if (base.isEmpty())
            base = QStringLiteral("rule");
        name = uniqueRuleName(QStringLiteral("%1-%2").arg(action, base));
    }

    RuleData data;
    data.name = name;
    data.description = rule.value("description").toString();
    data.action = action;
    data.duration = duration;
    data.enabled = rule.value("enabled", true).toBool();
    data.precedence = existing ? existing->precedence : false;
    data.nolog = existing ? existing->nolog : false;
    data.created = existing && existing->created > 0 ? existing->created : QDateTime::currentSecsSinceEpoch();
    data.conditions = conditions;
    if (conditions.size() == 1) {
        data.operatorType = "simple";
        data.operatorOperand = conditions.constFirst().operand;
        data.operatorData = conditions.constFirst().data;
    } else {
        data.operatorType = "list";
        data.operatorOperand = "list";
    }

    if (!m_connected) {
        const QString error = tr("Not connected to opensnitchd, so the rule was not saved.");
        setError(error);
        return error;
    }
    if (!sendRuleNotification(protocol::CHANGE_RULE, data))
        return m_lastError;

    if (existing)
        *existing = data;
    else
        m_ruleData.append(data);
    rebuildRules();
    setStatus(tr("Rule %1 saved.").arg(name));
    return {};
}

bool Backend::setRuleEnabled(const QString &name, bool enabled) {
    RuleData *rule = findRule(name);
    if (!rule) {
        setError(tr("No rule named %1.").arg(name));
        return false;
    }
    RuleData changed = *rule;
    changed.enabled = enabled;
    if (!m_connected) {
        setError(tr("Not connected to opensnitchd, so the rule was not changed."));
        return false;
    }
    if (!sendRuleNotification(enabled ? protocol::ENABLE_RULE : protocol::DISABLE_RULE, changed))
        return false;
    *rule = changed;
    rebuildRules();
    setStatus(enabled ? tr("%1 enabled.").arg(name) : tr("%1 disabled.").arg(name));
    return true;
}

bool Backend::deleteRule(const QString &name) {
    RuleData *rule = findRule(name);
    if (!rule) {
        setError(tr("No rule named %1.").arg(name));
        return false;
    }
    if (!m_connected) {
        setError(tr("Not connected to opensnitchd, so the rule was not deleted."));
        return false;
    }
    if (!sendRuleNotification(protocol::DELETE_RULE, *rule))
        return false;
    m_ruleData.erase(std::remove_if(m_ruleData.begin(), m_ruleData.end(),
                                   [&name](const RuleData &item) { return item.name == name; }),
                     m_ruleData.end());
    rebuildRules();
    m_stats["rules"] = m_ruleData.size();
    emit statsChanged();
    setStatus(tr("%1 deleted.").arg(name));
    return true;
}

void Backend::clearEvents() {
    if (m_events.isEmpty())
        return;
    m_events.clear();
    emit eventsChanged();
}

void Backend::loadDemo(bool withPrompt) {
    m_promptTimer.stop();
    m_prompt.clear();
    m_prompts.clear();
    m_ruleData.clear();
    m_rules.clear();
    m_events.clear();
    m_alerts.clear();
    m_stats.clear();
    m_demo = true;
    m_useUserSettings = false;
    m_connected = true;
    m_streamOpen = true;
    m_listening = true;
    m_daemonName = QStringLiteral("omarchy");
    m_daemonVersion = QStringLiteral("1.8.0");
    m_firewallRunning = true;
    m_daemonConfig = QVariantMap{
        {"defaultAction", "allow"}, {"interceptUnknown", false}, {"firewall", "nftables"},
        {"rulesPath", "/etc/opensnitchd/rules"}, {"procMonitor", "ebpf"}, {"logLevel", 2}};

    auto add = [this](const QString &name, const QString &description, const QString &action,
                      const QString &duration, const QList<RuleCondition> &conditions) {
        RuleData rule;
        rule.name = name;
        rule.description = description;
        rule.action = action;
        rule.duration = duration;
        rule.enabled = true;
        rule.created = QDateTime::currentSecsSinceEpoch() - 86400;
        rule.conditions = conditions;
        if (conditions.size() == 1) {
            rule.operatorType = "simple";
            rule.operatorOperand = conditions.constFirst().operand;
            rule.operatorData = conditions.constFirst().data;
        } else {
            rule.operatorType = "list";
            rule.operatorOperand = "list";
        }
        m_ruleData.append(rule);
    };

    add("allow-firefox", "Daily browsing", "allow", "always",
        {{"simple", "process.path", "/usr/bin/firefox", false}});
    add("allow-dnscrypt-proxy", "Encrypted DNS", "allow", "always",
        {{"simple", "process.path", "/usr/bin/dnscrypt-proxy", false}});
    add("deny-telemetry-helper", "Unknown updater seen on the wire", "deny", "always",
        {{"simple", "process.path", "/usr/lib/telemetry-helper", false}});
    add("allow-spotify", "Music while working", "allow", "until restart",
        {{"simple", "process.path", "/usr/bin/spotify", false}});
    add("warn-git-http", "Git over plain HTTP is worth a look", "reject", "always",
        {{"simple", "process.path", "/usr/bin/git", false},
         {"simple", "dest.port", "80", false}});
    rebuildRules();

    auto event = [](const QString &time, const QString &process, const QString &path, const QString &host,
                    const QString &ip, int port, const QString &protocol, const QString &action,
                    const QString &rule) {
        QVariantMap map;
        map["time"] = time;
        map["timeMs"] = QDateTime::currentMSecsSinceEpoch();
        map["process"] = process;
        map["path"] = path;
        map["args"] = QStringList{path, "--background"};
        map["cmdline"] = path + " --background";
        map["cwd"] = "/home/mayank";
        map["pid"] = 4242;
        map["uid"] = 1000;
        map["src"] = "192.168.1.24";
        map["srcPort"] = 51842;
        map["dstHost"] = host;
        map["dstIp"] = ip;
        map["dst"] = host.isEmpty() ? ip : host;
        map["dstPort"] = port;
        map["protocol"] = protocol;
        map["action"] = action;
        map["rule"] = rule;
        return map;
    };

    m_events = {
        event("2026-11-29 09:41:02", "firefox", "/usr/bin/firefox", "github.com", "140.82.112.3", 443, "TCP", "allow", "allow-firefox"),
        event("2026-11-29 09:40:58", "spotify", "/usr/bin/spotify", "audio-fa.scdn.co", "35.186.224.25", 443, "TCP", "allow", "allow-spotify"),
        event("2026-11-29 09:40:31", "dnscrypt-proxy", "/usr/bin/dnscrypt-proxy", "", "9.9.9.9", 443, "UDP", "allow", "allow-dnscrypt-proxy"),
        event("2026-11-29 09:40:12", "code", "/usr/bin/code", "marketplace.visualstudio.com", "13.107.42.18", 443, "TCP", "ignored", ""),
        event("2026-11-29 09:39:57", "telemetry-helper", "/usr/lib/telemetry-helper", "collect.example.net", "34.120.208.123", 443, "TCP", "deny", "deny-telemetry-helper"),
        event("2026-11-29 09:39:22", "git", "/usr/bin/git", "raw.example.org", "203.0.113.9", 80, "TCP", "reject", "warn-git-http"),
        event("2026-11-29 09:38:44", "firefox", "/usr/bin/firefox", "fonts.gstatic.com", "142.250.183.99", 443, "TCP", "allow", "allow-firefox"),
        event("2026-11-29 09:38:03", "alacritty", "/usr/bin/alacritty", "api.github.com", "140.82.112.6", 443, "TCP", "ignored", ""),
    };
    emit eventsChanged();

    m_stats = QVariantMap{
        {"connections", 1842}, {"accepted", 1710}, {"dropped", 12}, {"ignored", 120},
        {"ruleHits", 1698}, {"ruleMisses", 144}, {"rules", m_ruleData.size()},
        {"uptime", 12 * 3600 + 41 * 60}, {"dnsResponses", 908}};
    emit statsChanged();

    m_alerts = {
        QVariantMap{{"time", "09:38:10"}, {"type", "warning"}, {"priority", 1},
                    {"text", "The nftables queue is 70% full. A slow answer to a prompt can drop packets."},
                    {"process", ""}, {"dst", ""}},
        QVariantMap{{"time", "09:41:02"}, {"type", "info"}, {"priority", 0},
                    {"text", "Rule allow-firefox matched."}, {"process", "firefox"},
                    {"dst", "github.com"}}};
    emit alertsChanged();
    emit demoChanged();
    emit connectedChanged();
    emit listeningChanged();
    emit streamOpenChanged();
    emit daemonChanged();
    setStatus(tr("Demo data — nothing is intercepted."));

    if (withPrompt) {
        m_prompt = {
            {"id", QVariant::fromValue<qulonglong>(1)},
            {"process", "firefox"},
            {"path", "/usr/bin/firefox"},
            {"args", QStringList{"/usr/bin/firefox", "--new-window", "https://github.com/omacom/omarchy"}},
            {"cmdline", "/usr/bin/firefox --new-window https://github.com/omacom/omarchy"},
            {"cwd", "/home/mayank"},
            {"pid", 4242},
            {"uid", 1000},
            {"src", "192.168.1.24"},
            {"srcPort", 51852},
            {"dstHost", "github.com"},
            {"dstIp", "140.82.112.3"},
            {"dst", "github.com"},
            {"dstPort", 443},
            {"protocol", "TCP"},
            {"checksums", QVariantMap{{"sha1", "3f786850e387550fdab836ed7e6dc881de23001b"}}},
            {"tree", QVariantList{}}
        };
        m_promptSeconds = m_promptTimeout;
        m_promptTimer.start();
        emit promptChanged();
        emit promptActiveChanged();
        emit promptSecondsChanged();
    }
}

void Backend::setPromptTimeout(int seconds) {
    const int clamped = std::clamp(seconds, 5, 110);
    if (clamped == m_promptTimeout)
        return;
    m_promptTimeout = clamped;
    if (promptActive())
        m_promptSeconds = std::min(m_promptSeconds, clamped);
    if (m_useUserSettings)
        m_settings.setValue("promptTimeout", m_promptTimeout);
    applySettingsToServer();
    emit settingsChanged();
}

void Backend::setDefaultAction(const QString &action) {
    const QString next = action == "deny" ? "deny" : "allow";
    if (next == m_defaultAction)
        return;
    m_defaultAction = next;
    if (m_useUserSettings)
        m_settings.setValue("defaultAction", m_defaultAction);
    applySettingsToServer();
    emit settingsChanged();
}

void Backend::setNotificationsEnabled(bool enabled) {
    if (enabled == m_notificationsEnabled)
        return;
    m_notificationsEnabled = enabled;
    if (m_useUserSettings)
        m_settings.setValue("notifications", m_notificationsEnabled);
    emit settingsChanged();
}

void Backend::setPromptsEnabled(bool enabled) {
    if (enabled == m_promptsEnabled)
        return;
    m_promptsEnabled = enabled;
    if (m_useUserSettings)
        m_settings.setValue("promptsEnabled", m_promptsEnabled);
    emit settingsChanged();

    if (!enabled) {
        // Everything already waiting is allowed rather than left to time out.
        m_prompts.clear();
        while (!m_prompt.isEmpty())
            answerPrompt("allow", "once");
        setStatus(tr("Allowing unmatched connections without asking."));
    } else {
        setStatus(tr("Asking before unmatched connections go out."));
    }
}

void Backend::setStartAtLogin(bool enabled) {
    if (enabled == m_startAtLogin || !m_useUserSettings)
        return;
    const QString path = autostartPath();
    if (enabled) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            setError(tr("Could not write %1.").arg(path));
            return;
        }
        file.write("[Desktop Entry]\n"
                   "Type=Application\n"
                   "Name=Snitch\n"
                   "Comment=Ask before programs connect to the network\n"
                   "Exec=snitch --background\n"
                   "Icon=snitch\n"
                   "Terminal=false\n"
                   "X-GNOME-Autostart-enabled=true\n");
        if (!file.commit()) {
            setError(tr("Could not write %1.").arg(path));
            return;
        }
    } else if (!QFile::remove(path)) {
        setError(tr("Could not remove %1.").arg(path));
        return;
    }
    m_startAtLogin = enabled;
    emit settingsChanged();
}
