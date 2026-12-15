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

/** One GameThread pacing scope. Busy time subtracts exclusive overlap, not the whole wall interval. */
struct IdleSpan {
    double start_ms = 0.0;
    double end_ms = 0.0;
    double exclusive_ms = 0.0;
};

/** One timer, already summed across every scope. Built while walking the trace, not from a stored event list. */
struct ScopeRollup {
    std::string name;
    Domain domain = Domain::Other;
    std::uint64_t occurrences = 0;
    double inclusive_ms = 0.0;
    double exclusive_ms = 0.0;
    double max_ms = 0.0;
    double p95_ms = 0.0;
};

struct TraceSummary {
    std::vector<ScopeRollup> scopes;
    std::vector<IdleSpan> game_thread_idle;
};

struct FrameLoad {
    std::uint64_t index = 0;
    double start_ms = 0.0;
    double end_ms = 0.0;
    double wall_ms = 0.0;
    double busy_ms = 0.0;
};

class ZLPERF_PORTABLE_API Analyzer final {
public:
    explicit Analyzer(AnalyzerConfig config = {});

    [[nodiscard]] Report analyze(const Session& session) const;
    /**
     * Report from a streaming reduction. `worst_frames` already hold per-domain overlap for the
     * busiest frames. `evidence_events` is a small capped set, not the raw trace.
     */
    [[nodiscard]] Report analyze_summary(const Session& session, const TraceSummary& summary,
                                         std::vector<FrameDiagnosis> worst_frames,
                                         const std::vector<TimelineEvent>& evidence_events) const;
    [[nodiscard]] FrameDiagnosis diagnose_frame(const Session& session, const FrameSample& frame) const;

    [[nodiscard]] static Distribution distribution(const std::vector<double>& values);
    [[nodiscard]] static double overlap_ms(double a_start, double a_end, double b_start, double b_end) noexcept;
    [[nodiscard]] static bool contains_ci(std::string_view haystack, std::string_view needle);
    /** MaxTickRate / t.MaxFPS / vblank sleep — not a real hitch. Exclusive time is the wait. */
    [[nodiscard]] static bool is_pacing_idle_scope(std::string_view name);
    /** Thread-pool park. Off the game, render, RHI and GPU timelines this is not frame work. */
    [[nodiscard]] static bool is_threadpool_wait_scope(std::string_view name);
    /**
     * Drop a frame interval that covers other frames, then keep one non-overlapping sequence.
     * A trace can emit one span longer than the capture plus extra copies of the same ticks.
     */
    [[nodiscard]] static std::vector<FrameSample> coalesce_frames(std::vector<FrameSample> frames, double session_duration_ms);
    /** Name overrides win (GC, loading, shaders, file IO); otherwise the thread's domain is kept. */
    [[nodiscard]] static Domain classify_scope(Domain thread_domain, std::string_view name);
    /** Frame order is preserved. Idle spans may arrive unsorted. */
    [[nodiscard]] static std::vector<FrameLoad> frame_loads(const std::vector<FrameSample>& frames, const std::vector<IdleSpan>& idle);

private:
    void AppendFindings(Report& report) const;

    AnalyzerConfig config_;
};

} // namespace zl::perf
