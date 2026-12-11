#include "smo.hpp"
#include "statistics.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <sstream>
#include <string>

// Числовые параметры можно менять перед экспериментом.
// Значения по умолчанию — демонстрационные, не измерения реальной системы.
template <typename T>
T ask(const std::string& label, T defaultValue) {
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

int main(int argc, char* argv[]) {
    try {
        std::cout << "СМО: анализ телеметрии метеостанций, вариант 6\n"
                  << "ИБ ИЗ2 ПЗ1 Д1ОЗ2 Д1ОО2 Д2Б5 Д2П2 ОР1 ОД3\n\n";

        int sources = 3, devices = 2, capacity = 4;
        double horizon = 20.0, minInterval = 0.8, maxInterval = 2.4;
        double meanService = 3.0;
        unsigned seed = 42;
        int firstN = 100;
        int generationLimit = 0;

        const bool autoMode = argc == 2 && std::string(argv[1]) == "--auto";
        const bool onceMode = argc == 2 && std::string(argv[1]) == "--once";
        if (argc > 1 && !autoMode && !onceMode) {
            std::cout << "Использование: ./smo [--auto|--once]\n";
            return 1;
        }
         {
            std::cout << "Изменить параметры эксперимента? [y/N]: ";
            std::string answer;
            std::getline(std::cin, answer);
            if (answer == "y" || answer == "Y") {
                sources = ask("Количество источников", sources);
                devices = ask("Количество приборов", devices);
                capacity = ask("Вместимость буфера", capacity);
                if (!autoMode) {
                    int stopMode = ask("Окончание генерации: 1 — по времени, 2 — по количеству заявок", 1);
                    if (stopMode == 1) horizon = ask("Конец генерации (модельное время)", horizon);
                    else if (stopMode == 2) {
                        generationLimit = ask("Количество заявок N", firstN);
                        if (generationLimit <= 0) throw std::invalid_argument("N должно быть положительным");
                    } else throw std::invalid_argument("Выберите 1 или 2");
                }
                minInterval = ask("Мин. интервал генерации", minInterval);
                maxInterval = ask("Макс. интервал генерации", maxInterval);
                meanService = ask("Среднее время обслуживания", meanService);
                seed = ask("Зерно генератора случайных чисел", seed);
                if (autoMode) firstN = ask("Начальное количество заявок N0", firstN);
            }
        }

        if (autoMode) {
            runStatisticalStudy({sources,devices,capacity,horizon,minInterval,
                                 maxInterval,meanService,seed,firstN});
            return 0;
        }

        Simulation sim(sources, devices, capacity, horizon,
                       minInterval, maxInterval, meanService, seed, !onceMode, generationLimit);
        std::cout << "\nПараметры: источников=" << sources << ", приборов=" << devices
                  << ", буфер=" << capacity;
        if (generationLimit > 0) std::cout << ", N=" << generationLimit;
        else std::cout << ", конец генерации=" << horizon;
        std::cout << ", ИЗ2=U(" << minInterval << ',' << maxInterval << ")"
                  << ", среднее ПЗ1=" << meanService << ", seed=" << seed << "\n";

        if (onceMode) {
            sim.runAuto();
            return 0;
        }

        std::cout << "\nEnter — один шаг, a — все оставшиеся, s — статистический режим, q — выход.\n";
        for (;;) {
            std::cout << "\nКоманда > ";
            std::string command;
            if (!std::getline(std::cin, command) || command == "q") break;
            if (command == "a") {
                sim.runAuto();
                break;
            }
            if (command == "s") {
                firstN = ask("Начальное количество заявок N0", firstN);
                runStatisticalStudy({sources,devices,capacity,horizon,minInterval,
                                     maxInterval,meanService,seed,firstN});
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
