#include "perf/budget.hpp"

namespace zl::perf {

BudgetResult validate_budget(const Report& report, const BudgetProfile& budget) {
    BudgetResult result;
    result.profile = budget.name;

    auto add = [&](std::string metric, const double limit, const double actual, const Severity severity) {
        if (actual <= limit) return;
        result.passed = false;
        result.violations.push_back({std::move(metric), limit, actual, severity});
    };

    add("Frame P95 (ms)", budget.frame_p95_ms, report.frame_time.p95, Severity::High);
    add("Frame P99 (ms)", budget.frame_p99_ms, report.frame_time.p99, Severity::High);
    add("Frame Max (ms)", budget.frame_max_ms, report.frame_time.maximum, Severity::Critical);
    add("Hitches >33ms", static_cast<double>(budget.hitches_over_33_max), static_cast<double>(report.hitch_33_count), Severity::High);
    add("Hitches >50ms", static_cast<double>(budget.hitches_over_50_max), static_cast<double>(report.hitch_50_count), Severity::High);
    add("Hitches >100ms", static_cast<double>(budget.hitches_over_100_max), static_cast<double>(report.hitch_100_count), Severity::Critical);
    return result;
}

} // namespace zl::perf
