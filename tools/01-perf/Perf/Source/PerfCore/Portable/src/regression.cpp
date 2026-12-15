#include "perf/regression.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace zl::perf {
namespace {

Severity max_severity(const Severity a, const Severity b) {
    return static_cast<int>(a) > static_cast<int>(b) ? a : b;
}

} // namespace

RegressionAnalyzer::RegressionAnalyzer(RegressionConfig config) : config_(config) {}

RegressionReport RegressionAnalyzer::compare(const Report& baseline, const Report& current) const {
    RegressionReport out;

    auto add_metric = [&](std::string name, const double before, const double after, const double absolute_floor) {
        RegressionMetric metric;
        metric.name = std::move(name);
        metric.baseline = before;
        metric.current = after;
        metric.delta = after - before;
        metric.delta_percent = std::abs(before) > 1e-9 ? (metric.delta / before) * 100.0 : (after > 0.0 ? 100.0 : 0.0);
        if (metric.delta > absolute_floor) {
            if (metric.delta_percent >= config_.critical_percent) metric.severity = Severity::Critical;
            else if (metric.delta_percent >= config_.high_percent) metric.severity = Severity::High;
            else if (metric.delta_percent >= config_.warning_percent) metric.severity = Severity::Warning;
        }
        if (metric.severity != Severity::Info) {
            out.regressed = true;
            out.severity = max_severity(out.severity, metric.severity);
        }
        out.metrics.push_back(std::move(metric));
    };

    add_metric("Frame P95 (ms)", baseline.frame_time.p95, current.frame_time.p95, config_.absolute_frame_ms_floor);
    add_metric("Frame P99 (ms)", baseline.frame_time.p99, current.frame_time.p99, config_.absolute_frame_ms_floor);
    add_metric("Frame Max (ms)", baseline.frame_time.maximum, current.frame_time.maximum, 0.5);
    add_metric("Hitches >33ms", static_cast<double>(baseline.hitch_33_count), static_cast<double>(current.hitch_33_count), 0.0);
    add_metric("Hitches >50ms", static_cast<double>(baseline.hitch_50_count), static_cast<double>(current.hitch_50_count), 0.0);

    std::unordered_set<std::string> baseline_ids;
    for (const auto& finding : baseline.findings) baseline_ids.insert(finding.id + ":" + finding.category);
    for (const auto& finding : current.findings) {
        const auto key = finding.id + ":" + finding.category;
        if (!baseline_ids.contains(key) && finding.severity >= Severity::Warning) out.new_findings.push_back(finding.title);
    }

    return out;
}

} // namespace zl::perf
