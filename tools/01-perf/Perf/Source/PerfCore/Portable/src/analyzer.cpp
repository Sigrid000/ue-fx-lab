#include "perf/analyzer.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <numeric>
#include <sstream>
#include <unordered_map>

namespace zl::perf {
namespace {

struct Aggregate {
    Domain domain = Domain::Other;
    std::uint64_t count = 0;
    double inclusive = 0.0;
    double exclusive = 0.0;
    double maximum = 0.0;
    std::vector<double> samples;
};

struct ExclusiveEntry {
    const TimelineEvent* event = nullptr;
    double child_ms = 0.0;
};

[[nodiscard]] Severity severity_for_frame(const double ms, const AnalyzerConfig& cfg) {
    if (ms >= 100.0) return Severity::Critical;
    if (ms >= cfg.hitch_critical_ms) return Severity::High;
    if (ms >= cfg.hitch_high_ms) return Severity::Warning;
    return Severity::Info;
}

[[nodiscard]] double percentile_sorted(const std::vector<double>& sorted, const double q) {
    if (sorted.empty()) return 0.0;
    if (sorted.size() == 1) return sorted.front();
    const double pos = q * static_cast<double>(sorted.size() - 1);
    const auto lower = static_cast<std::size_t>(std::floor(pos));
    const auto upper = static_cast<std::size_t>(std::ceil(pos));
    const double t = pos - static_cast<double>(lower);
    return sorted[lower] * (1.0 - t) + sorted[upper] * t;
}

[[nodiscard]] Domain classify_by_name(const TimelineEvent& event) {
    const auto has = [&](const std::string_view value) { return Analyzer::contains_ci(event.name, value); };
    if (has("garbage") || has("collectgarbage") || has("gc.")) return Domain::GarbageCollection;
    if (has("shadercompile") || has("shader compilation")) return Domain::ShaderCompilation;
    if (has("loadpackage") || has("asyncload") || has("streamable") || has("assetload")) return Domain::Loading;
    if (has("file") && (has("read") || has("io"))) return Domain::FileIO;
    return event.domain;
}

[[nodiscard]] std::string format_ms(const double value) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(2);
    out << value << " ms";
    return out.str();
}

} // namespace

Analyzer::Analyzer(AnalyzerConfig config) : config_(config) {}

Distribution Analyzer::distribution(const std::vector<double>& values) {
    Distribution out;
    if (values.empty()) return out;
    std::vector<double> sorted = values;
    std::sort(sorted.begin(), sorted.end());
    out.average = std::accumulate(sorted.begin(), sorted.end(), 0.0) / static_cast<double>(sorted.size());
    out.p50 = percentile_sorted(sorted, 0.50);
    out.p95 = percentile_sorted(sorted, 0.95);
    out.p99 = percentile_sorted(sorted, 0.99);
    out.maximum = sorted.back();
    return out;
}

double Analyzer::overlap_ms(const double a_start, const double a_end, const double b_start, const double b_end) noexcept {
    return std::max(0.0, std::min(a_end, b_end) - std::max(a_start, b_start));
}

