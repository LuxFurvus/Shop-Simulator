#pragma once
#include <cstdint>
#include <stdexcept>

namespace shop {
class StateChanged final : public std::runtime_error {
private:
    std::int64_t revision_;
public:
    explicit StateChanged(std::int64_t revision)
        : std::runtime_error("Состояние изменилось в другой вкладке. Обновите данные."), revision_(revision) {}
    std::int64_t Revision() const { return revision_; }
};
}
