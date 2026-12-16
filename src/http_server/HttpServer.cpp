#include <shop/HttpServer.h>
#include <shop/Application.h>
#include <shop/JsonCodec.h>
#include <shop/WebAssets.h>
#include <httplib.h>
#include <condition_variable>
#include <chrono>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace shop {
class HttpServerState {
private:
    Application& application_;
    std::string token_;
    std::string authority_;
    std::string origin_;
    httplib::Server server_;
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable changed_;
    bool exitRequested_ = false;
    bool finished_ = false;
private:
    static void Error(httplib::Response& response, int status, const std::string& code, const std::string& message);
    bool Authorize(const httplib::Request& request, httplib::Response& response);
    void Configure();
    void Trade(const httplib::Request& request, httplib::Response& response, CommandType type);
    void Asset(const httplib::Request& request, httplib::Response& response);
    void Listen();
    void Stop() noexcept;
public:
    HttpServerState(Application& application, const std::string& token);
    ~HttpServerState();
    std::string Start();
    void Wait();
};

HttpServerState::HttpServerState(Application& application, const std::string& token)
    : application_(application), token_(token) {}

HttpServerState::~HttpServerState()
{
    Stop();
}

void HttpServerState::Error(httplib::Response& response, int status, const std::string& code, const std::string& message)
{
    response.status = status;
    const auto body = JsonCodec::Error(code, message);
    response.set_content(body, "application/json; charset=utf-8");
}

bool HttpServerState::Authorize(const httplib::Request& request, httplib::Response& response)
{
    const auto host = request.get_header_value("Host");
    const auto origin = request.get_header_value("Origin");
    const auto fetchSite = request.get_header_value("Sec-Fetch-Site");
    const bool hasOrigin = !origin.empty();
    if (host != authority_ || (hasOrigin && origin != origin_) || fetchSite == "cross-site") {
        Error(response, 403, "forbidden", "Запрос с постороннего адреса запрещён.");
        return false;
    }
    if (request.method == "POST") {
        const auto token = request.get_header_value("X-Session-Token");
        const auto contentType = request.get_header_value("Content-Type");
        const bool json = contentType == "application/json" || contentType == "application/json; charset=utf-8";
        if (token != token_ || origin != origin_) {
            Error(response, 403, "session_expired", "Сессия устарела или недействительна. Обновите страницу приложения.");
            return false;
        }
        if (!json) {
            Error(response, 415, "content_type", "Ожидается запрос application/json.");
            return false;
        }
    }
    return true;
}

void HttpServerState::Asset(const httplib::Request& request, httplib::Response& response)
{
    auto asset = WebAssets::Find(request.path);
    if (!asset.found) {
        Error(response, 404, "not_found", "Ресурс не найден.");
        return;
    }
    if (request.path == "/") {
        const auto marker = asset.content.find("SESSION_TOKEN_PLACEHOLDER");
        if (marker == std::string::npos) {
            throw std::runtime_error("Отсутствует точка подключения сессии.");
        }
        asset.content.replace(marker, 25, token_);
    }
    response.set_content(asset.content, asset.contentType);
}

void HttpServerState::Trade(const httplib::Request& request, httplib::Response& response, CommandType type)
{
    try {
        const auto command = JsonCodec::DecodeCommand(request.body, type);
        const auto result = application_.Execute(command);
        const auto body = JsonCodec::Command(result);
        response.status = result.result.code == "command_conflict" ? 409 : 200;
        response.set_content(body, "application/json; charset=utf-8");
    } catch (const std::invalid_argument& error) {
        const std::string message = error.what();
        Error(response, 400, "invalid_request", message);
    }
}

