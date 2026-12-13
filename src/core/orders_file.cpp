#include "cafe/orders_file.h"

#include <chrono>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace cafe {
namespace {

constexpr char formatHeader[] = "CAFE_ORDERS_V2";
constexpr char legacyFormatHeader[] = "CAFE_ORDERS_V1";
constexpr std::streamoff maxFileBytes = 16 * 1024 * 1024;

[[noreturn]] void invalidFile() {
    throw std::runtime_error("Файл заказов повреждён или имеет неподдерживаемый формат.");
}

std::filesystem::path normalizePath(const std::filesystem::path& path) {
    const auto name = path.filename();
    if (name.empty() || name == "." || name == "..") {
        throw std::invalid_argument("Укажите имя файла заказов.");
    }
#ifdef _WIN32
    const auto& text = name.native();
    if (text.find(L':') != std::wstring::npos || text.back() == L'.' || text.back() == L' ') {
        throw std::invalid_argument("Некорректное имя файла заказов.");
    }
#endif
    const auto absolute = std::filesystem::absolute(path);
    return std::filesystem::canonical(absolute.parent_path()) / name;
}

bool regularFileExists(const std::filesystem::path& path) {
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (status.type() == std::filesystem::file_type::not_found) {
        return false;
    }
    if (error || !std::filesystem::is_regular_file(status)) {
        throw std::runtime_error("Для заказов нужен обычный файл.");
    }
    return true;
}

class TemporaryOrdersFile {
public:
    explicit TemporaryOrdersFile(const std::filesystem::path& parent) {
        const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto prefix = ".cafe-orders-" + std::to_string(timestamp) + '-';
        for (int attempt = 0; attempt < 32; ++attempt) {
            directory_ = parent / (prefix + std::to_string(attempt));
            path_ = directory_ / "orders.tmp";
#ifdef _WIN32
            if (CreateDirectoryW(directory_.c_str(), nullptr)) {
                return;
            }
            if (GetLastError() != ERROR_ALREADY_EXISTS) {
                break;
            }
#else
            if (::mkdir(directory_.c_str(), 0700) == 0) {
                return;
            }
            if (errno != EEXIST) {
                break;
            }
#endif
        }
        throw std::runtime_error("Не удалось создать временный файл заказов.");
    }

    ~TemporaryOrdersFile() {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
        std::filesystem::remove(directory_, ignored);
    }

    TemporaryOrdersFile(const TemporaryOrdersFile&) = delete;
    TemporaryOrdersFile& operator=(const TemporaryOrdersFile&) = delete;

    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path directory_;
    std::filesystem::path path_;
};

}  // namespace

// Keep the lock for the lifetime of the loaded order book, including every save.
class OrdersFile::Lock {
public:
    explicit Lock(std::filesystem::path path) {
        path += ".lock";
#ifdef _WIN32
        handle_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_SHARING_VIOLATION) {
                throw std::runtime_error("Этот файл заказов уже открыт в другом экземпляре.");
            }
            throw std::runtime_error("Не удалось заблокировать файл заказов.");
        }
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileType(handle_) != FILE_TYPE_DISK || !GetFileInformationByHandle(handle_, &info)
            || (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
            CloseHandle(handle_);
            throw std::runtime_error("Некорректный файл блокировки заказов.");
        }
#else
        descriptor_ = ::open(path.c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
        if (descriptor_ == -1) {
            throw std::runtime_error("Не удалось заблокировать файл заказов.");
        }
        struct stat info{};
        if (::fstat(descriptor_, &info) == -1 || !S_ISREG(info.st_mode)) {
            ::close(descriptor_);
            throw std::runtime_error("Некорректный файл блокировки заказов.");
        }
        if (::flock(descriptor_, LOCK_EX | LOCK_NB) == -1) {
            const int error = errno;
            ::close(descriptor_);
            if (error == EWOULDBLOCK) {
                throw std::runtime_error("Этот файл заказов уже открыт в другом экземпляре.");
            }
            throw std::runtime_error("Не удалось заблокировать файл заказов.");
        }
#endif
    }

    ~Lock() {
#ifdef _WIN32
        CloseHandle(handle_);
#else
        ::close(descriptor_);
#endif
    }

    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;

private:
#ifdef _WIN32
    HANDLE handle_;
#else
    int descriptor_;
#endif
};

OrdersFile::OrdersFile(std::filesystem::path path)
    : path_(normalizePath(path)), lock_(std::make_unique<Lock>(path_)) {}

OrdersFile::~OrdersFile() = default;

