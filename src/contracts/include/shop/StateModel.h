#pragma once
#include <shop/Contracts.h>
#include <limits>
#include <stdexcept>

namespace shop {
class StateModel {
public:
    static std::int64_t MaximumRetailPrice(std::int64_t purchasePrice)
    {
        if (purchasePrice <= 0) throw std::invalid_argument("Закупочная цена должна быть положительной.");
        const auto maximum = (std::numeric_limits<std::int64_t>::max)();
        return purchasePrice > maximum / 2 ? maximum : purchasePrice * 2;
    }

    static std::int64_t Add(std::int64_t left, std::int64_t right)
    {
        const auto maximum = (std::numeric_limits<std::int64_t>::max)();
        const auto minimum = (std::numeric_limits<std::int64_t>::min)();
        if ((right > 0 && left > maximum - right) || (right < 0 && left < minimum - right)) {
            throw std::overflow_error("Превышен допустимый числовой предел.");
        }
        return left + right;
    }
    static void Store(GameState& state)
    {
        for (auto& point : state.points) {
            if (point.id != state.pointId) continue;
            point.name = state.pointName;
            point.openedDay = state.openedDay;
            point.cash = state.cash;
            point.capacity = state.capacity;
            point.rent = state.rent;
            point.revenue = state.revenue;
            point.products = state.products;
            point.rules = state.rules;
            return;
        }
        throw std::invalid_argument("Торговая точка не найдена.");
    }
    static void Select(GameState& state, std::int64_t id)
    {
        for (const auto& point : state.points) {
            if (point.id != id) continue;
            state.pointId = point.id;
            state.pointName = point.name;
            state.openedDay = point.openedDay;
            state.cash = point.cash;
            state.capacity = point.capacity;
            state.rent = point.rent;
            state.revenue = point.revenue;
            state.products = point.products;
            state.rules = point.rules;
            return;
        }
        throw std::invalid_argument("Торговая точка не найдена.");
    }
    static GameState Scope(const GameState& network, std::int64_t pointId)
    {
        auto result = network;
        if (pointId != 0) {
            bool found = false;
            for (const auto& point : result.points) {
                if (point.id == pointId) found = true;
            }
            if (found) Select(result, pointId);
            else {
                result.pointId = pointId;
                result.pointName.clear();
                result.openedDay = 0;
                result.capacity = 0;
                result.rent = 0;
                result.cash = 0;
                result.revenue = 0;
                result.products.clear();
                result.rules.clear();
            }
            return result;
        }
        result.pointId = 0;
        result.cash = 0;
        result.revenue = 0;
        result.products.clear();
        result.rules.clear();
        for (const auto& point : result.points) {
            result.cash = Add(result.cash, point.cash);
            result.revenue = Add(result.revenue, point.revenue);
            const auto number = std::to_string(point.id);
            for (auto product : point.products) {
                product.id = number + "/" + product.id;
                product.name = "Точка № " + number + " · " + product.name;
                result.products.push_back(product);
            }
        }
        return result;
    }
};
}