void HttpServerState::Configure()
{
    server_.set_payload_max_length(4096);
    server_.set_read_timeout(5, 0);
    server_.set_write_timeout(5, 0);
    server_.set_keep_alive_max_count(20);
    server_.set_pre_routing_handler([this](const httplib::Request& request, httplib::Response& response) {
        response.set_header("Cache-Control", "no-store");
        response.set_header("X-Content-Type-Options", "nosniff");
        response.set_header("X-Frame-Options", "DENY");
        response.set_header("Referrer-Policy", "no-referrer");
        response.set_header("Cross-Origin-Resource-Policy", "same-origin");
        response.set_header("Content-Security-Policy", "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data:; connect-src 'self'; base-uri 'none'; form-action 'self'; frame-ancestors 'none'");
        const bool authorized = Authorize(request, response);
        return authorized ? httplib::Server::HandlerResponse::Unhandled : httplib::Server::HandlerResponse::Handled;
    });
    server_.set_exception_handler([](const httplib::Request&, httplib::Response& response, std::exception_ptr) {
        Error(response, 503, "storage_unavailable", "Не удалось подтвердить действие. Проверьте запись в папку, свободное место и блокировку базы. Повторите тот же запрос, чтобы уточнить результат.");
    });
    server_.set_error_handler([](const httplib::Request&, httplib::Response& response) {
        const bool empty = response.body.empty();
        if (empty) {
            const int status = response.status;
            Error(response, status, "http_error", "Запрос не поддерживается или превышает допустимый размер.");
        }
    });
    server_.Get("/", [this](const httplib::Request& request, httplib::Response& response) { Asset(request, response); });
    server_.Get("/assets/.*", [this](const httplib::Request& request, httplib::Response& response) { Asset(request, response); });
    server_.Get("/api/state", [this](const httplib::Request&, httplib::Response& response) {
        const auto state = application_.State();
        const auto body = JsonCodec::State(state);
        response.set_content(body, "application/json; charset=utf-8");
    });
    server_.Get("/api/operations", [this](const httplib::Request&, httplib::Response& response) {
        const auto operations = application_.Operations();
        const auto body = JsonCodec::Operations(operations);
        response.set_content(body, "application/json; charset=utf-8");
    });
    server_.Post("/api/supply", [this](const httplib::Request& request, httplib::Response& response) { Trade(request, response, CommandType::Supply); });
    server_.Post("/api/sale", [this](const httplib::Request& request, httplib::Response& response) { Trade(request, response, CommandType::Sale); });
    server_.Post("/api/exit", [this](const httplib::Request&, httplib::Response& response) {
        application_.RequestStop();
        response.status = 200;
        response.set_header("Connection", "close");
        const std::string body = "{\"message\":\"Приложение закрыто. Вкладку можно закрыть.\"}";
        const auto length = body.size();
        // The provider's releaser runs when the response is destroyed, after the write attempt.
        response.set_content_provider(length, "application/json; charset=utf-8",
            [body](std::size_t offset, std::size_t count, httplib::DataSink& sink) {
                const auto* data = body.data();
                const auto* chunk = data + offset;
                return sink.write(chunk, count);
            },
            [this](bool) {
                const std::lock_guard lock(mutex_);
                exitRequested_ = true;
                changed_.notify_all();
            });
    });
}

void HttpServerState::Listen()
{
    try {
        server_.listen_after_bind();
    } catch (...) {
        // Communicate failure to the owning host instead of escaping the worker thread.
    }
    const std::lock_guard lock(mutex_);
    finished_ = true;
    changed_.notify_all();
}

std::string HttpServerState::Start()
{
    const int port = server_.bind_to_any_port("127.0.0.1", 0);
    if (port <= 0) {
        throw std::runtime_error("Не удалось запустить локальный сервер на 127.0.0.1.");
    }
    const auto portText = std::to_string(port);
    authority_ = "127.0.0.1:" + portText;
    origin_ = "http://" + authority_;
    Configure();
    worker_ = std::thread([this] { Listen(); });
    const auto started = std::chrono::steady_clock::now();
    const std::chrono::seconds timeout(5);
    const auto deadline = started + timeout;
    const std::chrono::milliseconds interval(10);
    std::unique_lock lock(mutex_);
    while (!finished_) {
        const bool running = server_.is_running();
        if (running) {
            return origin_ + "/";
        }
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            break;
        }
        changed_.wait_for(lock, interval);
    }
    throw std::runtime_error("Локальный сервер не смог начать работу.");
}

void HttpServerState::Stop() noexcept
{
    server_.stop();
    const bool joinable = worker_.joinable();
    if (joinable) {
        worker_.join();
    }
}

void HttpServerState::Wait()
{
    bool requested = false;
    {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [this] { return exitRequested_ || finished_; });
        requested = exitRequested_;
    }
    Stop();
    if (!requested) {
        throw std::runtime_error("Локальный сервер неожиданно остановился. Подтверждённые действия сохранены.");
    }
}

HttpServer::HttpServer(Application& application, const std::string& sessionToken)
{
    state_ = std::make_unique<HttpServerState>(application, sessionToken);
}

HttpServer::~HttpServer() = default;

std::string HttpServer::Start()
{
    return state_->Start();
}

void HttpServer::Wait()
{
    state_->Wait();
}
}
