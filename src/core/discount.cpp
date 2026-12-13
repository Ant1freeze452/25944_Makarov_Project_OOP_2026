#include "cafe/discount.h"

#include <stdexcept>

namespace cafe {

Money NoDiscount::discountFor(Money) const noexcept {
    return 0;
}

Money StudentDiscount::discountFor(Money subtotal) const noexcept {
    return subtotal / 10;
}

Money LargeOrderDiscount::discountFor(Money subtotal) const noexcept {
    constexpr Money minimumSubtotal = 150'000;
    return subtotal >= minimumSubtotal ? subtotal / 20 : 0;
}

const DiscountStrategy& strategyFor(DiscountType type) {
    static const NoDiscount noDiscount;
    static const StudentDiscount studentDiscount;
    static const LargeOrderDiscount largeOrderDiscount;

    switch (type) {
    case DiscountType::None:
        return noDiscount;
    case DiscountType::Student:
        return studentDiscount;
    case DiscountType::LargeOrder:
        return largeOrderDiscount;
    }
    throw std::invalid_argument("Неизвестный вид скидки.");
}

}  // namespace cafe
