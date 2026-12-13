#include "console.h"

#include <exception>
#include <filesystem>
#include <iostream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#ifdef _WIN32
int wmain(int argc, wchar_t* argv[]) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#else
int main(int argc, char* argv[]) {
#endif

    if (argc > 2) {
        std::cerr << "Запуск: cafe_orders [файл_заказов]\n";
        return 2;
    }

    try {
        const auto path = argc == 2 ? std::filesystem::path(argv[1])
                                    : std::filesystem::path("orders.txt");
        cafe::Cafe cafe(path);
        cafe::Console console(cafe, std::cin, std::cout);
        console.run();
    } catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