OrderBook OrdersFile::load() const {
    if (!regularFileExists(path_)) {
        return {};
    }
    std::ifstream file(path_, std::ios::binary | std::ios::ate);
    if (!file) {
        throw std::runtime_error("Не удалось открыть файл заказов.");
    }
    const auto size = file.tellg();
    if (size < 0 || size > maxFileBytes) {
        throw std::runtime_error("Не удалось прочитать файл заказов размером до 16 МиБ.");
    }
    file.seekg(0);
    std::string contents(static_cast<std::size_t>(size), '\0');
    if (!file.read(contents.data(), static_cast<std::streamsize>(contents.size()))
        || file.peek() != std::char_traits<char>::eof() || file.bad()) {
        invalidFile();
    }
    std::istringstream input(std::move(contents));
    input.imbue(std::locale::classic());
    std::string header;
    if (!(input >> header) || (header != formatHeader && header != legacyFormatHeader)) {
        invalidFile();
    }
    const bool hasOrderType = header == formatHeader;

    OrderBook orders;
    std::string marker;
    while (input >> marker) {
        int id = 0;
        int status = 0;
        int discount = 0;
        int type = static_cast<int>(OrderType::Unspecified);
        int table = 0;
        int lineCount = 0;
        if (marker != "ORDER" || !(input >> id >> status >> discount)) {
            invalidFile();
        }
        if (hasOrderType && !(input >> type >> table)) {
            invalidFile();
        }
        if (!(input >> lineCount) || lineCount < 1
            || static_cast<std::size_t>(lineCount) > Order::maxLines) {
            invalidFile();
        }
        const auto tableNumber = table == 0 ? std::nullopt : std::optional<int>{table};

        std::vector<OrderLine> lines;
        lines.reserve(static_cast<std::size_t>(lineCount));
        for (int i = 0; i < lineCount; ++i) {
            OrderLine line{};
            if (!(input >> marker >> line.dishId >> line.unitPrice >> line.quantity)
                || marker != "ITEM") {
                invalidFile();
            }
            input >> std::ws;
            if (input.peek() != '"' || !(input >> std::quoted(line.name))) {
                invalidFile();
            }
            lines.push_back(std::move(line));
        }

        try {
            auto order = Order::restore(id, static_cast<OrderStatus>(status),
                                        static_cast<DiscountType>(discount),
                                        static_cast<OrderType>(type), tableNumber, std::move(lines));
            if (!orders.emplace(id, std::move(order)).second) {
                invalidFile();
            }
        } catch (const std::invalid_argument&) {
            invalidFile();
        }
    }
    if (!input.eof() || input.bad()) {
        invalidFile();
    }
    return orders;
}

void OrdersFile::save(const OrderBook& orders) const {
    const TemporaryOrdersFile temporary(path_.parent_path());
    std::ofstream output(temporary.path(), std::ios::binary | std::ios::trunc);
    if (!output) {
        throw std::runtime_error("Не удалось открыть временный файл заказов.");
    }
    output.imbue(std::locale::classic());

    output << formatHeader << '\n';
    for (const auto& entry : orders) {
        const auto& order = entry.second;
        if (entry.first != order.id() || order.lines().empty()) {
            throw std::invalid_argument("Некорректная запись в книге заказов.");
        }
        output << "ORDER " << order.id() << ' ' << static_cast<int>(order.status())
               << ' ' << static_cast<int>(order.discountType()) << ' '
               << static_cast<int>(order.type()) << ' ' << order.tableNumber().value_or(0) << ' '
               << order.lines().size() << '\n';
        for (const auto& line : order.lines()) {
            output << "ITEM " << line.dishId << ' ' << line.unitPrice << ' '
                   << line.quantity << ' ' << std::quoted(line.name) << '\n';
        }
        if (!output) {
            throw std::runtime_error("Не удалось записать файл заказов.");
        }
        const auto position = output.tellp();
        if (position < 0) {
            throw std::runtime_error("Не удалось записать файл заказов.");
        }
        if (position > maxFileBytes) {
            throw std::runtime_error("Файл заказов превысил 16 МиБ.");
        }
    }
    output.close();
    if (!output) {
        throw std::runtime_error("Не удалось записать файл заказов.");
    }

    regularFileExists(path_);
#ifdef _WIN32
    if (!MoveFileExW(temporary.path().c_str(), path_.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        throw std::runtime_error("Не удалось заменить файл заказов.");
    }
#else
    std::filesystem::rename(temporary.path(), path_);
#endif
}

}  // namespace cafe
