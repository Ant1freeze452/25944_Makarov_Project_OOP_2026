#pragma once

#include "cafe/cafe.h"

#include <iosfwd>

namespace cafe {

class Console {
public:
    Console(Cafe& cafe, std::istream& input, std::ostream& output);

    void run();

private:
    int readNumber(const char* prompt, int minimum, int maximum);
    void showMenu() const;
    int readMenuDishId(const char* prompt, bool allowBack);
    void showTableBoard(const TableBoard& tables) const;
    void openTableOrder();
    void showOrders(std::optional<OrderStatus> filter = std::nullopt) const;
    void filterOrders();
    void showOrder(const Order& order) const;
    int readOrderLineDishId(const Order& order);
    void createOrder();
    void editOrder(int orderId);

    Cafe& cafe_;
    std::istream& input_;
    std::ostream& output_;
};

}  // namespace cafe
