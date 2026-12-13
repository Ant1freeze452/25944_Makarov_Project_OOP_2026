#pragma once

#include <cstdint>

namespace cafe {

using Money = std::int64_t;

enum class DiscountType { None = 0, Student = 1, LargeOrder = 2 };

class DiscountStrategy {
public:
    virtual ~DiscountStrategy() = default;
    virtual Money discountFor(Money subtotal) const noexcept = 0;
};

class NoDiscount final : public DiscountStrategy {
public:
    Money discountFor(Money subtotal) const noexcept override;
};

class StudentDiscount final : public DiscountStrategy {
public:
    Money discountFor(Money subtotal) const noexcept override;
};

class LargeOrderDiscount final : public DiscountStrategy {
public:
    Money discountFor(Money subtotal) const noexcept override;
};

const DiscountStrategy& strategyFor(DiscountType type);

}  // namespace cafe
