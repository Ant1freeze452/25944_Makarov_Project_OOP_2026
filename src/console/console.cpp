#include "console.h"

#include <algorithm>
#include <exception>
#include <istream>
#include <limits>
#include <ostream>
#include <sstream>
#include <string>

namespace cafe {
namespace {

struct InputClosed {};

constexpr int maxId = std::numeric_limits<int>::max();
constexpr int lastStatus = static_cast<int>(OrderStatus::Cancelled);

const char* statusName(OrderStatus status) {
    switch (status) {
    case OrderStatus::Accepted: return "Принят";
    case OrderStatus::Preparing: return "Готовится";
    case OrderStatus::Ready: return "Готов";
    case OrderStatus::Issued: return "Выдан";
    case OrderStatus::Cancelled: return "Отменён";
    }
    return "Неизвестный";
}

const char* discountName(DiscountType discount) {
    switch (discount) {
    case DiscountType::None: return "Без скидки";
    case DiscountType::Student: return "Студенческая, 10%";
    case DiscountType::LargeOrder: return "На заказ от 1 500 руб., 5%";
    }
    return "Неизвестная";
}

std::string orderTypeLabel(const Order& order) {
    switch (order.type()) {
    case OrderType::DineIn:
        return "В зале, столик №" + std::to_string(order.tableNumber().value());
    case OrderType::Takeaway:
        return "С собой";
    case OrderType::Unspecified:
        return "Не указан";
    }
    return "Неизвестный";
}

std::string formatMoney(Money amount) {
    const Money kopecks = amount % 100;
    return std::to_string(amount / 100) + (kopecks < 10 ? ",0" : ",")
        + std::to_string(kopecks) + " руб.";
}

}  // namespace

Console::Console(Cafe& cafe, std::istream& input, std::ostream& output)
    : cafe_(cafe), input_(input), output_(output) {}

int Console::readNumber(const char* prompt, int minimum, int maximum) {
    constexpr std::size_t maxInputLength = 128;
    for (;;) {
        output_ << prompt << std::flush;
        std::string line;
        char character = 0;
        while (input_.get(character) && character != '\n') {
            if (line.size() <= maxInputLength) {
                line.push_back(character);
            }
        }
        if (!input_ && (input_.bad() || line.empty())) {
            throw InputClosed{};
        }
        if (line.size() <= maxInputLength) {
            std::istringstream parser(line);
            int value = 0;
            char extra = 0;
            if ((parser >> value) && !(parser >> extra) && value >= minimum && value <= maximum) {
                return value;
            }
        }
        output_ << "Введите целое число от " << minimum << " до " << maximum << ".\n";
    }
}

void Console::showTableBoard(const TableBoard& tables) const {
    const auto occupied = static_cast<std::size_t>(
        std::count_if(tables.begin(), tables.end(), [](const auto& orders) { return !orders.empty(); }));
    output_ << "\nТАБЛО СТОЛИКОВ\nСвободно: " << tables.size() - occupied
            << " | Занято: " << occupied << '\n';
    for (std::size_t index = 0; index < tables.size(); ++index) {
        const auto& orders = tables[index];
        output_ << "Столик №" << index + 1 << " | "
                << (orders.empty() ? "Свободен" : "Занят");
        for (const auto& order : orders) {
            output_ << " | #" << order.id << " — " << statusName(order.status);
        }
        output_ << '\n';
    }
}

void Console::openTableOrder() {
    const auto tables = cafe_.tableBoard();
    showTableBoard(tables);
    const int table = readNumber("Номер столика (0 — назад): ", 0, Order::maxTableNumber);
    if (table == 0) {
        return;
    }

    const auto& orders = tables.at(static_cast<std::size_t>(table) - 1);
    if (orders.empty()) {
        output_ << "У этого столика нет активных заказов.\n";
        return;
    }
    if (orders.size() == 1) {
        editOrder(orders.front().id);
        return;
    }

    const int id = readNumber("Номер заказа этого столика (0 — назад): ", 0, maxId);
    if (id == 0) {
        return;
    }
    const auto selected = std::find_if(orders.begin(), orders.end(),
                                       [id](const TableOrder& order) { return order.id == id; });
    if (selected == orders.end()) {
        output_ << "У этого столика нет активного заказа с таким номером.\n";
        return;
    }
    editOrder(id);
}

void Console::showMenu() const {
    output_ << "\nМЕНЮ КАФЕ\n";
    const auto& menu = cafe_.menu();
    std::string category;
    for (std::size_t index = 0; index < menu.size(); ++index) {
        const auto& entry = menu[index];
        if (entry.category != category) {
            category = entry.category;
            output_ << "  " << category << '\n';
        }
        output_ << "    " << index + 1 << ". " << entry.name << " — "
                << formatMoney(entry.price);
        if (!entry.available) {
            output_ << " (временно нет)";
        }
        output_ << '\n';
    }
}

int Console::readMenuDishId(const char* prompt, bool allowBack) {
    showMenu();
    const auto& menu = cafe_.menu();
    const int number = readNumber(prompt, allowBack ? 0 : 1, static_cast<int>(menu.size()));
    return number == 0 ? 0 : menu[static_cast<std::size_t>(number) - 1].id;
}

void Console::showOrders(std::optional<OrderStatus> filter) const {
    const auto ids = cafe_.orderIds(filter);
    if (ids.empty()) {
        output_ << "Заказы не найдены.\n";
        return;
    }
    output_ << "\nСПИСОК ЗАКАЗОВ\n";
    for (const int id : ids) {
        const auto order = cafe_.order(id);
        output_ << '#' << id << " | " << statusName(order.status()) << " | "
                << formatMoney(order.total()) << " | " << orderTypeLabel(order) << '\n';
    }
}

void Console::filterOrders() {
    output_ << "\nФИЛЬТР ПО СТАТУСУ\n";
    for (int i = 0; i <= lastStatus; ++i) {
        output_ << i + 1 << ". " << statusName(static_cast<OrderStatus>(i)) << '\n';
    }
    output_ << "0. Назад\n";
    const int choice = readNumber("Выбор: ", 0, lastStatus + 1);
    if (choice != 0) {
        showOrders(static_cast<OrderStatus>(choice - 1));
    }
}

void Console::showOrder(const Order& order) const {
    output_ << "\nЗАКАЗ #" << order.id() << " — " << statusName(order.status()) << '\n';
    output_ << "Тип заказа: " << orderTypeLabel(order) << '\n';
    const auto& lines = order.lines();
    for (std::size_t index = 0; index < lines.size(); ++index) {
        const auto& line = lines[index];
        output_ << "  [" << index + 1 << "] " << line.name << " × " << line.quantity
                << " — " << formatMoney(line.total()) << '\n';
    }
    output_ << "Сумма: " << formatMoney(order.subtotal()) << '\n'
            << "Скидка: " << discountName(order.discountType()) << " — "
            << formatMoney(order.discountAmount()) << '\n'
            << (order.status() == OrderStatus::Cancelled ? "Сумма отменённого заказа: "
                                                        : "Итого: ")
            << formatMoney(order.total()) << '\n';
}

int Console::readOrderLineDishId(const Order& order) {
    const auto& lines = order.lines();
    const int number = readNumber("Номер позиции в заказе: ", 1, static_cast<int>(lines.size()));
    return lines[static_cast<std::size_t>(number) - 1].dishId;
}

void Console::createOrder() {
    output_ << "\nТИП ЗАКАЗА\n1. В зале\n2. С собой\n0. Назад\n";
    const int choice = readNumber("Выбор: ", 0, 2);
    if (choice == 0) {
        return;
    }
    const auto type = choice == 1 ? OrderType::DineIn : OrderType::Takeaway;
    std::optional<int> tableNumber;
    if (type == OrderType::DineIn) {
        showTableBoard(cafe_.tableBoard());
        const int table = readNumber("Номер столика (0 — назад): ", 0, Order::maxTableNumber);
        if (table == 0) {
            return;
        }
        tableNumber = table;
    }

    const int dishId = readMenuDishId("Номер первого блюда в меню (0 — назад): ", true);
    if (dishId == 0) {
        return;
    }
    const int quantity = readNumber("Количество: ", 1, Order::maxQuantity);
    const int orderId = cafe_.createOrder(dishId, quantity, type, tableNumber);
    output_ << "Создан заказ #" << orderId << ".\n";
    editOrder(orderId);
}

void Console::editOrder(int orderId) {
    for (;;) {
        const auto order = cafe_.order(orderId);
        showOrder(order);

        const bool editable = order.editable();
        const bool cancellable = order.canCancel();
        const auto next = order.nextStatus();
        if (editable) {
            output_ << "1. Добавить блюдо\n2. Изменить количество\n"
                    << "3. Удалить позицию\n4. Выбрать скидку\n";
        }
        if (next) {
            output_ << "5. Перевести в статус «" << statusName(*next) << "»\n";
        }
        if (cancellable) {
            output_ << "6. Отменить заказ\n";
        }
        output_ << "0. Назад\n";

        try {
            const int choice = readNumber("Выбор: ", 0, 6);
            if (choice >= 1 && choice <= 4 && !editable) {
                output_ << "Редактирование недоступно для этого статуса.\n";
                continue;
            }

            switch (choice) {
            case 0:
                return;
            case 1: {
                const int dishId = readMenuDishId("Номер блюда в меню: ", false);
                const int quantity = readNumber("Количество: ", 1, Order::maxQuantity);
                cafe_.addDish(orderId, dishId, quantity);
                break;
            }
            case 2: {
                const int dishId = readOrderLineDishId(order);
                const int quantity = readNumber("Новое количество: ", 1, Order::maxQuantity);
                cafe_.changeQuantity(orderId, dishId, quantity);
                break;
            }
            case 3: {
                const int dishId = readOrderLineDishId(order);
                cafe_.removeDish(orderId, dishId);
                break;
            }
            case 4: {
                output_ << "0. Без скидки\n1. Студенческая, 10%\n"
                        << "2. На заказ от 1 500 руб., 5%\n";
                const int selected = readNumber("Скидка: ", 0, 2);
                cafe_.setDiscount(orderId, static_cast<DiscountType>(selected));
                break;
            }
            case 5:
                if (next) {
                    cafe_.changeStatus(orderId, *next);
                } else {
                    output_ << "Заказ уже закрыт.\n";
                }
                break;
            case 6:
                if (!cancellable) {
                    output_ << "Заказ в этом статусе нельзя отменить.\n";
                } else if (readNumber("Отменить заказ? (1 — да, 0 — нет): ", 0, 1) == 1) {
                    cafe_.changeStatus(orderId, OrderStatus::Cancelled);
                }
                break;
            }
        } catch (const std::exception& error) {
            output_ << "Ошибка: " << error.what() << '\n';
        }
    }
}

void Console::run() {
    output_ << "УЧЁТ ЗАКАЗОВ В КАФЕ\n";
    try {
        for (;;) {
            output_ << "\n1. Меню кафе\n2. Создать заказ\n3. Все заказы\n"
                    << "4. Найти заказ по номеру\n5. Заказы по статусу\n"
                    << "6. Табло столиков\n0. Выход\n";
            try {
                switch (readNumber("Выбор: ", 0, 6)) {
                case 0:
                    return;
                case 1:
                    showMenu();
                    break;
                case 2:
                    createOrder();
                    break;
                case 3:
                    showOrders();
                    break;
                case 4:
                    editOrder(readNumber("Номер заказа: ", 1, maxId));
                    break;
                case 5:
                    filterOrders();
                    break;
                case 6:
                    openTableOrder();
                    break;
                }
            } catch (const std::exception& error) {
                output_ << "Ошибка: " << error.what() << '\n';
            }
        }
    } catch (const InputClosed&) {
        output_ << '\n';
    }
}

}  // namespace cafe
