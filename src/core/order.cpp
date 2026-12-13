#include "cafe/order.h"

#include <algorithm>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace cafe {
namespace {

void validateQuantity(int quantity) {
    if (quantity < 1 || quantity > Order::maxQuantity) {
        throw std::invalid_argument("Количество должно быть от 1 до 99.");
    }
}

bool validDishName(std::string_view name) {
    constexpr std::size_t maxNameBytes = 256;
    if (name.empty() || name.size() > maxNameBytes) {
        return false;
    }
    for (std::size_t index = 0; index < name.size();) {
        const auto first = static_cast<unsigned char>(name[index++]);
        if (first < 0x80) {
            if (first < 0x20 || first == 0x7f) {
                return false;
            }
            continue;
        }
        if (first < 0xc2 || first > 0xf4) {
            return false;
        }
        const std::size_t length = first < 0xe0 ? 2 : (first < 0xf0 ? 3 : 4);
        if (name.size() - index < length - 1) {
            return false;
        }
        unsigned codePoint = first & (0x7f >> length);
        for (std::size_t byte = 1; byte < length; ++byte) {
            const auto continuation = static_cast<unsigned char>(name[index++]);
            if ((continuation & 0xc0) != 0x80) {
                return false;
            }
            codePoint = (codePoint << 6) | (continuation & 0x3f);
        }
        constexpr unsigned minimumCodePoint[] = {0, 0, 0x80, 0x800, 0x10000};
        if (codePoint < minimumCodePoint[length] || codePoint <= 0x9f
            || (codePoint >= 0xd800 && codePoint <= 0xdfff) || codePoint > 0x10ffff) {
            return false;
        }
    }
    return true;
}

void validateLine(const OrderLine& line) {
    constexpr Money maxUnitPrice = 10'000'000;
    if (line.dishId < 1 || !validDishName(line.name)
        || line.unitPrice < 1 || line.unitPrice > maxUnitPrice) {
        throw std::invalid_argument("Некорректные данные позиции заказа.");
    }
    validateQuantity(line.quantity);
}

void validateOrderType(OrderType type, std::optional<int> tableNumber) {
    switch (type) {
    case OrderType::DineIn:
        if (!tableNumber || *tableNumber < 1 || *tableNumber > Order::maxTableNumber) {
            throw std::invalid_argument("Для заказа в зале выберите столик от 1 до 20.");
        }
        return;
    case OrderType::Takeaway:
    case OrderType::Unspecified:
        if (tableNumber) {
            throw std::invalid_argument("Номер столика указывают только для заказа в зале.");
        }
        return;
    }
    throw std::invalid_argument("Неизвестный тип заказа.");
}

}  // namespace

Money OrderLine::total() const noexcept {
    return unitPrice * quantity;
}

Order::Order(int id, OrderType type, std::optional<int> tableNumber)
    : id_(id), type_(type), tableNumber_(tableNumber) {
    if (id < 1) {
        throw std::invalid_argument("Номер заказа должен быть положительным.");
    }
    validateOrderType(type, tableNumber);
}

Order::Order(int id, const Dish& firstDish, int quantity, OrderType type,
             std::optional<int> tableNumber)
    : Order(id, type, tableNumber) {
    if (type == OrderType::Unspecified) {
        throw std::invalid_argument("Выберите тип заказа.");
    }
    addDish(firstDish, quantity);
}

Order Order::restore(int id, OrderStatus status, DiscountType discount,
                     OrderType type, std::optional<int> tableNumber,
                     std::vector<OrderLine> lines) {
    Order order(id, type, tableNumber);
    if (status < OrderStatus::Accepted || status > OrderStatus::Cancelled
        || lines.empty() || lines.size() > maxLines) {
        throw std::invalid_argument("Некорректный сохранённый заказ.");
    }
    strategyFor(discount);
    std::unordered_set<int> dishIds;
    for (const auto& line : lines) {
        validateLine(line);
        if (!dishIds.insert(line.dishId).second) {
            throw std::invalid_argument("В сохранённом заказе повторяется позиция.");
        }
    }

    order.status_ = status;
    order.discount_ = discount;
    order.lines_ = std::move(lines);
    return order;
}

int Order::id() const noexcept { return id_; }
OrderStatus Order::status() const noexcept { return status_; }
DiscountType Order::discountType() const noexcept { return discount_; }
OrderType Order::type() const noexcept { return type_; }
std::optional<int> Order::tableNumber() const noexcept { return tableNumber_; }
const std::vector<OrderLine>& Order::lines() const noexcept { return lines_; }

Money Order::subtotal() const noexcept {
    Money amount = 0;
    for (const auto& line : lines_) {
        amount += line.total();
    }
    return amount;
}

Money Order::discountAmount() const {
    const DiscountStrategy& strategy = strategyFor(discount_);
    return strategy.discountFor(subtotal());
}

Money Order::total() const {
    return subtotal() - discountAmount();
}

bool Order::editable() const noexcept {
    return status_ == OrderStatus::Accepted;
}

bool Order::active() const noexcept {
    return status_ != OrderStatus::Issued && status_ != OrderStatus::Cancelled;
}

bool Order::canCancel() const noexcept {
    return editable() || status_ == OrderStatus::Preparing;
}

std::optional<OrderStatus> Order::nextStatus() const noexcept {
    switch (status_) {
    case OrderStatus::Accepted: return OrderStatus::Preparing;
    case OrderStatus::Preparing: return OrderStatus::Ready;
    case OrderStatus::Ready: return OrderStatus::Issued;
    case OrderStatus::Issued:
    case OrderStatus::Cancelled:
        return std::nullopt;
    }
    return std::nullopt;
}

void Order::requireEditable() const {
    if (!editable()) {
        throw std::logic_error("Состав и скидку можно менять только у принятого заказа.");
    }
}

std::vector<OrderLine>::iterator Order::findLine(int dishId) {
    return std::find_if(lines_.begin(), lines_.end(),
                        [dishId](const OrderLine& line) { return line.dishId == dishId; });
}

void Order::addDish(const Dish& dish, int quantity) {
    requireEditable();
    if (!dish.available) {
        throw std::invalid_argument("Блюдо временно недоступно.");
    }
    OrderLine line{dish.id, dish.name, dish.price, quantity};
    validateLine(line);

    const auto existing = findLine(dish.id);
    if (existing != lines_.end()) {
        changeQuantity(dish.id, existing->quantity + quantity);
        return;
    }
    if (lines_.size() == maxLines) {
        throw std::length_error("В заказе может быть не более 100 разных позиций.");
    }
    lines_.push_back(std::move(line));
}

void Order::changeQuantity(int dishId, int quantity) {
    requireEditable();
    validateQuantity(quantity);
    const auto line = findLine(dishId);
    if (line == lines_.end()) {
        throw std::invalid_argument("Позиция не найдена в заказе.");
    }
    line->quantity = quantity;
}

void Order::removeDish(int dishId) {
    requireEditable();
    const auto line = findLine(dishId);
    if (line == lines_.end()) {
        throw std::invalid_argument("Позиция не найдена в заказе.");
    }
    if (lines_.size() == 1) {
        throw std::logic_error("Последнюю позицию удалить нельзя. Можно отменить заказ.");
    }
    lines_.erase(line);
}

void Order::setDiscount(DiscountType type) {
    requireEditable();
    strategyFor(type);
    discount_ = type;
}

void Order::changeStatus(OrderStatus next) {
    if (next == OrderStatus::Cancelled ? !canCancel() : nextStatus() != next) {
        throw std::logic_error("Этот переход статуса недопустим.");
    }
    status_ = next;
}

}  // namespace cafe
