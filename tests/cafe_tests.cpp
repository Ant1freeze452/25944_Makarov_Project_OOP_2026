#include "console.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace cafe {
namespace {

namespace fs = std::filesystem;

class CafeTest : public testing::Test {
protected:
    void SetUp() override {
        const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto prefix = "cafe-tests-" + std::to_string(timestamp) + '-';
        for (int attempt = 0; attempt < 32; ++attempt) {
            const auto directory = fs::temp_directory_path() / (prefix + std::to_string(attempt));
            if (fs::create_directory(directory)) {
                directory_ = directory;
                ordersPath_ = directory_ / "orders.txt";
                return;
            }
        }
        FAIL() << "Unable to create a test directory";
    }

    void TearDown() override {
        if (!directory_.empty()) {
            std::error_code error;
            fs::remove_all(directory_, error);
            EXPECT_FALSE(error) << error.message();
        }
    }

    void writeOrders(std::string_view contents) const {
        std::ofstream output(ordersPath_, std::ios::binary);
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        output.close();
        ASSERT_TRUE(output);
    }

    std::string readOrders() const {
        std::ifstream input(ordersPath_, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    }

    std::string runConsole(Cafe& cafe, const std::string& commands) const {
        std::istringstream input(commands);
        std::ostringstream output;
        Console console(cafe, input, output);
        console.run();
        return output.str();
    }

    fs::path directory_;
    fs::path ordersPath_;
};

TEST_F(CafeTest, EmptyCafeShowsEveryTableFree) {
    const Cafe cafe(ordersPath_);
    const auto tables = cafe.tableBoard();
    ASSERT_EQ(tables.size(), 20u);
    EXPECT_TRUE(std::all_of(tables.begin(), tables.end(),
                            [](const auto& orders) { return orders.empty(); }));
    EXPECT_TRUE(cafe.orderIds().empty());
    EXPECT_FALSE(fs::exists(ordersPath_));
}

TEST_F(CafeTest, GroupsActiveOrdersAtTheirTablesAndExcludesTakeaway) {
    Cafe cafe(ordersPath_);
    const int first = cafe.createOrder(1, 1, OrderType::DineIn, 1);
    const int second = cafe.createOrder(2, 1, OrderType::DineIn, 1);
    const int last = cafe.createOrder(3, 1, OrderType::DineIn, 20);
    cafe.createOrder(1, 1, OrderType::Takeaway);
    cafe.changeStatus(second, OrderStatus::Preparing);
    cafe.changeStatus(last, OrderStatus::Preparing);
    cafe.changeStatus(last, OrderStatus::Ready);

    const auto tables = cafe.tableBoard();
    ASSERT_EQ(tables.front().size(), 2u);
    EXPECT_EQ(tables.front()[0].id, first);
    EXPECT_EQ(tables.front()[0].status, OrderStatus::Accepted);
    EXPECT_EQ(tables.front()[1].id, second);
    EXPECT_EQ(tables.front()[1].status, OrderStatus::Preparing);
    ASSERT_EQ(tables.back().size(), 1u);
    EXPECT_EQ(tables.back().front().id, last);
    EXPECT_EQ(tables.back().front().status, OrderStatus::Ready);
    EXPECT_TRUE(std::all_of(tables.begin() + 1, tables.end() - 1,
                            [](const auto& orders) { return orders.empty(); }));
}

TEST_F(CafeTest, ReleasesTableOnlyAfterAllItsOrdersClose) {
    Cafe cafe(ordersPath_);
    const int first = cafe.createOrder(1, 1, OrderType::DineIn, 3);
    const int second = cafe.createOrder(2, 1, OrderType::DineIn, 3);
    cafe.changeStatus(first, OrderStatus::Cancelled);
    cafe.changeStatus(second, OrderStatus::Preparing);
    cafe.changeStatus(second, OrderStatus::Ready);
    const auto whileReady = cafe.tableBoard();
    ASSERT_EQ(whileReady[2].size(), 1u);
    EXPECT_EQ(whileReady[2].front().id, second);
    cafe.changeStatus(second, OrderStatus::Issued);
    EXPECT_TRUE(cafe.tableBoard()[2].empty());
    EXPECT_EQ(cafe.orderIds(OrderStatus::Cancelled), std::vector<int>{first});
    EXPECT_EQ(cafe.orderIds(OrderStatus::Issued), std::vector<int>{second});
}

TEST_F(CafeTest, RestoresBoardPricesDiscountAndNextIdAfterRestart) {
    {
        Cafe cafe(ordersPath_);
        const int id = cafe.createOrder(1, 2, OrderType::DineIn, 20);
        cafe.addDish(id, 5, 1);
        cafe.setDiscount(id, DiscountType::Student);
        cafe.changeStatus(id, OrderStatus::Preparing);
        cafe.createOrder(3, 1, OrderType::Takeaway);
    }
    Cafe reopened(ordersPath_);
    const auto order = reopened.order(1);
    EXPECT_EQ(order.type(), OrderType::DineIn);
    EXPECT_EQ(order.tableNumber(), 20);
    EXPECT_EQ(order.status(), OrderStatus::Preparing);
    EXPECT_EQ(order.discountType(), DiscountType::Student);
    EXPECT_EQ(order.subtotal(), 71'000);
    EXPECT_EQ(order.total(), 63'900);
    ASSERT_EQ(order.lines().size(), 2u);
    EXPECT_EQ(order.lines()[1].unitPrice, 29'000);
    const auto tables = reopened.tableBoard();
    ASSERT_EQ(tables.back().size(), 1u);
    EXPECT_EQ(tables.back().front().id, 1);
    EXPECT_EQ(reopened.createOrder(4, 1, OrderType::Takeaway), 3);
}

TEST_F(CafeTest, KeepsLegacyOrdersWhenSavingVersionTwo) {
    writeOrders("CAFE_ORDERS_V1\r\nORDER 7 0 0 1\r\nITEM 1 19990 1 \"Кофе\"\r\n");
    {
        Cafe legacy(ordersPath_);
        EXPECT_EQ(legacy.order(7).type(), OrderType::Unspecified);
        EXPECT_EQ(legacy.order(7).subtotal(), 19'990);
        EXPECT_EQ(legacy.createOrder(1, 1, OrderType::DineIn, 7), 8);
    }
    EXPECT_EQ(readOrders().find("CAFE_ORDERS_V2\n"), 0u);
    const Cafe reopened(ordersPath_);
    EXPECT_EQ(reopened.order(7).type(), OrderType::Unspecified);
    const auto tables = reopened.tableBoard();
    ASSERT_EQ(tables[6].size(), 1u);
    EXPECT_EQ(tables[6].front().id, 8);
}

TEST_F(CafeTest, InvalidActionsLeaveSavedOrdersAndSequenceUnchanged) {
    Cafe cafe(ordersPath_);
    const int id = cafe.createOrder(1, 1, OrderType::Takeaway);
    const auto before = readOrders();
    EXPECT_THROW(cafe.order(999), std::out_of_range);
    EXPECT_THROW(cafe.createOrder(999, 1, OrderType::Takeaway), std::out_of_range);
    EXPECT_THROW(cafe.createOrder(6, 1, OrderType::DineIn, 2), std::invalid_argument);
    EXPECT_THROW(cafe.createOrder(1, 1, OrderType::DineIn, 21), std::invalid_argument);
    EXPECT_THROW(cafe.addDish(999, 1, 1), std::out_of_range);
    EXPECT_THROW(cafe.changeStatus(id, OrderStatus::Issued), std::logic_error);
    EXPECT_EQ(readOrders(), before);
    EXPECT_EQ(cafe.orderIds(), std::vector<int>{id});
    EXPECT_EQ(cafe.createOrder(2, 1, OrderType::DineIn, 2), id + 1);
}

TEST_F(CafeTest, ExhaustedOrderIdsDoNotWrapOrChangeFile) {
    const auto maxId = std::to_string(std::numeric_limits<int>::max());
    const auto original = "CAFE_ORDERS_V2\nORDER " + maxId
                        + " 0 0 2 0 1\nITEM 1 21000 1 \"Капучино\"\n";
    writeOrders(original);
    Cafe cafe(ordersPath_);
    EXPECT_THROW(cafe.createOrder(1, 1, OrderType::Takeaway), std::overflow_error);
    EXPECT_EQ(readOrders(), original);
}

TEST_F(CafeTest, RefusesSecondWriterAndReleasesLockOnClose) {
    {
        Cafe first(ordersPath_);
        first.createOrder(1, 1, OrderType::Takeaway);
        EXPECT_THROW(Cafe{directory_ / "." / "orders.txt"}, std::runtime_error);
        std::error_code linkError;
        fs::create_directory_symlink(directory_, directory_ / "alias", linkError);
        if (!linkError) {
            EXPECT_THROW(Cafe{directory_ / "alias" / "orders.txt"}, std::runtime_error);
        }
        EXPECT_NO_THROW(Cafe{directory_ / "other.txt"});
    }
    const Cafe reopened(ordersPath_);
    EXPECT_EQ(reopened.orderIds(), std::vector<int>{1});
}

TEST_F(CafeTest, SaveFailureLeavesMemoryIntactAndCanBeRetried) {
    Cafe cafe(ordersPath_);
    const int id = cafe.createOrder(1, 1, OrderType::DineIn, 1);
    const auto backup = directory_ / "backup.txt";
    fs::rename(ordersPath_, backup);
    ASSERT_TRUE(fs::create_directory(ordersPath_));
    EXPECT_THROW(cafe.changeStatus(id, OrderStatus::Preparing), std::runtime_error);
    EXPECT_EQ(cafe.order(id).status(), OrderStatus::Accepted);
    EXPECT_THROW(cafe.createOrder(2, 1, OrderType::DineIn, 2), std::runtime_error);
    EXPECT_TRUE(cafe.tableBoard()[1].empty());
    for (const auto& entry : fs::directory_iterator(directory_)) {
        EXPECT_NE(entry.path().filename().string().find(".cafe-orders-"), 0u);
    }
    ASSERT_TRUE(fs::remove(ordersPath_));
    fs::rename(backup, ordersPath_);
    EXPECT_EQ(cafe.createOrder(2, 1, OrderType::DineIn, 2), id + 1);
}

TEST_F(CafeTest, IgnoresStaleTemporaryFileAndKeepsQuotedNames) {
    const auto stale = directory_ / "orders.txt.tmp";
    {
        std::ofstream output(stale);
        output << "Existing contents";
    }
    const std::string name = "Чай \"Авторский\" \\ лимон";
    OrdersFile file(ordersPath_);
    OrderBook orders;
    orders.emplace(1, Order(1, Dish{1, name, "Меню", 123, true}, 2, OrderType::Takeaway));
    file.save(orders);
    const auto loaded = file.load();
    ASSERT_EQ(loaded.size(), 1u);
    EXPECT_EQ(loaded.at(1).lines().front().name, name);
    std::ifstream input(stale);
    std::string contents;
    std::getline(input, contents);
    EXPECT_EQ(contents, "Existing contents");
}

TEST_F(CafeTest, RefusesNonRegularOrdersFile) {
    ASSERT_TRUE(fs::create_directory(ordersPath_));
    EXPECT_THROW(Cafe{ordersPath_}, std::runtime_error);
}

TEST_F(CafeTest, RefusesOversizedFileBeforeParsing) {
    std::ofstream output(ordersPath_, std::ios::binary);
    output.seekp(16 * 1024 * 1024);
    output.put(' ');
    output.close();
    ASSERT_TRUE(output);
    EXPECT_THROW(Cafe{ordersPath_}, std::runtime_error);
}

TEST_F(CafeTest, OversizedSavePreservesPreviousFile) {
    OrdersFile file(ordersPath_);
    file.save({});
    const auto original = readOrders();
    std::vector<OrderLine> lines;
    for (int id = 1; id <= 100; ++id) {
        lines.push_back({id, std::string(256, 'x'), 100, 1});
    }
    OrderBook oversized;
    for (int id = 1; id <= 650; ++id) {
        oversized.emplace(id, Order::restore(id, OrderStatus::Accepted, DiscountType::None,
                                             OrderType::Takeaway, std::nullopt, lines));
    }
    EXPECT_THROW(file.save(oversized), std::runtime_error);
    EXPECT_EQ(readOrders(), original);
    EXPECT_TRUE(file.load().empty());
}

TEST_F(CafeTest, InconsistentOrderBookCannotReplaceSavedFile) {
    OrdersFile file(ordersPath_);
    file.save({});
    const auto original = readOrders();
    OrderBook inconsistent;
    inconsistent.emplace(2, Order(1, Dish{1, "Чай", "Меню", 123, true}, 2, OrderType::Takeaway));
    EXPECT_THROW(file.save(inconsistent), std::invalid_argument);
    EXPECT_EQ(readOrders(), original);
}

struct InvalidFile {
    const char* testName;
    const char* contents;
};

class InvalidOrdersFileTest : public CafeTest, public testing::WithParamInterface<InvalidFile> {};

TEST_P(InvalidOrdersFileTest, RefusesToOpenAndLeavesOriginalBytes) {
    writeOrders(GetParam().contents);
    EXPECT_THROW(Cafe{ordersPath_}, std::runtime_error);
    EXPECT_EQ(readOrders(), GetParam().contents);
}

INSTANTIATE_TEST_SUITE_P(CorruptData, InvalidOrdersFileTest, testing::Values(
    InvalidFile{"Empty", ""},
    InvalidFile{"UnknownVersion", "CAFE_ORDERS_V9\n"},
    InvalidFile{"TruncatedOrder", "CAFE_ORDERS_V2\nORDER 1 0"},
    InvalidFile{"DuplicateOrder", "CAFE_ORDERS_V2\nORDER 1 0 0 2 0 1\nITEM 1 120 1 \"Чай\"\n"
                                  "ORDER 1 0 0 2 0 1\nITEM 1 120 1 \"Чай\"\n"},
    InvalidFile{"DuplicateDish", "CAFE_ORDERS_V2\nORDER 1 0 0 2 0 2\nITEM 1 120 1 \"Чай\"\n"
                                 "ITEM 1 120 1 \"Чай\"\n"},
    InvalidFile{"UnknownStatus", "CAFE_ORDERS_V2\nORDER 1 8 0 2 0 1\nITEM 1 120 1 \"Чай\""},
    InvalidFile{"UnknownDiscount", "CAFE_ORDERS_V2\nORDER 1 0 8 2 0 1\nITEM 1 120 1 \"Чай\""},
    InvalidFile{"UnknownType", "CAFE_ORDERS_V2\nORDER 1 0 0 8 0 1\nITEM 1 120 1 \"Чай\""},
    InvalidFile{"InvalidTable", "CAFE_ORDERS_V2\nORDER 1 0 0 1 21 1\nITEM 1 120 1 \"Чай\""},
    InvalidFile{"TableWithTakeaway", "CAFE_ORDERS_V2\nORDER 1 0 0 2 1 1\nITEM 1 120 1 \"Чай\""},
    InvalidFile{"NoItems", "CAFE_ORDERS_V2\nORDER 1 0 0 2 0 0\n"},
    InvalidFile{"NegativeLineCount", "CAFE_ORDERS_V2\nORDER 1 0 0 2 0 -1\nITEM 1 120 1 \"Чай\""},
    InvalidFile{"HugeLineCount", "CAFE_ORDERS_V2\nORDER 1 0 0 2 0 99999999999999\n"},
    InvalidFile{"PriceOverflow", "CAFE_ORDERS_V2\nORDER 1 0 0 2 0 1\nITEM 1 999999999999999999999 1 \"Чай\""},
    InvalidFile{"UnterminatedName", "CAFE_ORDERS_V2\nORDER 1 0 0 2 0 1\nITEM 1 120 1 \"Чай"},
    InvalidFile{"NameControlByte", "CAFE_ORDERS_V2\nORDER 1 0 0 2 0 1\nITEM 1 120 1 \"Чай\x1b\""},
    InvalidFile{"UnexpectedExtraData", "CAFE_ORDERS_V2\nORDER 1 0 0 2 0 1\nITEM 1 120 1 \"Чай\"\nExtra"}),
    [](const testing::TestParamInfo<InvalidFile>& info) { return info.param.testName; });

TEST_F(CafeTest, ConsoleDisplaysBoardDuringCreationAndOpensItsOrder) {
    Cafe cafe(ordersPath_);
    const auto output = runConsole(cafe, "2\n1\n20\n1\n2\n0\n6\n20\n5\n0\n0\n");
    EXPECT_NE(output.find("ТАБЛО СТОЛИКОВ"), std::string::npos);
    EXPECT_NE(output.find("Свободно: 20 | Занято: 0"), std::string::npos);
    EXPECT_NE(output.find("Свободно: 19 | Занято: 1"), std::string::npos);
    EXPECT_NE(output.find("Столик №20 | Занят | #1 — Принят"), std::string::npos);
    EXPECT_NE(output.find("ЗАКАЗ #1 — Готовится"), std::string::npos);
    EXPECT_EQ(cafe.order(1).status(), OrderStatus::Preparing);
}

TEST_F(CafeTest, ConsoleRejectsOrdersFromOtherTablesAndAllowsFreeTableSelection) {
    Cafe cafe(ordersPath_);
    cafe.createOrder(1, 1, OrderType::DineIn, 1);
    cafe.createOrder(2, 1, OrderType::DineIn, 1);
    cafe.createOrder(3, 1, OrderType::DineIn, 2);
    const auto output = runConsole(cafe, "6\n1\n3\n6\n3\n6\n1\n2\n0\n0\n");
    EXPECT_NE(output.find("У этого столика нет активного заказа с таким номером."), std::string::npos);
    EXPECT_NE(output.find("У этого столика нет активных заказов."), std::string::npos);
    EXPECT_NE(output.find("ЗАКАЗ #2 — Принят"), std::string::npos);
    EXPECT_EQ(output.find("ЗАКАЗ #3"), std::string::npos);
}

TEST_F(CafeTest, ConsoleRecoversFromBadInputAndExitsAtEndOfInput) {
    Cafe cafe(ordersPath_);
    const auto output = runConsole(cafe, std::string(10'000, '9') + "\n-1\n6x\n6\n21\n0\n2\n");
    EXPECT_NE(output.find("Введите целое число от 0 до 6."), std::string::npos);
    EXPECT_NE(output.find("Введите целое число от 0 до 20."), std::string::npos);
    EXPECT_NE(output.find("ТАБЛО СТОЛИКОВ"), std::string::npos);
    EXPECT_TRUE(cafe.orderIds().empty());
}

TEST_F(CafeTest, ConsoleHandlesLastCommandWithoutNewlineAndBackFromTableSelection) {
    Cafe cafe(ordersPath_);
    const auto output = runConsole(cafe, "2\n1\n0\n1");
    EXPECT_NE(output.find("МЕНЮ КАФЕ"), std::string::npos);
    EXPECT_TRUE(cafe.orderIds().empty());
}

TEST_F(CafeTest, ConsoleNumbersMenuItemsAcrossCategories) {
    Cafe cafe(ordersPath_);
    const auto output = runConsole(cafe, "1\n0\n");
    const std::string_view expectedItems[] = {
        "    1. Капучино", "    2. Чай облепиховый", "    3. Американо",
        "    4. Лимонад малиновый", "    5. Сэндвич с курицей", "    6. Паста с грибами",
        "    7. Бургер с говядиной", "    8. Курица с рисом", "    9. Тыквенный крем-суп",
        "    10. Куриный суп с лапшой", "    11. Сырники со сметаной", "    12. Омлет с сыром",
        "    13. Чизкейк", "    14. Медовик — 270,00 руб. (временно нет)",
        "    15. Брауни", "    16. Яблочный штрудель",
    };
    std::size_t position = 0;
    for (const auto item : expectedItems) {
        position = output.find(item, position);
        ASSERT_NE(position, std::string::npos) << item;
        position += item.size();
    }
}

TEST_F(CafeTest, ConsoleSelectsDishesByMenuNumber) {
    Cafe cafe(ordersPath_);
    const auto output = runConsole(cafe, "2\n2\n17\n3\n2\n1\n16\n1\n0\n0\n");
    EXPECT_NE(output.find("Введите целое число от 0 до 16."), std::string::npos);
    const auto order = cafe.order(1);
    ASSERT_EQ(order.lines().size(), 2u);
    EXPECT_EQ(order.lines()[0].dishId, 7);
    EXPECT_EQ(order.lines()[0].quantity, 2);
    EXPECT_EQ(order.lines()[1].dishId, 14);
    EXPECT_EQ(order.lines()[1].quantity, 1);
}

TEST_F(CafeTest, ConsoleEditsSavedOrderByLineNumber) {
    writeOrders("CAFE_ORDERS_V2\n"
                "ORDER 1 0 0 2 0 3\n"
                "ITEM 7 16000 1 \"Американо\"\n"
                "ITEM 3 35000 1 \"Сэндвич с курицей\"\n"
                "ITEM 14 28000 1 \"Яблочный штрудель\"\n");

    {
        Cafe cafe(ordersPath_);
        const auto output = runConsole(cafe, "4\n1\n2\n4\n3\n4\n3\n1\n2\n2\n2\n0\n0\n");
        EXPECT_NE(output.find("Введите целое число от 1 до 3."), std::string::npos);
        EXPECT_NE(output.find("[1] Американо × 1"), std::string::npos);
        EXPECT_NE(output.find("[3] Яблочный штрудель × 4"), std::string::npos);
        EXPECT_NE(output.find("[2] Яблочный штрудель × 2"), std::string::npos);
    }

    const Cafe restored(ordersPath_);
    const auto order = restored.order(1);
    ASSERT_EQ(order.lines().size(), 2u);
    EXPECT_EQ(order.lines()[0].dishId, 3);
    EXPECT_EQ(order.lines()[1].dishId, 14);
    EXPECT_EQ(order.lines()[1].quantity, 2);
}

}  // namespace
}  // namespace cafe
