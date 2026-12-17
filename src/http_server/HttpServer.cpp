#include <shop/HttpServer.h>
#include <shop/Application.h>
#include <shop/StateChanged.h>
#include <shop/CommandRejected.h>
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
    void Action(const httplib::Request& request, httplib::Response& response, CommandType type);
    void Query(const httplib::Request& request, httplib::Response& response, const std::string& kind);
    void SimulationRequest(const httplib::Request& request, httplib::Response& response);
    static std::int64_t PointParameter(const httplib::Request& request, std::int64_t fallback);
    static TableQuery TableParameters(const httplib::Request& request, bool operations);
    static std::optional<std::int64_t> ExpectedRevision(const httplib::Request& request);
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
    server_.set_exception_handler([](const httplib::Request&, httplib::Response& response, std::exception_ptr exception) {
        try {
            std::rethrow_exception(exception);
        } catch (const CommandRejected& error) {
            const auto status = error.Status();
            const auto code = error.Code();
            const std::string message = error.what();
            Error(response, status, code, message);
        } catch (const std::invalid_argument& error) {
            const std::string message = error.what();
            Error(response, 400, "invalid_request", message);
        } catch (...) {
            Error(response, 503, "storage_unavailable", "Не удалось подтвердить действие. Проверьте запись в папку, свободное место и блокировку базы. Повторите тот же запрос, чтобы уточнить результат.");
        }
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
    server_.Get("/api/state", [this](const httplib::Request& request, httplib::Response& response) {
        const auto point = PointParameter(request, 1);
        const auto state = application_.State(point);
        const auto body = JsonCodec::State(state);
        response.set_content(body, "application/json; charset=utf-8");
    });
    server_.Get("/api/journal", [this](const httplib::Request& request, httplib::Response& response) { Query(request, response, "journal"); });
    server_.Get(R"(/api/journal/([0-9]+))", [this](const httplib::Request& request, httplib::Response& response) { Query(request, response, "journal_detail"); });
    server_.Get("/api/operations", [this](const httplib::Request& request, httplib::Response& response) { Query(request, response, "operations"); });
    server_.Get("/api/products", [this](const httplib::Request& request, httplib::Response& response) { Query(request, response, "products"); });
    server_.Get(R"(/api/operations/([0-9]+))", [this](const httplib::Request& request, httplib::Response& response) { Query(request, response, "detail"); });
    server_.Get("/api/report", [this](const httplib::Request& request, httplib::Response& response) { Query(request, response, "report"); });
    server_.Get("/api/reconciliation", [this](const httplib::Request& request, httplib::Response& response) { Query(request, response, "reconciliation"); });
    server_.Post("/api/supply", [this](const httplib::Request& request, httplib::Response& response) { Trade(request, response, CommandType::Supply); });
    server_.Post("/api/sale", [this](const httplib::Request& request, httplib::Response& response) { Trade(request, response, CommandType::Sale); });
    server_.Post("/api/withdraw", [this](const httplib::Request& request, httplib::Response& response) { Action(request, response, CommandType::Withdraw); });
    server_.Post("/api/price", [this](const httplib::Request& request, httplib::Response& response) { Action(request, response, CommandType::Price); });
    server_.Get("/api/development", [this](const httplib::Request& request, httplib::Response& response) {
        const auto point = PointParameter(request, 1);
        const auto snapshot = application_.State(point);
        const auto body = JsonCodec::State(snapshot);
        response.set_content(body, "application/json; charset=utf-8");
    });
    server_.Post("/api/development/upgrade", [this](const httplib::Request& request, httplib::Response& response) { Action(request, response, CommandType::Upgrade); });
    server_.Post("/api/development/open-point", [this](const httplib::Request& request, httplib::Response& response) { Action(request, response, CommandType::OpenPoint); });
    server_.Post("/api/transfer", [this](const httplib::Request& request, httplib::Response& response) { Action(request, response, CommandType::Transfer); });
    server_.Post("/api/end-day", [this](const httplib::Request& request, httplib::Response& response) { SimulationRequest(request, response); });
    server_.Post("/api/simulation", [this](const httplib::Request& request, httplib::Response& response) { SimulationRequest(request, response); });
    server_.Get("/api/simulation", [this](const httplib::Request& request, httplib::Response& response) { SimulationRequest(request, response); });
    server_.Get(R"(/api/simulation/([a-zA-Z0-9-]{16,80}))", [this](const httplib::Request& request, httplib::Response& response) { SimulationRequest(request, response); });
    server_.Post(R"(/api/simulation/([a-zA-Z0-9-]{16,80})/stop)", [this](const httplib::Request& request, httplib::Response& response) { SimulationRequest(request, response); });
    server_.Get(R"(/api/days/([0-9]+))", [this](const httplib::Request& request, httplib::Response& response) { SimulationRequest(request, response); });
    server_.Get("/api/automation", [this](const httplib::Request& request, httplib::Response& response) {
        const auto point = PointParameter(request, 1);
        const auto snapshot = application_.AutomationRules(point);
        const auto body = JsonCodec::Automation(snapshot);
        response.set_content(body, "application/json; charset=utf-8");
    });
    server_.Post("/api/automation", [this](const httplib::Request& request, httplib::Response& response) { Action(request, response, CommandType::Automation); });
    server_.Get("/api/adaptation", [this](const httplib::Request& request, httplib::Response& response) {
        const auto point = PointParameter(request, 1);
        const auto snapshot = application_.AdaptationState(point);
        const auto body = JsonCodec::Adaptation(snapshot);
        response.set_content(body, "application/json; charset=utf-8");
    });
    server_.Post("/api/adaptation", [this](const httplib::Request& request, httplib::Response& response) { Action(request, response, CommandType::Adaptation); });
    server_.Post("/api/adaptation/reset", [this](const httplib::Request& request, httplib::Response& response) { Action(request, response, CommandType::ResetAdaptation); });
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

namespace shop {
TableQuery HttpServerState::TableParameters(const httplib::Request& request, bool operations)
{
    TableQuery query;
    query.descending = operations;
    query.search = request.get_param_value("search");
    query.sort = request.get_param_value("sort");
    query.productId = request.get_param_value("productId");
    query.source = request.get_param_value("source");
    const auto availability = request.get_param_value("availability");
    if (!availability.empty()) query.availability = availability;
    const auto page = request.get_param_value("page");
    if (!page.empty()) query.page = JsonCodec::Number(page);
    const auto from = request.get_param_value("fromDay");
    if (!from.empty()) query.fromDay = JsonCodec::Number(from);
    const auto to = request.get_param_value("toDay");
    if (!to.empty()) query.toDay = JsonCodec::Number(to);
    const auto point = request.get_param_value("pointId");
    if (!point.empty()) query.pointId = JsonCodec::Number(point);
    const auto type = request.get_param_value("type");
    query.type = JsonCodec::OperationTypeIndex(type);
    query.expectedRevision = ExpectedRevision(request);
    const auto direction = request.get_param_value("direction");
    if (!direction.empty()) {
        if (direction != "asc" && direction != "desc") throw std::invalid_argument("Направление сортировки должно быть asc или desc.");
        query.descending = direction == "desc";
    }
    return query;
}

void HttpServerState::Action(const httplib::Request& request, httplib::Response& response, CommandType type)
{
    try {
        CommandResponse result;
        if (type == CommandType::Withdraw) {
            const auto command = JsonCodec::DecodeWithdrawal(request.body);
            result = application_.Execute(command);
        } else if (type == CommandType::Price) {
            const auto command = JsonCodec::DecodePrice(request.body);
            result = application_.Execute(command);
        } else if (type == CommandType::Automation) {
            const auto command = JsonCodec::DecodeAutomation(request.body);
            result = application_.Execute(command);
        } else if (type == CommandType::Adaptation || type == CommandType::ResetAdaptation) {
            const bool reset = type == CommandType::ResetAdaptation;
            const auto command = JsonCodec::DecodeAdaptation(request.body, reset);
            result = application_.Execute(command);
        } else {
            const auto command = JsonCodec::DecodeDevelopment(request.body, type);
            result = application_.Execute(command);
        }
        const auto body = JsonCodec::Command(result);
        response.status = result.result.code == "command_conflict" ? 409 : 200;
        response.set_content(body, "application/json; charset=utf-8");
    } catch (const std::invalid_argument& error) {
        const std::string message = error.what();
        Error(response, 400, "invalid_request", message);
    }
}

void HttpServerState::SimulationRequest(const httplib::Request& request, httplib::Response& response)
{
    std::optional<SimulationJob> job;
    if (request.path == "/api/end-day") {
        const auto command = JsonCodec::DecodeEndDay(request.body);
        job = application_.Execute(command);
        response.status = 202;
    } else if (request.path == "/api/simulation") {
        if (request.method == "POST") {
            const auto command = JsonCodec::DecodeSimulation(request.body);
            job = application_.StartSimulation(command);
            response.status = 202;
        } else job = application_.SimulationStatus();
    } else {
        const auto parameter = request.matches[1].str();
        const auto dayPath = request.path.find("/api/days/");
        if (dayPath == 0) {
            const auto day = JsonCodec::Number(parameter);
            const auto point = PointParameter(request, 0);
            const auto summary = application_.Summary(day, point);
            if (!summary) { Error(response, 404, "not_found", "Сводка не найдена. Для дней предыдущих версий используйте финансовый отчёт."); return; }
            const auto body = JsonCodec::Summary(*summary);
            response.set_content(body, "application/json; charset=utf-8");
            return;
        }
        if (request.method == "POST") job = application_.StopSimulation(parameter);
        else job = application_.SimulationStatus(parameter);
        if (!job) { Error(response, 404, "not_found", "Задание не найдено."); return; }
    }
    const auto body = JsonCodec::Job(job);
    response.set_content(body, "application/json; charset=utf-8");
}

void HttpServerState::Query(const httplib::Request& request, httplib::Response& response, const std::string& kind)
{
    try {
        std::string body;
        if (kind == "journal") {
            const auto query = TableParameters(request, true);
            const auto result = application_.Journal(query);
            body = JsonCodec::Journal(result);
        } else if (kind == "journal_detail") {
            const auto number = request.matches[1].str();
            const auto id = JsonCodec::Number(number);
            const auto result = application_.JournalDetails(id);
            if (!result) { Error(response, 404, "not_found", "Запись журнала не найдена."); return; }
            body = JsonCodec::JournalDetails(*result);
        } else if (kind == "operations") {
            const auto query = TableParameters(request, true);
            const auto result = application_.Operations(query);
            body = JsonCodec::Operations(result);
        } else if (kind == "products") {
            const auto query = TableParameters(request, false);
            const auto result = application_.Products(query);
            body = JsonCodec::Products(result);
        } else if (kind == "detail") {
            const auto number = request.matches[1].str();
            const auto id = JsonCodec::Number(number);
            const auto result = application_.OperationDetails(id);
            if (!result) { Error(response, 404, "not_found", "Операция не найдена."); return; }
            body = JsonCodec::OperationDetails(*result);
        } else if (kind == "report") {
            const auto fromText = request.get_param_value("fromDay");
            const auto toText = request.get_param_value("toDay");
            const auto from = JsonCodec::Number(fromText);
            const auto to = JsonCodec::Number(toText);
            const auto expected = ExpectedRevision(request);
            const auto point = PointParameter(request, 0);
            const auto result = application_.Report(from, to, point, expected);
            body = JsonCodec::Report(result);
        } else {
            const auto expected = ExpectedRevision(request);
            const auto point = PointParameter(request, 0);
            const auto result = application_.Reconcile(point, expected);
            body = JsonCodec::Reconcile(result);
        }
        response.set_content(body, "application/json; charset=utf-8");
    } catch (const StateChanged& error) {
        const auto revision = error.Revision();
        const auto body = JsonCodec::StateChanged(revision);
        response.status = 409;
        response.set_content(body, "application/json; charset=utf-8");
    } catch (const std::invalid_argument& error) {
        const std::string message = error.what();
        Error(response, 400, "invalid_request", message);
    }
}

std::optional<std::int64_t> HttpServerState::ExpectedRevision(const httplib::Request& request)
{
    const bool present = request.has_param("expectedRevision");
    if (!present) return std::nullopt;
    const auto text = request.get_param_value("expectedRevision");
    const auto revision = JsonCodec::Number(text);
    if (revision < 1) throw std::invalid_argument("Ожидаемая ревизия должна быть положительной.");
    return revision;
}
}

namespace shop {
std::int64_t HttpServerState::PointParameter(const httplib::Request& request, std::int64_t fallback)
{
    const auto value = request.get_param_value("pointId");
    const bool empty = value.empty();
    if (empty) return fallback;
    return JsonCodec::Number(value);
}
}
