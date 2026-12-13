#include "cafe/cafe.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace cafe {
namespace {

template <typename Book>
auto& requireOrder(Book& orders, int orderId) {
    const auto found = orders.find(orderId);
    if (found == orders.end()) {
        throw std::out_of_range("Заказ с таким номером не найден.");
    }
    return found->second;
}

}  // namespace

Cafe::Cafe(std::filesystem::path ordersPath)
    : file_(std::move(ordersPath)),
      orders_(file_.load()),
      menu_{
          {1, "Капучино", "Напитки", 21'000, true},
          {2, "Чай облепиховый", "Напитки", 19'000, true},
          {7, "Американо", "Напитки", 16'000, true},
          {8, "Лимонад малиновый", "Напитки", 24'000, true},
          {3, "Сэндвич с курицей", "Горячее", 35'000, true},
          {4, "Паста с грибами", "Горячее", 49'000, true},
          {9, "Бургер с говядиной", "Горячее", 46'000, true},
          {10, "Курица с рисом", "Горячее", 39'000, true},
          {11, "Тыквенный крем-суп", "Супы", 31'000, true},
          {12, "Куриный суп с лапшой", "Супы", 29'000, true},
          {15, "Сырники со сметаной", "Завтраки", 34'000, true},
          {16, "Омлет с сыром", "Завтраки", 32'000, true},
          {5, "Чизкейк", "Десерты", 29'000, true},
          {6, "Медовик", "Десерты", 27'000, false},
          {13, "Брауни", "Десерты", 26'000, true},
          {14, "Яблочный штрудель", "Десерты", 28'000, true},
      } {}

const std::vector<Dish>& Cafe::menu() const noexcept { return menu_; }

const Dish& Cafe::dish(int dishId) const {
    const auto found = std::find_if(menu_.begin(), menu_.end(),
                                    [dishId](const Dish& item) { return item.id == dishId; });
    if (found == menu_.end()) {
        throw std::out_of_range("Блюдо с таким номером не найдено.");
    }
    return *found;
}

Order Cafe::order(int orderId) const {
    return requireOrder(orders_, orderId);
}

std::vector<int> Cafe::orderIds(std::optional<OrderStatus> status) const {
    std::vector<int> ids;
    for (const auto& entry : orders_) {
        if (!status || entry.second.status() == *status) {
            ids.push_back(entry.first);
        }
    }
    return ids;
}

TableBoard Cafe::tableBoard() const {
    TableBoard tables;
    for (const auto& entry : orders_) {
        const auto& order = entry.second;
        const auto tableNumber = order.tableNumber();
        if (tableNumber && order.active()) {
            tables.at(static_cast<std::size_t>(*tableNumber) - 1).push_back({order.id(), order.status()});
        }
    }
    return tables;
}

void Cafe::save(OrderBook& updated) {
    file_.save(updated);
    orders_.swap(updated);
}

int Cafe::createOrder(int dishId, int quantity, OrderType type, std::optional<int> tableNumber) {
    if (!orders_.empty() && orders_.rbegin()->first == std::numeric_limits<int>::max()) {
        throw std::overflow_error("Свободные номера заказов закончились.");
    }
    const int id = orders_.empty() ? 1 : orders_.rbegin()->first + 1;
    auto updated = orders_;
    updated.emplace(id, Order(id, dish(dishId), quantity, type, tableNumber));
    save(updated);
    return id;
}

void Cafe::addDish(int orderId, int dishId, int quantity) {
    auto updated = orders_;
    requireOrder(updated, orderId).addDish(dish(dishId), quantity);
    save(updated);
}

void Cafe::changeQuantity(int orderId, int dishId, int quantity) {
    auto updated = orders_;
    requireOrder(updated, orderId).changeQuantity(dishId, quantity);
    save(updated);
}

void Cafe::removeDish(int orderId, int dishId) {
    auto updated = orders_;
    requireOrder(updated, orderId).removeDish(dishId);
    save(updated);
}

void Cafe::setDiscount(int orderId, DiscountType type) {
    auto updated = orders_;
    requireOrder(updated, orderId).setDiscount(type);
    save(updated);
}

void Cafe::changeStatus(int orderId, OrderStatus status) {
    auto updated = orders_;
    requireOrder(updated, orderId).changeStatus(status);
    save(updated);
}

}  // namespace cafe
