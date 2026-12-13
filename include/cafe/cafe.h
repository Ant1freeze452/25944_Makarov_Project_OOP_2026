#pragma once

#include "cafe/orders_file.h"

#include <array>
#include <optional>

namespace cafe {

struct TableOrder {
    int id;
    OrderStatus status;
};

using TableBoard = std::array<std::vector<TableOrder>, Order::maxTableNumber>;

class Cafe {
public:
    explicit Cafe(std::filesystem::path ordersPath);

    const std::vector<Dish>& menu() const noexcept;
    Order order(int orderId) const;
    std::vector<int> orderIds(std::optional<OrderStatus> status = std::nullopt) const;
    TableBoard tableBoard() const;

    int createOrder(int dishId, int quantity, OrderType type,
                    std::optional<int> tableNumber = std::nullopt);
    void addDish(int orderId, int dishId, int quantity);
    void changeQuantity(int orderId, int dishId, int quantity);
    void removeDish(int orderId, int dishId);
    void setDiscount(int orderId, DiscountType type);
    void changeStatus(int orderId, OrderStatus status);

private:
    const Dish& dish(int dishId) const;
    void save(OrderBook& updated);

    OrdersFile file_;
    OrderBook orders_;
    const std::vector<Dish> menu_;
};

}  // namespace cafe
