#include "statistics.hpp"
#include "smo.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
    constexpr double z = 1.643;       // Доверительная вероятность 0.9
    constexpr double delta = 0.10;    // Относительная точность 10%
    constexpr int maxIterations = 12;
    constexpr int maxRequests = 100000;

    double probability(const RunSourceStatistics& s) {
        return s.generated ? static_cast<double>(s.refused) / s.generated : 0.0;
    }

    double requiredN(double p) {
        if (p <= 0 || p >= 1) return std::numeric_limits<double>::infinity();
        return std::ceil(z*z*(1-p)/(p*delta*delta));
    }

    double variance(int n, double sum, double squares) {
        if (n == 0) return 0.0;
        return std::max(0.0, squares/n - (sum/n)*(sum/n));
    }

    template <typename T>
    void cell(const T& value, int width) {
        std::ostringstream out;
        out << std::fixed << std::setprecision(3) << value;
        const std::string s = out.str();
        int symbols = 0;
        for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++symbols;
        std::cout << std::string(std::max(0, width - symbols), ' ') << s << " |";
    }

    int generated(const RunStatistics& r) {
        int sum = 0;
        for (const auto& s : r.sources) sum += s.generated;
        return sum;
    }

    int refused(const RunStatistics& r) {
        int sum = 0;
        for (const auto& s : r.sources) sum += s.refused;
        return sum;
    }

    double overallP(const RunStatistics& r) {
        return generated(r) ? static_cast<double>(refused(r)) / generated(r) : 0.0;
    }

    // Формула методички использует общую вероятность отказа.
    // После пробного N0=100 новые N могут и возрастать, и уменьшаться.
    int nextN(const RunStatistics& r) {
        double target = requiredN(overallP(r));
        if (!std::isfinite(target)) target = 2.0 * generated(r);
        return static_cast<int>(std::max(1.0, std::min(target, static_cast<double>(maxRequests))));
    }

    bool accurateAndStable(const RunStatistics& prev, const RunStatistics& now) {
        const double p0 = overallP(prev), p1 = overallP(now);
        return p0 > 0 && p0 < 1 && p1 > 0 && p1 < 1 &&
               std::abs(p1-p0) < delta*p0;
    }

    RunStatistics experiment(const StudyParameters& p, int count, int iteration) {
        const std::uint32_t seed = p.seed + 0x9e3779b9U * static_cast<std::uint32_t>(iteration);
        Simulation sim(p.sources, p.devices, p.capacity, p.horizon,
                       p.minInterval, p.maxInterval, p.meanService, seed, false, count);
        while (sim.step()) {}
        RunStatistics r = sim.statistics();
        if (generated(r) != count) throw std::logic_error("Сгенерировано не N заявок");
        return r;
    }

    void showResults(const RunStatistics& r) {
        std::cout << "\n========== ИТОГИ (ОР1) ==========\n";
        std::cout << "Источники — заявки:\n";
        cell("И", 4); cell("ген", 9); cell("отказ", 9); cell("Pотк", 9); std::cout << '\n';
        for (std::size_t i = 0; i < r.sources.size(); ++i) {
            const auto& s = r.sources[i];
            const double p = probability(s);
            cell("И" + std::to_string(i+1), 4); cell(s.generated, 9);
            std::ostringstream pText;
            pText << std::fixed << std::setprecision(5) << p;
            cell(s.refused, 9); cell(pText.str(), 9); std::cout << '\n';
        }
        std::cout << "\nИсточники — временные характеристики:\n";
        cell("И", 4); cell("Tож", 10); cell("Tобсл", 10); cell("Tсист", 10);
        cell("Dож", 10); cell("Dобсл", 10); std::cout << '\n';
        for (std::size_t i = 0; i < r.sources.size(); ++i) {
            const auto& s = r.sources[i];
            const double wait = s.completed ? s.sumWait/s.completed : 0.0;
            const double service = s.completed ? s.sumService/s.completed : 0.0;
            cell("И" + std::to_string(i+1), 4); cell(wait, 10); cell(service, 10);
            cell(wait+service, 10); cell(variance(s.completed,s.sumWait,s.sumWaitSquares), 10);
            cell(variance(s.completed,s.sumService,s.sumServiceSquares), 10); std::cout << '\n';
        }
        std::cout << "\nПриборы:\n";
        cell("П", 4); cell("обработано", 12); cell("время занятости", 19); cell("Kисп", 9);
        std::cout << '\n';
        for (std::size_t i = 0; i < r.devices.size(); ++i) {
            const auto& d = r.devices[i];
            cell("П" + std::to_string(i+1), 4); cell(d.served, 12);
            cell(d.busyTime, 19);
            cell(r.realizationTime > 0 ? d.busyTime/r.realizationTime : 0.0, 9);
            std::cout << '\n';
        }
        std::cout << "Время реализации: " << std::fixed << std::setprecision(3)
                  << r.realizationTime << "\n";
    }
}

void runStatisticalStudy(const StudyParameters& p)
{
    if (p.sources <= 0 || p.devices <= 0 || p.capacity <= 0 ||
        p.firstN < 1 || p.firstN > maxRequests ||
        p.horizon <= 0 || p.minInterval <= 0 || p.maxInterval < p.minInterval ||
        p.meanService <= 0 || !std::isfinite(p.horizon) ||
        !std::isfinite(p.minInterval) || !std::isfinite(p.maxInterval) ||
        !std::isfinite(p.meanService))
        throw std::invalid_argument("Некорректные параметры исследования");

    std::cout << "\n=== АВТОМАТИЧЕСКИЙ РЕЖИМ ===\n";
    std::cout << "Точность: 10%, доверительная вероятность: 0.9\n";

    RunStatistics previous = experiment(p, p.firstN, 0);
    std::cout << "N0=" << generated(previous) << ", отказов=" << refused(previous)
              << ", p0=" << overallP(previous) << '\n';

    RunStatistics last = previous;
    bool reached = false;
    int finalIteration = 0;
    for (int i = 1; i <= maxIterations; ++i) {
        const int n = nextN(previous);
        last = experiment(p, n, i);
        finalIteration = i;
        const double p0 = overallP(previous), p1 = overallP(last);
        const bool stable = accurateAndStable(previous, last);
        std::cout << "Итерация " << i << ": N" << i << '=' << n
                  << ", p" << i << '=' << std::fixed << std::setprecision(4) << p1
                  << ", изменение pобщ=";
        if (p0 > 0) std::cout << 100*std::abs(p1-p0)/p0 << '%';
        else std::cout << "н/о";
        std::cout << ", критерий " << (stable ? "выполнен" : "не выполнен") << '\n';
        if (stable) { reached = true; break; }
        if (n == maxRequests) break;
        previous = last;
    }

    std::cout << "\nРезультат: " << (reached ? "ДОСТИГНУТА" : "НЕ ДОСТИГНУТА")
              << ", итерация " << finalIteration << ", N=" << generated(last) << '\n';
    std::cout << "Итоговый эксперимент: " << generated(last) << " заявок, "
              << refused(last) << " отказов, pобщ=" << overallP(last) << '\n';
    std::cout << std::defaultfloat;
    std::cout << "\nПараметры: источников=" << p.sources << ", приборов=" << p.devices
              << ", буфер=" << p.capacity << '\n';
    std::cout << "ИЗ2=U(" << p.minInterval << ", " << p.maxInterval
              << "), среднее ПЗ1=" << p.meanService << ", seed=" << p.seed << '\n';
    showResults(last);
    if (!reached) std::cout << "Критерий не достигнут при заданных ограничениях.\n";
}
