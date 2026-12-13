#include "cafe/order.h"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <stdexcept>
#include <utility>

namespace cafe {
namespace {

const Dish coffee{1, "Капучино", "Напитки", 21'000, true};
const Dish cake{2, "Чизкейк", "Десерты", 29'000, true};
const OrderLine savedCoffee{1, "Капучино", 21'000, 1};

TEST(OrderTest, AcceptsTableBoundariesAndTakeaway) {
    EXPECT_EQ(Order(1, coffee, 1, OrderType::DineIn, 1).tableNumber(), 1);
    EXPECT_EQ(Order(1, coffee, 1, OrderType::DineIn, Order::maxTableNumber).tableNumber(),
              Order::maxTableNumber);
    EXPECT_FALSE(Order(1, coffee, 1, OrderType::Takeaway).tableNumber());
}

TEST(OrderTest, RejectsInvalidOrderMetadata) {
    EXPECT_THROW(Order(0, coffee, 1, OrderType::Takeaway), std::invalid_argument);
    EXPECT_THROW(Order(1, coffee, 1, OrderType::Unspecified), std::invalid_argument);
    EXPECT_THROW(Order(1, coffee, 1, OrderType::DineIn), std::invalid_argument);
    EXPECT_THROW(Order(1, coffee, 1, OrderType::DineIn, 0), std::invalid_argument);
    EXPECT_THROW(Order(1, coffee, 1, OrderType::DineIn, Order::maxTableNumber + 1),
                 std::invalid_argument);
    EXPECT_THROW(Order(1, coffee, 1, OrderType::Takeaway, 1), std::invalid_argument);
    EXPECT_THROW(Order(1, coffee, 1, static_cast<OrderType>(99)), std::invalid_argument);
}

TEST(OrderTest, CombinesIdenticalDishesAndRecalculatesAfterEdit) {
    Order order(1, coffee, 2, OrderType::Takeaway);
    order.addDish(coffee, 3);
    order.addDish(cake, 1);
    ASSERT_EQ(order.lines().size(), 2u);
    EXPECT_EQ(order.lines().front().quantity, 5);
    EXPECT_EQ(order.subtotal(), 134'000);
    order.changeQuantity(cake.id, 2);
    EXPECT_EQ(order.subtotal(), 163'000);
    order.removeDish(coffee.id);
    EXPECT_EQ(order.subtotal(), 58'000);
}

TEST(OrderTest, EnforcesQuantityLimitsWithoutChangingExistingLine) {
    Order order(1, coffee, Order::maxQuantity - 1, OrderType::Takeaway);
    order.addDish(coffee, 1);
    EXPECT_THROW(order.addDish(coffee, 1), std::invalid_argument);
    EXPECT_THROW(order.addDish(cake, 0), std::invalid_argument);
    EXPECT_THROW(order.changeQuantity(coffee.id, std::numeric_limits<int>::max()),
                 std::invalid_argument);
    EXPECT_THROW(order.changeQuantity(coffee.id, -1), std::invalid_argument);
    ASSERT_EQ(order.lines().size(), 1u);
    EXPECT_EQ(order.lines().front().quantity, Order::maxQuantity);
}

TEST(OrderTest, RejectsMissingUnavailableAndLastDishes) {
    const Dish unavailable{3, "Медовик", "Десерты", 27'000, false};
    EXPECT_THROW(Order(1, unavailable, 1, OrderType::Takeaway), std::invalid_argument);
    Order order(1, coffee, 1, OrderType::Takeaway);
    EXPECT_THROW(order.addDish(unavailable, 1), std::invalid_argument);
    EXPECT_THROW(order.changeQuantity(cake.id, 2), std::invalid_argument);
    EXPECT_THROW(order.removeDish(cake.id), std::invalid_argument);
    EXPECT_THROW(order.removeDish(coffee.id), std::logic_error);
    EXPECT_EQ(order.subtotal(), coffee.price);
}

TEST(OrderTest, HoldsAtMostOneHundredDistinctDishesAtSafeMaximumSubtotal) {
    Dish dish{1, "Блюдо", "Меню", 10'000'000, true};
    Order order(1, dish, Order::maxQuantity, OrderType::Takeaway);
    for (std::size_t index = 1; index < Order::maxLines; ++index) {
        ++dish.id;
        order.addDish(dish, Order::maxQuantity);
    }
    ++dish.id;
    EXPECT_THROW(order.addDish(dish, 1), std::length_error);
    EXPECT_EQ(order.lines().size(), Order::maxLines);
    EXPECT_EQ(order.subtotal(), 99'000'000'000LL);
}

TEST(OrderTest, RejectsInvalidRestoredLinesAndEnums) {
    const auto restore = [](std::vector<OrderLine> lines) {
        return Order::restore(1, OrderStatus::Accepted, DiscountType::None, OrderType::Takeaway,
                              std::nullopt, std::move(lines));
    };
    EXPECT_THROW(restore({}), std::invalid_argument);
    EXPECT_THROW(restore({savedCoffee, savedCoffee}), std::invalid_argument);
    EXPECT_THROW(restore({{0, "Кофе", 21'000, 1}}), std::invalid_argument);
    EXPECT_THROW(restore({{1, "Кофе", 0, 1}}), std::invalid_argument);
    EXPECT_THROW(restore({{1, "Кофе", 10'000'001, 1}}), std::invalid_argument);
    EXPECT_THROW(restore({{1, "Кофе", 21'000, 100}}), std::invalid_argument);
    EXPECT_THROW(Order::restore(1, static_cast<OrderStatus>(-1), DiscountType::None,
                                OrderType::Takeaway, std::nullopt, {savedCoffee}),
                 std::invalid_argument);
    EXPECT_THROW(Order::restore(1, OrderStatus::Accepted, static_cast<DiscountType>(99),
                                OrderType::Takeaway, std::nullopt, {savedCoffee}),
                 std::invalid_argument);
}

TEST(OrderTest, AllowsInternationalNamesAndRejectsControlsAndMalformedUtf8) {
    Dish dish{1, u8"Чай 🍵", "Меню", 21'000, true};
    EXPECT_NO_THROW(Order(1, dish, 1, OrderType::Takeaway));
    const std::string invalidNames[] = {
        "", "Первая\nВторая", std::string("Чай\0", 7), "\x1b", "\x7f", "\xc2\x9b",
        "\x9b", "\xf0\x80\x80\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80",
        "\xe2\x82", std::string(257, 'x'),
    };
    for (const auto& name : invalidNames) {
        dish.name = name;
        EXPECT_THROW(Order(1, dish, 1, OrderType::Takeaway), std::invalid_argument);
    }
    dish.name = std::string(256, 'x');
    EXPECT_NO_THROW(Order(1, dish, 1, OrderType::Takeaway));
}

TEST(DiscountTest, AppliesCorrectThresholdAndRounding) {
    EXPECT_EQ(strategyFor(DiscountType::None).discountFor(150'000), 0);
    EXPECT_EQ(strategyFor(DiscountType::Student).discountFor(149'999), 14'999);
    EXPECT_EQ(strategyFor(DiscountType::LargeOrder).discountFor(149'999), 0);
    EXPECT_EQ(strategyFor(DiscountType::LargeOrder).discountFor(150'000), 7'500);
    EXPECT_EQ(strategyFor(DiscountType::LargeOrder).discountFor(150'019), 7'500);
    EXPECT_THROW(strategyFor(static_cast<DiscountType>(99)), std::invalid_argument);
}

TEST(DiscountTest, RecalculatesWhenSubtotalCrossesThreshold) {
    Order order(1, coffee, 7, OrderType::Takeaway);
    order.setDiscount(DiscountType::LargeOrder);
    EXPECT_EQ(order.total(), 147'000);
    order.changeQuantity(coffee.id, 8);
    EXPECT_EQ(order.total(), 159'600);
    order.setDiscount(DiscountType::Student);
    EXPECT_EQ(order.total(), 151'200);
    EXPECT_THROW(order.setDiscount(static_cast<DiscountType>(-1)), std::invalid_argument);
    EXPECT_EQ(order.discountType(), DiscountType::Student);
}

struct StatusRule {
    OrderStatus current;
    std::optional<OrderStatus> next;
    bool editable;
    bool cancellable;
    bool active;
};

class OrderStatusTest : public testing::TestWithParam<StatusRule> {};

TEST_P(OrderStatusTest, EnforcesAllTransitionsAndPreservesStateOnRejection) {
    const auto rule = GetParam();
    const std::array candidates{OrderStatus::Accepted, OrderStatus::Preparing, OrderStatus::Ready,
                                OrderStatus::Issued, OrderStatus::Cancelled,
                                static_cast<OrderStatus>(99)};
    for (const auto candidate : candidates) {
        auto order = Order::restore(1, rule.current, DiscountType::None, OrderType::Takeaway,
                                    std::nullopt, {savedCoffee});
        EXPECT_EQ(order.nextStatus(), rule.next);
        EXPECT_EQ(order.active(), rule.active);
        EXPECT_EQ(order.editable(), rule.editable);
        EXPECT_EQ(order.canCancel(), rule.cancellable);
        if (rule.next == candidate || (rule.cancellable && candidate == OrderStatus::Cancelled)) {
            EXPECT_NO_THROW(order.changeStatus(candidate));
            EXPECT_EQ(order.status(), candidate);
        } else {
            EXPECT_THROW(order.changeStatus(candidate), std::logic_error);
            EXPECT_EQ(order.status(), rule.current);
        }
    }
}

INSTANTIATE_TEST_SUITE_P(EveryStatus, OrderStatusTest, testing::Values(
    StatusRule{OrderStatus::Accepted, OrderStatus::Preparing, true, true, true},
    StatusRule{OrderStatus::Preparing, OrderStatus::Ready, false, true, true},
    StatusRule{OrderStatus::Ready, OrderStatus::Issued, false, false, true},
    StatusRule{OrderStatus::Issued, std::nullopt, false, false, false},
    StatusRule{OrderStatus::Cancelled, std::nullopt, false, false, false}));

TEST(OrderTest, LocksCompositionAndDiscountAfterAcceptance) {
    Order order(1, coffee, 2, OrderType::Takeaway);
    order.changeStatus(OrderStatus::Preparing);
    EXPECT_THROW(order.addDish(cake, 1), std::logic_error);
    EXPECT_THROW(order.changeQuantity(coffee.id, 3), std::logic_error);
    EXPECT_THROW(order.removeDish(coffee.id), std::logic_error);
    EXPECT_THROW(order.setDiscount(DiscountType::Student), std::logic_error);
    EXPECT_EQ(order.total(), 42'000);
}

}  // namespace
}  // namespace cafe
