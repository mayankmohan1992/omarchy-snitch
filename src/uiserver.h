#pragma once

// The OpenSnitch UI service, in C++.
//
// The daemon is the gRPC *client*: it dials the socket this server listens on,
// subscribes, pings once a second with statistics and events, keeps a
// notification stream open for rule changes, and blocks on AskRule() until a
// person decides about a new connection. This class only speaks gRPC; Backend
// owns the state and the Qt side. Callbacks run on gRPC threads.

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include <grpcpp/grpcpp.h>

#include "ui.grpc.pb.h"

class UiServer final : public protocol::UI::Service {
public:
    struct Callbacks {
        std::function<void(const protocol::ClientConfig &)> onSubscribe;
        std::function<void(const protocol::PingRequest &)> onPing;
        std::function<void(const protocol::Alert &)> onAlert;
        // A connection is waiting for a verdict. answer() must be called with
        // this id, or the timeout rule is used when the daemon gives up.
        std::function<void(std::uint64_t, const protocol::Connection &)> onAsk;
        std::function<void(const protocol::NotificationReply &)> onReply;
        // True when the daemon's notification stream opens or closes.
        std::function<void(bool)> onStream;
        std::function<void(const std::string &)> onError;
    };

    explicit UiServer(Callbacks callbacks);
    ~UiServer() override;

    UiServer(const UiServer &) = delete;
    UiServer &operator=(const UiServer &) = delete;

    // Binds and starts. `address` is a gRPC target such as
    // "unix:///tmp/osui.sock"; error says why it failed.
    bool start(const std::string &address, std::string *error);
    void stop();
    bool running() const { return m_running.load(); }

    // Sends a notification over the daemon's stream. False when no daemon is
    // connected yet; the change is still in the app's rule list.
    bool send(const protocol::Notification &notification);

    // Resolves the AskRule() call waiting under `id`; later calls are ignored.
    void answer(std::uint64_t id, const protocol::Rule &rule);

    // The verdict used when a prompt is not answered in time. "allow" keeps
    // the desktop online; "deny" is the stricter firewall default.
    void setDefaultAction(const std::string &action);
    // 0 waits until the daemon's own 120 s deadline.
    void setAskTimeout(int seconds);

    // gRPC service.
    grpc::Status Ping(grpc::ServerContext *context, const protocol::PingRequest *request,
                      protocol::PingReply *reply) override;
    grpc::Status AskRule(grpc::ServerContext *context, const protocol::Connection *request,
                         protocol::Rule *reply) override;
    grpc::Status Subscribe(grpc::ServerContext *context, const protocol::ClientConfig *request,
                           protocol::ClientConfig *reply) override;
    grpc::Status Notifications(grpc::ServerContext *context,
                               grpc::ServerReaderWriter<protocol::Notification, protocol::NotificationReply> *stream) override;
    grpc::Status PostAlert(grpc::ServerContext *context, const protocol::Alert *request,
                           protocol::MsgResponse *reply) override;

private:
    struct AskState {
        std::promise<protocol::Rule> promise;
        std::atomic<bool> answered{false};
    };

    struct StreamState {
        grpc::ServerReaderWriter<protocol::Notification, protocol::NotificationReply> *stream = nullptr;
        grpc::ServerContext *context = nullptr;
        std::mutex mutex;
        std::condition_variable wake;
        std::deque<protocol::Notification> queue;
        bool closed = false;
        std::thread writer;
    };

    protocol::Rule timeoutRule() const;

    Callbacks m_callbacks;
    std::unique_ptr<grpc::Server> m_server;
    std::atomic<bool> m_running{false};

    std::mutex m_streamMutex;
    std::shared_ptr<StreamState> m_stream;

    std::mutex m_askMutex;
    std::map<std::uint64_t, std::shared_ptr<AskState>> m_asks;
    std::uint64_t m_nextAsk = 1;

    mutable std::mutex m_settingsMutex;
    std::string m_defaultAction = "allow";
    int m_askTimeout = 30;
};
