#pragma once

#include "cafe/order.h"

#include <filesystem>
#include <map>
#include <memory>

namespace cafe {

using OrderBook = std::map<int, Order>;

class OrdersFile {
public:
    explicit OrdersFile(std::filesystem::path path);
    ~OrdersFile();

    OrderBook load() const;
    void save(const OrderBook& orders) const;

private:
    class Lock;
    std::filesystem::path path_;
    std::unique_ptr<Lock> lock_;
};

}  // namespace cafe
