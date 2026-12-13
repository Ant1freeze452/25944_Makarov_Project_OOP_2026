#pragma once

#include "cafe/discount.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace cafe {

struct Dish {
    int id;
    std::string name;
    std::string category;
    Money price;
    bool available;
};

struct OrderLine {
    int dishId;
    std::string name;
    Money unitPrice;
    int quantity;

    Money total() const noexcept;
};

enum class OrderStatus { Accepted = 0, Preparing = 1, Ready = 2, Issued = 3, Cancelled = 4 };
enum class OrderType { Unspecified = 0, DineIn = 1, Takeaway = 2 };

class Order {
public:
    static constexpr int maxQuantity = 99;
    static constexpr std::size_t maxLines = 100;
    static constexpr int maxTableNumber = 20;

    Order(int id, const Dish& firstDish, int quantity, OrderType type,
          std::optional<int> tableNumber = std::nullopt);
    static Order restore(int id, OrderStatus status, DiscountType discount,
                         OrderType type, std::optional<int> tableNumber,
                         std::vector<OrderLine> lines);

    int id() const noexcept;
    OrderStatus status() const noexcept;
    DiscountType discountType() const noexcept;
    OrderType type() const noexcept;
    std::optional<int> tableNumber() const noexcept;
    const std::vector<OrderLine>& lines() const noexcept;
    Money subtotal() const noexcept;
    Money discountAmount() const;
    Money total() const;
    bool editable() const noexcept;
    bool active() const noexcept;
    bool canCancel() const noexcept;
    std::optional<OrderStatus> nextStatus() const noexcept;

    void addDish(const Dish& dish, int quantity);
    void changeQuantity(int dishId, int quantity);
    void removeDish(int dishId);
    void setDiscount(DiscountType type);
    void changeStatus(OrderStatus next);

private:
    Order(int id, OrderType type, std::optional<int> tableNumber);
    void requireEditable() const;
    std::vector<OrderLine>::iterator findLine(int dishId);

    int id_;
    OrderType type_;
    std::optional<int> tableNumber_;
    OrderStatus status_ = OrderStatus::Accepted;
    DiscountType discount_ = DiscountType::None;
    std::vector<OrderLine> lines_;
};

}  // namespace cafe
