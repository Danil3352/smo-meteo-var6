#include "smo.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <sstream>
#include <string>
#include <random>

template <typename T>
T ask(const std::string& label, T defaultValue)
{
    for (;;) {
        std::cout << label << " [" << defaultValue << "]: ";
        std::string line;
        if (!std::getline(std::cin, line)) throw std::runtime_error("Ввод прерван");
        if (line.empty()) return defaultValue;
        std::istringstream in(line);
        T value;
        std::string extra;
        if ((in >> value) && !(in >> extra)) return value;
        std::cout << "Введите одно корректное число.\n";
    }
}

int main(int argc, char* argv[])
{
    try {
        std::cout << "СМО: анализ телеметрии метеостанций, вариант 6\n"
                  << "ИБ ИЗ2 ПЗ1 Д1ОЗ2 Д1ОО2 Д2Б5 Д2П2 ОР1 ОД3\n\n";

        int sources = 3, devices = 2, capacity = 4;
        double horizon = 20.0, minInterval = 0.8, maxInterval = 2.4;
        double meanService = 3.0;
        unsigned seed = std::random_device{}();;

        const bool autoMode = argc == 2 && std::string(argv[1]) == "--auto";
        if (argc > 1 && !autoMode) {
            std::cout << "Использование: ./smo [--auto]\n";
            return 1;
        }
        if (!autoMode) {
            std::cout << "Изменить параметры эксперимента? [y/N]: ";
            std::string answer;
            std::getline(std::cin, answer);
            if (answer == "y" || answer == "Y") {
                sources = ask("Количество источников", sources);
                devices = ask("Количество приборов", devices);
                capacity = ask("Вместимость буфера", capacity);
                horizon = ask("Конец генерации (модельное время)", horizon);
                minInterval = ask("Мин. интервал генерации", minInterval);
                maxInterval = ask("Макс. интервал генерации", maxInterval);
                meanService = ask("Среднее время обслуживания", meanService);
                seed = ask("Зерно генератора случайных чисел", seed);
            }
        }

        Simulation sim(sources, devices, capacity, horizon,
                       minInterval, maxInterval, meanService, seed);
        std::cout << "\nПараметры: источников=" << sources << ", приборов=" << devices
                  << ", буфер=" << capacity << ", конец генерации=" << horizon
                  << ", ИЗ2=U(" << minInterval << ',' << maxInterval << ")"
                  << ", среднее ПЗ1=" << meanService << ", seed=" << seed << "\n";

        if (autoMode) {
            sim.runAuto();
            return 0;
        }

        std::cout << "\nEnter — один шаг, a — все оставшиеся, q — выход.\n";
        for (;;) {
            std::cout << "\nКоманда > ";
            std::string command;
            if (!std::getline(std::cin, command) || command == "q") break;
            if (command == "a") {
                sim.runAuto();
                break;
            }
            if (!command.empty()) {
                std::cout << "Неизвестная команда.\n";
                continue;
            }
            if (!sim.step()) {
                sim.showResults();
                break;
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Ошибка: " << e.what() << '\n';
        return 1;
    }
}
