#include <shop/StorageSqlite.h>
#include <shop/StateModel.h>
#include "SqliteConnection.h"
#include <stdexcept>

namespace shop {
GameState StorageSqlite::LoadState()
{
    GameState state;
    SqliteStatement game(*connection_, "SELECT day,completed_days,wallet,revision,stage FROM game WHERE id=1");
    const bool found = game.Row();
    if (!found) throw std::runtime_error("В сохранении отсутствует состояние игры.");
    state.day = game.Integer(0);
    state.completedDays = game.Integer(1);
    state.wallet = game.Integer(2);
    state.revision = game.Integer(3);
    const auto stage = game.Integer(4);
    state.stage = static_cast<DevelopmentStage>(stage);
    SqliteStatement points(*connection_, "SELECT id,name,opened_day,cash,capacity,rent,revenue FROM points ORDER BY id");
    while (points.Row()) {
        PointState point;
        point.id = points.Integer(0);
        point.name = points.Text(1);
        point.openedDay = points.Integer(2);
        point.cash = points.Integer(3);
        point.capacity = points.Integer(4);
        point.rent = points.Integer(5);
        point.revenue = points.Integer(6);
        SqliteStatement products(*connection_, "SELECT p.id,p.name,p.purchase_price,s.retail_price,s.stock FROM point_products s JOIN products p ON p.id=s.product_id WHERE s.point_id=? ORDER BY p.ordinal");
        products.Bind(1, point.id);
        std::int64_t used = 0;
        while (products.Row()) {
            Product product;
            product.id = products.Text(0);
            product.name = products.Text(1);
            product.purchasePrice = products.Integer(2);
            product.retailPrice = products.Integer(3);
            product.stock = products.Integer(4);
            const auto priceLimit = StateModel::MaximumRetailPrice(product.purchasePrice);
            if (product.purchasePrice <= 0 || product.stock < 0 || product.retailPrice < product.purchasePrice || product.retailPrice > priceLimit) throw std::runtime_error("Некорректные товары в сохранении.");
            used = StateModel::Add(used, product.stock);
            point.products.push_back(product);
        }
        SqliteStatement rules(*connection_, "SELECT a.product_id,a.enabled,a.threshold,a.target FROM automation_rules a JOIN products p ON p.id=a.product_id WHERE a.point_id=? ORDER BY p.ordinal");
        rules.Bind(1, point.id);
        while (rules.Row()) {
            AutomationRule rule;
            rule.pointId = point.id;
            rule.productId = rules.Text(0);
            const auto enabled = rules.Integer(1);
            rule.enabled = enabled != 0;
            rule.threshold = rules.Integer(2);
            rule.target = rules.Integer(3);
            if (rule.threshold < 0 || rule.target < rule.threshold || rule.target > point.capacity || (rule.enabled && rule.threshold == 0)) throw std::runtime_error("Некорректное правило в сохранении.");
            point.rules.push_back(rule);
        }
        const auto count = point.products.size();
        const auto ruleCount = point.rules.size();
        const std::size_t expected = stage == 0 ? 3 : (stage == 1 ? 6 : 10);
        const std::int64_t capacity = stage == 0 ? 100 : 400;
        const std::int64_t rent = stage == 0 ? 5000 : 15000;
        if (count != expected || ruleCount != count || used > point.capacity || point.capacity != capacity || point.rent != rent || point.openedDay > state.day) throw std::runtime_error("Параметры точки не соответствуют стадии развития.");
        for (std::size_t index = 0; index < count; ++index) {
            if (point.rules[index].productId != point.products[index].id) throw std::runtime_error("Правило относится к другому товару.");
        }
        state.points.push_back(point);
    }
    const auto count = state.points.size();
    if (count == 0 || count > 3 || (stage < 2 && count != 1) || (stage == 2 && count < 2)) throw std::runtime_error("Некорректное количество точек.");
    StateModel::Select(state, 1);
    return state;
}

void StorageSqlite::SaveState(const GameState& state)
{
    SqliteStatement game(*connection_, "UPDATE game SET day=?,completed_days=?,wallet=?,revision=?,stage=? WHERE id=1");
    game.Bind(1, state.day);
    game.Bind(2, state.completedDays);
    game.Bind(3, state.wallet);
    game.Bind(4, state.revision);
    const auto stage = static_cast<std::int64_t>(state.stage);
    game.Bind(5, stage);
    game.Done();
    for (const auto& point : state.points) {
        SqliteStatement row(*connection_, "INSERT INTO points VALUES(?,?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET name=excluded.name,cash=excluded.cash,capacity=excluded.capacity,rent=excluded.rent,revenue=excluded.revenue");
        row.Bind(1, point.id);
        row.Bind(2, point.name);
        row.Bind(3, point.openedDay);
        row.Bind(4, point.cash);
        row.Bind(5, point.capacity);
        row.Bind(6, point.rent);
        row.Bind(7, point.revenue);
        row.Done();
        for (const auto& product : point.products) {
            SqliteStatement item(*connection_, "INSERT INTO point_products VALUES(?,?,?,?) ON CONFLICT(point_id,product_id) DO UPDATE SET retail_price=excluded.retail_price,stock=excluded.stock");
            item.Bind(1, point.id);
            item.Bind(2, product.id);
            item.Bind(3, product.retailPrice);
            item.Bind(4, product.stock);
            item.Done();
            SqliteStatement demand(*connection_, "INSERT OR IGNORE INTO demand_parameters VALUES(?,?,10.0,1.0,0,0)");
            demand.Bind(1, point.id);
            demand.Bind(2, product.id);
            demand.Done();
        }
        for (const auto& rule : point.rules) {
            SqliteStatement item(*connection_, "INSERT INTO automation_rules VALUES(?,?,?,?,?) ON CONFLICT(point_id,product_id) DO UPDATE SET enabled=excluded.enabled,threshold=excluded.threshold,target=excluded.target");
            item.Bind(1, point.id);
            item.Bind(2, rule.productId);
            const std::int64_t enabled = rule.enabled ? 1 : 0;
            item.Bind(3, enabled);
            item.Bind(4, rule.threshold);
            item.Bind(5, rule.target);
            item.Done();
        }
    }
}
}
