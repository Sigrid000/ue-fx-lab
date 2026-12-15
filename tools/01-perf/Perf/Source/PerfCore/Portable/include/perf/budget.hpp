#pragma once

#include "model.hpp"

#include <cstddef>
#include <limits>
#include <string>
#include <vector>

namespace zl::perf {

struct BudgetProfile {
    std::string name = "Default";
    double frame_p95_ms = std::numeric_limits<double>::infinity();
    double frame_p99_ms = std::numeric_limits<double>::infinity();
    double frame_max_ms = std::numeric_limits<double>::infinity();
    std::size_t hitches_over_33_max = std::numeric_limits<std::size_t>::max();
    std::size_t hitches_over_50_max = std::numeric_limits<std::size_t>::max();
    std::size_t hitches_over_100_max = std::numeric_limits<std::size_t>::max();
};

struct BudgetViolation {
    std::string metric;
    double budget = 0.0;
    double actual = 0.0;
    Severity severity = Severity::High;
};

struct BudgetResult {
    std::string profile;
    bool passed = true;
    std::vector<BudgetViolation> violations;
};

[[nodiscard]] BudgetResult validate_budget(const Report& report, const BudgetProfile& budget);

} // namespace zl::perf
