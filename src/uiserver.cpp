#include "uiserver.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace {

protocol::Rule makeRule(const std::string &name, const std::string &action, const std::string &duration,
                        const std::string &operand, const std::string &data) {
    protocol::Rule rule;
    rule.set_name(name);
    rule.set_created(static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::seconds>(
                                                   std::chrono::system_clock::now().time_since_epoch())
                                                   .count()));
    rule.set_enabled(true);
    rule.set_precedence(false);
    rule.set_nolog(false);
    rule.set_action(action);
    rule.set_duration(duration);
    auto *op = rule.mutable_operator_();
    op->set_type("simple");
    op->set_operand(operand);
    op->set_data(data);
    op->set_sensitive(false);
    return rule;
}

} // namespace

UiServer::UiServer(Callbacks callbacks) : m_callbacks(std::move(callbacks)) {}

UiServer::~UiServer() {
    stop();
}

bool UiServer::start(const std::string &address, std::string *error) {
    if (m_running.load())
        return true;

    grpc::ServerBuilder builder;
    builder.AddListeningPort(address, grpc::InsecureServerCredentials());
    builder.RegisterService(this);
    // Alerts and statistics can carry a process tree and an environment.
    builder.SetMaxReceiveMessageSize(8 * 1024 * 1024);
    builder.SetMaxSendMessageSize(8 * 1024 * 1024);
    m_server = builder.BuildAndStart();
    if (!m_server) {
        if (error)
            *error = "Could not listen on " + address
                     + ". Another OpenSnitch UI may already be running, or the path is not writable.";
        return false;
    }
    m_running.store(true);
    return true;
}

void UiServer::stop() {
    if (!m_server) {
        m_running.store(false);
        return;
    }
    m_running.store(false);
    m_server->Shutdown(std::chrono::system_clock::now() + std::chrono::milliseconds(400));
    m_server->Wait();
    m_server.reset();

    std::lock_guard<std::mutex> lock(m_streamMutex);
    m_stream.reset();
}

void UiServer::setDefaultAction(const std::string &action) {
    std::lock_guard<std::mutex> lock(m_settingsMutex);
    m_defaultAction = action == "deny" ? "deny" : "allow";
}

void UiServer::setAskTimeout(int seconds) {
    std::lock_guard<std::mutex> lock(m_settingsMutex);
    m_askTimeout = seconds < 0 ? 0 : seconds;
}

bool UiServer::send(const protocol::Notification &notification) {
    std::shared_ptr<StreamState> stream;
    {
        std::lock_guard<std::mutex> lock(m_streamMutex);
        stream = m_stream;
    }
    if (!stream)
        return false;

    std::lock_guard<std::mutex> lock(stream->mutex);
    if (stream->closed)
        return false;
    stream->queue.push_back(notification);
    stream->wake.notify_one();
    return true;
}

void UiServer::answer(std::uint64_t id, const protocol::Rule &rule) {
    std::shared_ptr<AskState> state;
    {
        std::lock_guard<std::mutex> lock(m_askMutex);
        auto it = m_asks.find(id);
        if (it == m_asks.end())
            return;
        state = it->second;
    }
    if (state->answered.exchange(true))
        return;
    state->promise.set_value(rule);
}

protocol::Rule UiServer::timeoutRule() const {
    std::string action;
    {
        std::lock_guard<std::mutex> lock(m_settingsMutex);
        action = m_defaultAction;
    }
    // `true` matches the connection being asked about; a "once" rule is not
    // added to the loader, so it cannot affect anything else.
    return makeRule("snitch.timeout", action, "once", "true", "");
}

grpc::Status UiServer::Ping(grpc::ServerContext *, const protocol::PingRequest *request,
                            protocol::PingReply *reply) {
    if (m_callbacks.onPing)
        m_callbacks.onPing(*request);
    reply->set_id(request->id());
    return grpc::Status::OK;
}

grpc::Status UiServer::Subscribe(grpc::ServerContext *, const protocol::ClientConfig *request,
                                 protocol::ClientConfig *reply) {
    if (m_callbacks.onSubscribe)
        m_callbacks.onSubscribe(*request);
    // The daemon reads DefaultAction from this reply and applies its own
    // configuration otherwise; sending it back unchanged keeps its settings.
    *reply = *request;
    return grpc::Status::OK;
}

grpc::Status UiServer::AskRule(grpc::ServerContext *context, const protocol::Connection *request,
                               protocol::Rule *reply) {
    std::uint64_t id;
    std::shared_ptr<AskState> state;
    {
        std::lock_guard<std::mutex> lock(m_askMutex);
        id = m_nextAsk++;
        state = std::make_shared<AskState>();
        m_asks[id] = state;
    }

    if (m_callbacks.onAsk)
        m_callbacks.onAsk(id, *request);

    int seconds;
    {
        std::lock_guard<std::mutex> lock(m_settingsMutex);
        seconds = m_askTimeout;
    }
    // The daemon cancels the call at 120 s; answer before that so the verdict
    // is still ours rather than its own default.
    const auto limit = std::chrono::seconds(seconds > 0 ? std::min(seconds, 110) : 110);
    const auto begun = std::chrono::steady_clock::now();
    auto future = state->promise.get_future();

    protocol::Rule rule;
    bool answered = false;
    while (!context->IsCancelled()) {
        if (future.wait_for(std::chrono::milliseconds(100)) == std::future_status::ready) {
            rule = future.get();
            answered = true;
            break;
        }
        if (std::chrono::steady_clock::now() - begun >= limit)
            break;
    }
    if (!answered)
        rule = timeoutRule();

    {
        std::lock_guard<std::mutex> lock(m_askMutex);
        m_asks.erase(id);
    }
    *reply = rule;
    return grpc::Status::OK;
}

grpc::Status UiServer::Notifications(
    grpc::ServerContext *context,
    grpc::ServerReaderWriter<protocol::Notification, protocol::NotificationReply> *stream) {
    auto state = std::make_shared<StreamState>();
    state->stream = stream;
    state->context = context;
    {
        std::lock_guard<std::mutex> lock(m_streamMutex);
        m_stream = state;
    }
    if (m_callbacks.onStream)
        m_callbacks.onStream(true);

    // One thread writes what the app asks to send while this one reads the
    // daemon's replies; gRPC allows one read and one write at a time.
    state->writer = std::thread([state] {
        for (;;) {
            protocol::Notification notification;
            {
                std::unique_lock<std::mutex> lock(state->mutex);
                state->wake.wait(lock, [&] { return state->closed || !state->queue.empty(); });
                if (state->queue.empty())
                    break;
                notification = std::move(state->queue.front());
                state->queue.pop_front();
            }
            if (!state->stream->Write(notification)) {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->closed = true;
                state->context->TryCancel();
                break;
            }
        }
    });

    protocol::NotificationReply reply;
    while (stream->Read(&reply)) {
        if (m_callbacks.onReply)
            m_callbacks.onReply(reply);
    }

    {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->closed = true;
    }
    state->wake.notify_all();
    if (state->writer.joinable())
        state->writer.join();

    {
        std::lock_guard<std::mutex> lock(m_streamMutex);
        if (m_stream == state)
            m_stream.reset();
    }
    if (m_callbacks.onStream)
        m_callbacks.onStream(false);
    return grpc::Status::OK;
}

grpc::Status UiServer::PostAlert(grpc::ServerContext *, const protocol::Alert *request,
                                 protocol::MsgResponse *reply) {
    if (m_callbacks.onAlert)
        m_callbacks.onAlert(*request);
    reply->set_id(request->id());
    return grpc::Status::OK;
}
