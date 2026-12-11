#pragma once

#include <cstdint>

// Параметры автоматического статистического исследования.
struct StudyParameters {
    int sources = 3;
    int devices = 2;
    int capacity = 4;
    double horizon = 20.0;
    double minInterval = 0.8;
    double maxInterval = 2.4;
    double meanService = 3.0;
    std::uint32_t seed = 42;
    int firstN = 100;
};

void runStatisticalStudy(const StudyParameters& parameters);
