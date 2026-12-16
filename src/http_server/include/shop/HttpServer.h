#pragma once
#include <memory>
#include <string>

namespace shop {
class Application;
class HttpServerState;
class HttpServer {
private:
    std::unique_ptr<HttpServerState> state_;
public:
    HttpServer(Application& application, const std::string& sessionToken);
    ~HttpServer();
    std::string Start();
    void Wait();
};
}
