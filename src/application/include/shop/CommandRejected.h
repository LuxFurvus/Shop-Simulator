#pragma once
#include <stdexcept>
#include <string>

namespace shop {
class CommandRejected : public std::runtime_error {
private:
    std::string code_;
    int status_;
public:
    CommandRejected(const std::string& code, int status, const std::string& message)
        : std::runtime_error(message), code_(code), status_(status) {}
    const std::string& Code() const { return code_; }
    int Status() const { return status_; }
};
}