bool Analyzer::contains_ci(const std::string_view haystack, const std::string_view needle) {
    if (needle.empty()) return true;
    if (needle.size() > haystack.size()) return false;
    for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        bool match = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            const auto a = static_cast<unsigned char>(haystack[i + j]);
            const auto b = static_cast<unsigned char>(needle[j]);
            if (std::tolower(a) != std::tolower(b)) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

FrameDiagnosis Analyzer::diagnose_frame(const Session& session, const FrameSample& frame) const {
    FrameDiagnosis diagnosis;
    diagnosis.frame_index = frame.index;
    diagnosis.frame_ms = frame.duration_ms();

    for (const auto& event : session.events) {
        const double overlap = overlap_ms(frame.start_ms, frame.end_ms, event.start_ms, event.end_ms);
        if (overlap <= 0.0) continue;
        diagnosis.event_ids.push_back(event.id);
        const Domain domain = classify_by_name(event);
        // Only depth zero scopes contribute to broad utilization. Specialized domains are retained even when nested.
        if (event.depth == 0 || domain == Domain::GarbageCollection || domain == Domain::Loading ||
            domain == Domain::ShaderCompilation || domain == Domain::FileIO) {
            diagnosis.domain_ms[domain] += overlap;
        }
    }

    for (auto& [domain, value] : diagnosis.domain_ms) {
        if (domain != Domain::GarbageCollection && domain != Domain::Loading && domain != Domain::ShaderCompilation &&
            domain != Domain::FileIO) {
            value = std::min(value, diagnosis.frame_ms);
        }
    }
    return diagnosis;
}

Report Analyzer::analyze(const Session& session) const {
    Report report;
    report.session_name = session.name;
    report.build_id = session.build_id;
    report.scenario = session.scenario;
    report.platform = session.platform;

    std::vector<double> frame_times;
    frame_times.reserve(session.frames.size());
    for (const auto& frame : session.frames) {
        const double ms = frame.duration_ms();
        frame_times.push_back(ms);
        if (ms > 25.0) ++report.hitch_25_count;
        if (ms > 33.333) ++report.hitch_33_count;
        if (ms > 50.0) ++report.hitch_50_count;
        if (ms > 100.0) ++report.hitch_100_count;
    }
    report.frame_time = distribution(frame_times);

    // Build exclusive-time estimates per thread with a stack over nested timeline scopes.
    std::unordered_map<std::uint32_t, std::vector<const TimelineEvent*>> by_thread;
    for (const auto& event : session.events) by_thread[event.thread_id].push_back(&event);

    std::unordered_map<std::uint64_t, double> exclusive_by_id;
    for (auto& [thread, events] : by_thread) {
        (void)thread;
        std::sort(events.begin(), events.end(), [](const TimelineEvent* a, const TimelineEvent* b) {
            if (a->start_ms != b->start_ms) return a->start_ms < b->start_ms;
            if (a->depth != b->depth) return a->depth < b->depth;
            return a->end_ms > b->end_ms;
        });

        std::vector<ExclusiveEntry> stack;
        for (const auto* event : events) {
            while (!stack.empty() && (event->start_ms >= stack.back().event->end_ms || event->depth <= stack.back().event->depth)) {
                const auto done = stack.back();
                stack.pop_back();
                exclusive_by_id[done.event->id] = std::max(0.0, done.event->duration_ms() - done.child_ms);
            }
            if (!stack.empty() && event->start_ms >= stack.back().event->start_ms && event->end_ms <= stack.back().event->end_ms) {
                stack.back().child_ms += event->duration_ms();
            }
            stack.push_back({event, 0.0});
        }
        while (!stack.empty()) {
            const auto done = stack.back();
            stack.pop_back();
            exclusive_by_id[done.event->id] = std::max(0.0, done.event->duration_ms() - done.child_ms);
        }
    }

    std::unordered_map<std::string, Aggregate> aggregate;
    for (const auto& event : session.events) {
        auto& entry = aggregate[event.name];
        entry.domain = classify_by_name(event);
        ++entry.count;
        entry.inclusive += event.duration_ms();
        entry.exclusive += exclusive_by_id[event.id];
        entry.maximum = std::max(entry.maximum, event.duration_ms());
        entry.samples.push_back(event.duration_ms());
    }

    report.hotspots.reserve(aggregate.size());
    for (auto& [name, entry] : aggregate) {
        Hotspot hotspot;
        hotspot.name = name;
        hotspot.domain = entry.domain;
        hotspot.occurrences = entry.count;
        hotspot.inclusive_ms = entry.inclusive;
        hotspot.exclusive_ms = entry.exclusive;
        hotspot.average_ms = entry.count ? entry.inclusive / static_cast<double>(entry.count) : 0.0;
        hotspot.p95_ms = distribution(entry.samples).p95;
        hotspot.max_ms = entry.maximum;
        report.hotspots.push_back(std::move(hotspot));
    }
    std::sort(report.hotspots.begin(), report.hotspots.end(), [](const Hotspot& a, const Hotspot& b) {
        return a.exclusive_ms > b.exclusive_ms;
    });
    if (report.hotspots.size() > config_.max_hotspots) report.hotspots.resize(config_.max_hotspots);

    // Diagnose the N worst frames.
    std::vector<const FrameSample*> sorted_frames;
    sorted_frames.reserve(session.frames.size());
    for (const auto& frame : session.frames) sorted_frames.push_back(&frame);
    std::sort(sorted_frames.begin(), sorted_frames.end(), [](const FrameSample* a, const FrameSample* b) {
        return a->duration_ms() > b->duration_ms();
    });
    if (sorted_frames.size() > config_.worst_frame_count) sorted_frames.resize(config_.worst_frame_count);
    for (const auto* frame : sorted_frames) report.worst_frames.push_back(diagnose_frame(session, *frame));

    // Evidence nodes are intentionally sparse: only events touching diagnosed frames are emitted.
    std::unordered_map<std::uint64_t, bool> evidence_ids;
    for (const auto& diagnosis : report.worst_frames) {
        const auto frame_node_id = 0xF000000000000000ULL | diagnosis.frame_index;
        report.evidence_nodes.push_back({frame_node_id, "Frame " + std::to_string(diagnosis.frame_index), Domain::Other,
                                         0.0, diagnosis.frame_ms, std::min(1.0, diagnosis.frame_ms / 50.0), diagnosis.frame_index});
        for (const auto event_id : diagnosis.event_ids) evidence_ids[event_id] = true;
    }
    for (const auto& event : session.events) {
        if (!evidence_ids.contains(event.id)) continue;
        report.evidence_nodes.push_back({event.id, event.name, classify_by_name(event), event.start_ms, event.end_ms,
                                         std::min(1.0, event.duration_ms() / 20.0), std::nullopt});
        for (const auto& frame : session.frames) {
            if (overlap_ms(frame.start_ms, frame.end_ms, event.start_ms, event.end_ms) > 0.0) {
                const auto frame_node_id = 0xF000000000000000ULL | frame.index;
                report.evidence_edges.push_back({frame_node_id, event.id, Relation::Overlaps,
                                                 std::min(1.0, event.duration_ms() / std::max(0.001, frame.duration_ms()))});
            }
        }
    }

    if (report.frame_time.p95 > config_.target_frame_ms) {
        Finding finding;
        finding.id = "frame-p95-budget";
        finding.severity = report.frame_time.p95 > config_.target_frame_ms * 1.5 ? Severity::High : Severity::Warning;
        finding.category = "FrameTime";
        finding.title = "Frame-time P95 exceeds the target budget";
        finding.explanation = "P95 is " + format_ms(report.frame_time.p95) + " against a target of " + format_ms(config_.target_frame_ms) + ".";
        finding.confidence = 1.0;
        finding.recommendations = {"Inspect the worst frames and their dominant thread/GPU domains.",
                                   "Compare this capture against a known-good baseline using the regression analyzer."};
        report.findings.push_back(std::move(finding));
    }

    if (!report.worst_frames.empty() && report.worst_frames.front().frame_ms >= config_.hitch_warning_ms) {
        const auto& worst = report.worst_frames.front();
        Finding hitch;
        hitch.id = "worst-frame-hitch";
        hitch.severity = severity_for_frame(worst.frame_ms, config_);
        hitch.category = "Hitch";
        hitch.title = "Significant frame hitch detected";
        hitch.explanation = "Frame " + std::to_string(worst.frame_index) + " reached " + format_ms(worst.frame_ms) + ".";
        hitch.confidence = 1.0;
        hitch.frame_index = worst.frame_index;
        hitch.evidence.push_back(0xF000000000000000ULL | worst.frame_index);

        struct Candidate { Domain domain; const char* category; const char* title; const char* recommendation; };
        constexpr Candidate candidates[] = {
            {Domain::GarbageCollection, "GarbageCollection", "Garbage collection overlaps the hitch", "Reduce allocation churn and inspect GC timing around the affected frame."},
            {Domain::Loading, "AsyncLoading", "Asset loading overlaps the hitch", "Inspect package/asset load requests and move expensive work earlier or further off the critical path."},
            {Domain::ShaderCompilation, "ShaderCompilation", "Shader compilation overlaps the hitch", "Precompile or warm required shaders and investigate runtime compilation paths."},
            {Domain::FileIO, "FileIO", "File I/O overlaps the hitch", "Inspect synchronous reads and storage latency during the hitch."}
        };

        double best_ratio = 0.0;
        const Candidate* best = nullptr;
        for (const auto& candidate : candidates) {
            const auto it = worst.domain_ms.find(candidate.domain);
            if (it == worst.domain_ms.end()) continue;
            const double ratio = it->second / std::max(0.001, worst.frame_ms);
            if (ratio > best_ratio) { best_ratio = ratio; best = &candidate; }
        }
        if (best && best_ratio >= 0.08) {
            hitch.category = best->category;
            hitch.title = best->title;
            hitch.confidence = std::clamp(0.55 + best_ratio, 0.0, 0.98);
            hitch.explanation += " The strongest correlated specialized domain is " + std::string(to_string(best->domain)) +
                                 " (" + format_ms(worst.domain_ms.at(best->domain)) + ").";
            hitch.recommendations.push_back(best->recommendation);
        } else {
            hitch.recommendations.push_back("Inspect GameThread, RenderThread and GPU occupancy for this frame before changing code.");
        }
        report.findings.push_back(std::move(hitch));
    }

    // Dominant-domain classification across the worst frame.
    if (!report.worst_frames.empty()) {
        const auto& worst = report.worst_frames.front();
        const double game = worst.domain_ms.contains(Domain::GameThread) ? worst.domain_ms.at(Domain::GameThread) : 0.0;
        const double render = worst.domain_ms.contains(Domain::RenderThread) ? worst.domain_ms.at(Domain::RenderThread) : 0.0;
        const double gpu = worst.domain_ms.contains(Domain::GPU) ? worst.domain_ms.at(Domain::GPU) : 0.0;
        const double max_cpu = std::max(game, render);
        if (gpu > 0.0 || max_cpu > 0.0) {
            Finding bound;
            bound.id = "dominant-domain";
            bound.severity = Severity::Info;
            bound.category = "Bottleneck";
            bound.frame_index = worst.frame_index;
            bound.confidence = 0.75;
            if (gpu > max_cpu * 1.10) {
                bound.title = "Worst frame is predominantly GPU-bound";
                bound.explanation = "GPU occupancy exceeds the largest CPU domain in the worst frame.";
                bound.recommendations = {"Inspect GPU scopes, passes, draw submission and expensive materials in Unreal Insights/GPU profiler."};
            } else if (game >= std::max(render, gpu)) {
                bound.title = "Worst frame is predominantly GameThread-bound";
                bound.explanation = "GameThread occupancy is the largest measured broad domain in the worst frame.";
                bound.recommendations = {"Inspect high exclusive-time GameThread scopes and task waits before optimizing leaf functions."};
            } else {
                bound.title = "Worst frame is predominantly RenderThread-bound";
                bound.explanation = "RenderThread occupancy is the largest measured broad domain in the worst frame.";
                bound.recommendations = {"Inspect scene updates, draw-command generation and render-thread synchronization."};
            }
            report.findings.push_back(std::move(bound));
        }
    }

    return report;
}

} // namespace zl::perf
