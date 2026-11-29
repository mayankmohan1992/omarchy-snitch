#pragma once

#include <QList>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <cstdint>
#include <memory>

#include "ui.pb.h"

class UiServer;

// One rule as the daemon understands it, flattened enough for the editor.
struct RuleCondition {
    QString type;
    QString operand;
    QString data;
    bool sensitive = false;
};

struct RuleData {
    QString name;
    QString description;
    QString action;
    QString duration;
    bool enabled = true;
    bool precedence = false;
    bool nolog = false;
    qint64 created = 0;
    QString operatorType;
    QString operatorOperand;
    QString operatorData;
    bool operatorSensitive = false;
    QList<RuleCondition> conditions;
};

// The app's state and the Qt side of the OpenSnitch UI service.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool listening READ listening NOTIFY listeningChanged)
    Q_PROPERTY(bool demo READ demo NOTIFY demoChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(bool streamOpen READ streamOpen NOTIFY streamOpenChanged)
    Q_PROPERTY(QString socketAddress READ socketAddress NOTIFY socketAddressChanged)
    Q_PROPERTY(QString daemonName READ daemonName NOTIFY daemonChanged)
    Q_PROPERTY(QString daemonVersion READ daemonVersion NOTIFY daemonChanged)
    Q_PROPERTY(bool firewallRunning READ firewallRunning NOTIFY daemonChanged)
    Q_PROPERTY(QVariantList rules READ rules NOTIFY rulesChanged)
    Q_PROPERTY(int ruleCount READ ruleCount NOTIFY rulesChanged)
    Q_PROPERTY(QVariantList events READ events NOTIFY eventsChanged)
    Q_PROPERTY(int eventCount READ eventCount NOTIFY eventsChanged)
    Q_PROPERTY(QVariantList alerts READ alerts NOTIFY alertsChanged)
    Q_PROPERTY(int alertCount READ alertCount NOTIFY alertsChanged)
    Q_PROPERTY(QVariantMap stats READ stats NOTIFY statsChanged)
    Q_PROPERTY(QVariantMap daemonConfig READ daemonConfig NOTIFY daemonChanged)
    Q_PROPERTY(QVariantMap prompt READ prompt NOTIFY promptChanged)
    Q_PROPERTY(bool promptActive READ promptActive NOTIFY promptActiveChanged)
    Q_PROPERTY(int promptSeconds READ promptSeconds NOTIFY promptSecondsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString protocolWarning READ protocolWarning NOTIFY protocolWarningChanged)
    Q_PROPERTY(int promptTimeout READ promptTimeout WRITE setPromptTimeout NOTIFY settingsChanged)
    Q_PROPERTY(QString defaultAction READ defaultAction WRITE setDefaultAction NOTIFY settingsChanged)
    Q_PROPERTY(bool notificationsEnabled READ notificationsEnabled WRITE setNotificationsEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool startAtLogin READ startAtLogin WRITE setStartAtLogin NOTIFY settingsChanged)
    Q_PROPERTY(bool promptsEnabled READ promptsEnabled WRITE setPromptsEnabled NOTIFY settingsChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    // Tests bind a private socket; the app uses start().
    explicit Backend(const QString &socketAddress, QObject *parent = nullptr);
    ~Backend() override;

    bool listening() const { return m_listening; }
    bool demo() const { return m_demo; }
    bool connected() const { return m_connected; }
    bool streamOpen() const { return m_streamOpen; }
    QString socketAddress() const { return m_socketAddress; }
    QString daemonName() const { return m_daemonName; }
    QString daemonVersion() const { return m_daemonVersion; }
    bool firewallRunning() const { return m_firewallRunning; }
    QVariantList rules() const { return m_rules; }
    int ruleCount() const { return m_rules.size(); }
    QVariantList events() const { return m_events; }
    int eventCount() const { return m_events.size(); }
    QVariantList alerts() const { return m_alerts; }
    int alertCount() const { return m_alerts.size(); }
    QVariantMap stats() const { return m_stats; }
    QVariantMap daemonConfig() const { return m_daemonConfig; }
    QVariantMap prompt() const { return m_prompt; }
    bool promptActive() const { return !m_prompt.isEmpty(); }
    int promptSeconds() const { return m_promptSeconds; }
    QString lastError() const { return m_lastError; }
    QString statusMessage() const { return m_statusMessage; }
    QString protocolWarning() const { return m_protocolWarning; }
    int promptTimeout() const { return m_promptTimeout; }
    QString defaultAction() const { return m_defaultAction; }
    bool notificationsEnabled() const { return m_notificationsEnabled; }
    bool startAtLogin() const { return m_startAtLogin; }
    bool promptsEnabled() const { return m_promptsEnabled; }

    // The app's settings are read once, in the constructor; the test
    // constructor takes its own socket and leaves the user's alone.
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void reconnect();
    bool listen(const QString &address);
    // Opens a notification about the pending connection, for when the window
    // is behind something else.
    Q_INVOKABLE void notifyPrompt();
    Q_INVOKABLE void dismissError();

    // AskRule() is waiting until one of these is called.
    Q_INVOKABLE void answerPrompt(const QString &verdict, const QString &duration = "once");
    // Empty on success, otherwise the reason the editor shows.
    Q_INVOKABLE QString saveRule(const QVariantMap &rule);
    Q_INVOKABLE bool setRuleEnabled(const QString &name, bool enabled);
    Q_INVOKABLE bool deleteRule(const QString &name);
    Q_INVOKABLE void clearEvents();
    // Sample data for `snitch --demo`, the README screenshot and design
    // checks. It never opens a socket and changes nothing on disk.
    void loadDemo(bool withPrompt);

    void setPromptTimeout(int seconds);
    void setDefaultAction(const QString &action);
    void setNotificationsEnabled(bool enabled);
    void setStartAtLogin(bool enabled);
    void setPromptsEnabled(bool enabled);

signals:
    void listeningChanged();
    void demoChanged();
    void connectedChanged();
    void streamOpenChanged();
    void socketAddressChanged();
    void daemonChanged();
    void rulesChanged();
    void eventsChanged();
    void alertsChanged();
    void statsChanged();
    void promptChanged();
    void promptActiveChanged();
    void promptSecondsChanged();
    void lastErrorChanged();
    void statusMessageChanged();
    void protocolWarningChanged();
    void settingsChanged();
    // The window comes forward and tells the person a connection is waiting.
    void promptShown();

private:
    void wireServer();
    void rebuildRules();
    void handleSubscribe(const protocol::ClientConfig &config);
    void handlePing(const protocol::PingRequest &request);
    void handleAlert(const protocol::Alert &alert);
    void handleAsk(std::uint64_t id, const protocol::Connection &connection);
    void showNextPrompt();
    void finishPrompt();
    void setError(const QString &error);
    void setStatus(const QString &status);
    void applySettingsToServer();
    QString uniqueRuleName(const QString &base, const QString &except = {}) const;
    RuleData *findRule(const QString &name);
    bool sendRuleNotification(protocol::Action action, const RuleData &rule);

    std::unique_ptr<UiServer> m_server;
    QSettings m_settings;

    bool m_listening = false;
    bool m_demo = false;
    bool m_connected = false;
    bool m_streamOpen = false;
    bool m_firewallRunning = false;
    QString m_socketAddress;
    QString m_daemonName;
    QString m_daemonVersion;
    QString m_lastError;
    QString m_statusMessage;
    QString m_protocolWarning;

    QList<RuleData> m_ruleData;
    QVariantList m_rules;
    QVariantList m_events;
    QVariantList m_alerts;
    QVariantMap m_stats;
    QVariantMap m_daemonConfig;

    struct PendingPrompt {
        std::uint64_t id = 0;
        QVariantMap info;
        QString processPath;
    };
    QList<PendingPrompt> m_prompts;
    QVariantMap m_prompt;
    QTimer m_promptTimer;
    int m_promptSeconds = 0;
    int m_promptTimeout = 20;

    QString m_defaultAction = "allow";
    bool m_notificationsEnabled = true;
    bool m_startAtLogin = false;
    bool m_promptsEnabled = true;
    bool m_useUserSettings = true;
    int m_nextNotificationId = 1;
};
