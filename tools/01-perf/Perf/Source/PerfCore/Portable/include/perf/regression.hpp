#pragma once

#include "model.hpp"

#include <string>
#include <vector>

namespace zl::perf {

struct RegressionMetric {
    std::string name;
    double baseline = 0.0;
    double current = 0.0;
    double delta = 0.0;
    double delta_percent = 0.0;
    Severity severity = Severity::Info;
};

struct RegressionReport {
    bool regressed = false;
    Severity severity = Severity::Info;
    std::vector<RegressionMetric> metrics;
    std::vector<std::string> new_findings;
};

struct RegressionConfig {
    double warning_percent = 8.0;
    double high_percent = 15.0;
    double critical_percent = 30.0;
    double absolute_frame_ms_floor = 0.25;
};

class RegressionAnalyzer final {
public:
    explicit RegressionAnalyzer(RegressionConfig config = {});
    [[nodiscard]] RegressionReport compare(const Report& baseline, const Report& current) const;

private:
    RegressionConfig config_;
};

} // namespace zl::perf
