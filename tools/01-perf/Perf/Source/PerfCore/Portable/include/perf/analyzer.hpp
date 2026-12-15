#pragma once

#include "model.hpp"

#include <cstddef>
#include <string_view>

namespace zl::perf {

struct AnalyzerConfig {
    double target_frame_ms = 16.667;
    double hitch_warning_ms = 25.0;
    double hitch_high_ms = 33.333;
    double hitch_critical_ms = 50.0;
    std::size_t max_hotspots = 30;
    std::size_t worst_frame_count = 10;
    double regression_warning_percent = 10.0;
};

class Analyzer final {
public:
    explicit Analyzer(AnalyzerConfig config = {});

    [[nodiscard]] Report analyze(const Session& session) const;
    [[nodiscard]] FrameDiagnosis diagnose_frame(const Session& session, const FrameSample& frame) const;

    [[nodiscard]] static Distribution distribution(const std::vector<double>& values);
    [[nodiscard]] static double overlap_ms(double a_start, double a_end, double b_start, double b_end) noexcept;
    [[nodiscard]] static bool contains_ci(std::string_view haystack, std::string_view needle);

private:
    AnalyzerConfig config_;
};

} // namespace zl::perf
