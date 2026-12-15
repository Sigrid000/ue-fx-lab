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
    return Analyzer::classify_scope(event.domain, event.name);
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

bool Analyzer::is_pacing_idle_scope(const std::string_view name) {
    // Intentional frame pacing (MaxTickRate / t.MaxFPS / vblank) — not a CPU hitch.
    if (contains_ci(name, "IdleWait")) return true;
    if (contains_ci(name, "FEngineLoop::Idle")) return true;
    if (contains_ci(name, "FPlatformProcess::Sleep")) return true;
    if (contains_ci(name, "PlatformProcess::Sleep")) return true;
    if (contains_ci(name, "GameThread Idle")) return true;
    // UE often names the tick-rate wait timer exactly "Idle".
    if (name.size() == 4 && contains_ci(name, "Idle")) return true;
    // SleepNoStats has no timer. The wait is this scope's exclusive time.
    if (contains_ci(name, "UpdateTimeAndHandleMaxTickRate")) return true;
    if (contains_ci(name, "WaitForVBlank")) return true;
    if (contains_ci(name, "AssetDataGatherer") && contains_ci(name, "Sleep")) return true;
    return false;
}

bool Analyzer::is_threadpool_wait_scope(const std::string_view name) {
    return contains_ci(name, "WaitForTasks") || contains_ci(name, "WaitUntilTasksComplete") || contains_ci(name, "BusyWaitUntilTasksComplete") || contains_ci(name, "LookingForWork");
}

std::vector<FrameSample> Analyzer::coalesce_frames(std::vector<FrameSample> frames, const double session_duration_ms) {
    frames.erase(std::remove_if(frames.begin(), frames.end(), [&](const FrameSample& frame) {
        const double duration = frame.duration_ms();
        if (!(duration > 0.0) || !std::isfinite(frame.start_ms) || !std::isfinite(frame.end_ms)) return true;
        // A single interval longer than the capture is not a frame.
        if (session_duration_ms > 0.0 && duration > session_duration_ms + 50.0) return true;
        return false;
    }), frames.end());

    if (frames.size() >= 2) {
        std::vector<char> nested(frames.size(), 0);
        for (std::size_t i = 0; i < frames.size(); ++i) {
            int contained = 0;
            for (std::size_t j = 0; j < frames.size(); ++j) {
                if (i == j) continue;
                const double mid = (frames[j].start_ms + frames[j].end_ms) * 0.5;
                if (mid > frames[i].start_ms && mid < frames[i].end_ms) ++contained;
            }
            if (contained >= 3) nested[i] = 1;
        }
        std::vector<FrameSample> filtered;
        filtered.reserve(frames.size());
        for (std::size_t i = 0; i < frames.size(); ++i) {
            if (!nested[i]) filtered.push_back(std::move(frames[i]));
        }
        frames = std::move(filtered);
    }

    std::sort(frames.begin(), frames.end(), [](const FrameSample& a, const FrameSample& b) {
        if (a.start_ms != b.start_ms) return a.start_ms < b.start_ms;
        return a.end_ms < b.end_ms;
    });

    std::vector<FrameSample> kept;
    kept.reserve(frames.size());
    for (const FrameSample& frame : frames) {
        // The next real frame starts when the previous one ends. An overlapping copy starts earlier.
        if (!kept.empty() && frame.start_ms < kept.back().end_ms - 1.0) continue;
        kept.push_back(frame);
    }
    return kept;
}

FrameDiagnosis Analyzer::diagnose_frame(const Session& session, const FrameSample& frame) const {
    FrameDiagnosis diagnosis;
    diagnosis.frame_index = frame.index;
    diagnosis.wall_ms = frame.duration_ms();
    diagnosis.frame_ms = frame.duration_ms(); // overwritten by analyze() with busy_ms

    for (const auto& event : session.events) {
        if (is_pacing_idle_scope(event.name)) continue;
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

    // Wall interval vs busy work: subtract GameThread pacing idle (MaxTickRate sleep) from hitch metrics.
    std::vector<double> wall_times;
    std::vector<double> busy_times;
    std::unordered_map<std::uint64_t, double> busy_by_frame;
    wall_times.reserve(session.frames.size());
    busy_times.reserve(session.frames.size());
    for (const auto& frame : session.frames) {
        const double wall_ms = frame.duration_ms();
        double idle_ms = 0.0;
        for (const auto& event : session.events) {
            if (event.domain != Domain::GameThread) continue;
            if (!is_pacing_idle_scope(event.name)) continue;
            const double ov = overlap_ms(frame.start_ms, frame.end_ms, event.start_ms, event.end_ms);
            if (ov <= 0.0) continue;
            const auto it = exclusive_by_id.find(event.id);
            const double excl = it != exclusive_by_id.end() ? it->second : event.duration_ms();
            const double dur = std::max(event.duration_ms(), 1e-9);
            idle_ms += excl * (ov / dur);
        }
        idle_ms = std::min(idle_ms, wall_ms);
        const double busy_ms = std::max(0.0, wall_ms - idle_ms);
        wall_times.push_back(wall_ms);
        busy_times.push_back(busy_ms);
        busy_by_frame[frame.index] = busy_ms;

        if (busy_ms > 25.0) ++report.hitch_25_count;
        if (busy_ms > 33.333) ++report.hitch_33_count;
        if (busy_ms > 50.0) ++report.hitch_50_count;
        if (busy_ms > 100.0) ++report.hitch_100_count;
    }
    report.frame_time = distribution(busy_times);
    report.frame_interval = distribution(wall_times);

    std::unordered_map<std::string, Aggregate> aggregate;
    for (const auto& event : session.events) {
        if (is_pacing_idle_scope(event.name)) continue; // idle sleep is not a hotspot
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

    // Diagnose the N worst frames by busy time (not wall interval).
    std::vector<const FrameSample*> sorted_frames;
    sorted_frames.reserve(session.frames.size());
    for (const auto& frame : session.frames) sorted_frames.push_back(&frame);
    std::sort(sorted_frames.begin(), sorted_frames.end(), [&](const FrameSample* a, const FrameSample* b) {
        return busy_by_frame[a->index] > busy_by_frame[b->index];
    });
    if (sorted_frames.size() > config_.worst_frame_count) sorted_frames.resize(config_.worst_frame_count);
    for (const auto* frame : sorted_frames) {
        FrameDiagnosis diagnosis = diagnose_frame(session, *frame);
        diagnosis.frame_ms = busy_by_frame[frame->index];
        for (auto& [domain, value] : diagnosis.domain_ms) {
            if (domain != Domain::GarbageCollection && domain != Domain::Loading && domain != Domain::ShaderCompilation &&
                domain != Domain::FileIO) {
                value = std::min(value, diagnosis.frame_ms);
            }
        }
        report.worst_frames.push_back(std::move(diagnosis));
    }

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

    AppendFindings(report);
    return report;
}

void Analyzer::AppendFindings(Report& report) const {
    if (report.frame_interval.p95 > report.frame_time.p95 * 1.5 + 1.0 &&
        report.frame_interval.p95 > config_.target_frame_ms * 1.25) {
        Finding pacing;
        pacing.id = "frame-pacing-idle";
        pacing.severity = Severity::Info;
        pacing.category = "Pacing";
        pacing.title = "Frame interval includes intentional idle (tick-rate / MaxFPS sleep)";
        pacing.explanation = "Wall-clock frame interval P95 is " + format_ms(report.frame_interval.p95) +
                             " while busy P95 is " + format_ms(report.frame_time.p95) +
                             ". Hitch metrics use busy time only.";
        pacing.confidence = 0.9;
        pacing.recommendations = {"This is usually MaxTickRate / t.MaxFPS / VSync pacing, not a CPU hitch.",
                                  "Compare busy frame time against Stat FPS; ignore wall interval for hitch ranking."};
        report.findings.push_back(std::move(pacing));
    }

    if (report.frame_time.p95 > config_.target_frame_ms) {
        Finding finding;
        finding.id = "frame-p95-budget";
        finding.severity = report.frame_time.p95 > config_.target_frame_ms * 1.5 ? Severity::High : Severity::Warning;
        finding.category = "FrameTime";
        finding.title = "Busy frame-time P95 exceeds the target budget";
        finding.explanation = "Busy P95 is " + format_ms(report.frame_time.p95) + " against a target of " + format_ms(config_.target_frame_ms) +
                              " (wall interval P95 " + format_ms(report.frame_interval.p95) + ").";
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
        hitch.explanation = "Frame " + std::to_string(worst.frame_index) + " busy time reached " + format_ms(worst.frame_ms) +
                            " (wall interval " + format_ms(worst.wall_ms) + ").";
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
}

Domain Analyzer::classify_scope(const Domain thread_domain, const std::string_view name) {
    const auto has = [&](const std::string_view value) { return contains_ci(name, value); };
    if (has("garbage") || has("collectgarbage") || has("gc.")) return Domain::GarbageCollection;
    if (has("shadercompile") || has("shader compilation")) return Domain::ShaderCompilation;
    if (has("loadpackage") || has("asyncload") || has("streamable") || has("assetload")) return Domain::Loading;
    if (has("file") && (has("read") || has("io"))) return Domain::FileIO;
    return thread_domain;
}

std::vector<FrameLoad> Analyzer::frame_loads(const std::vector<FrameSample>& frames, const std::vector<IdleSpan>& idle_in) {
    std::vector<IdleSpan> idle = idle_in;
    std::sort(idle.begin(), idle.end(), [](const IdleSpan& a, const IdleSpan& b) {
        if (a.start_ms != b.start_ms) return a.start_ms < b.start_ms;
        return a.end_ms < b.end_ms;
    });

    std::vector<FrameLoad> out;
    out.reserve(frames.size());
    std::size_t cursor = 0;
    for (const auto& frame : frames) {
        while (cursor < idle.size() && idle[cursor].end_ms <= frame.start_ms) ++cursor;
        double idle_ms = 0.0;
        for (std::size_t index = cursor; index < idle.size() && idle[index].start_ms < frame.end_ms; ++index) {
            const double overlap = overlap_ms(frame.start_ms, frame.end_ms, idle[index].start_ms, idle[index].end_ms);
            if (overlap <= 0.0) continue;
            const double duration = std::max(idle[index].end_ms - idle[index].start_ms, 1e-9);
            idle_ms += idle[index].exclusive_ms * (overlap / duration);
        }
        FrameLoad load;
        load.index = frame.index;
        load.start_ms = frame.start_ms;
        load.end_ms = frame.end_ms;
        load.wall_ms = frame.duration_ms();
        idle_ms = std::min(idle_ms, load.wall_ms);
        load.busy_ms = std::max(0.0, load.wall_ms - idle_ms);
        out.push_back(load);
    }
    return out;
}

Report Analyzer::analyze_summary(const Session& session, const TraceSummary& summary, std::vector<FrameDiagnosis> worst_frames,
                                 const std::vector<TimelineEvent>& evidence_events) const {
    Report report;
    report.session_name = session.name;
    report.build_id = session.build_id;
    report.scenario = session.scenario;
    report.platform = session.platform;

    const std::vector<FrameLoad> loads = frame_loads(session.frames, summary.game_thread_idle);
    std::unordered_map<std::uint64_t, const FrameLoad*> load_by_index;
    std::vector<double> wall_times;
    std::vector<double> busy_times;
    wall_times.reserve(loads.size());
    busy_times.reserve(loads.size());
    for (const auto& load : loads) {
        load_by_index.emplace(load.index, &load);
        wall_times.push_back(load.wall_ms);
        busy_times.push_back(load.busy_ms);
        if (load.busy_ms > 25.0) ++report.hitch_25_count;
        if (load.busy_ms > 33.333) ++report.hitch_33_count;
        if (load.busy_ms > 50.0) ++report.hitch_50_count;
        if (load.busy_ms > 100.0) ++report.hitch_100_count;
    }
    report.frame_time = distribution(busy_times);
    report.frame_interval = distribution(wall_times);

    report.hotspots.reserve(summary.scopes.size());
    for (const auto& scope : summary.scopes) {
        Hotspot hotspot;
        hotspot.name = scope.name;
        hotspot.domain = scope.domain;
        hotspot.occurrences = scope.occurrences;
        hotspot.inclusive_ms = scope.inclusive_ms;
        hotspot.exclusive_ms = scope.exclusive_ms;
        hotspot.average_ms = scope.occurrences ? scope.inclusive_ms / static_cast<double>(scope.occurrences) : 0.0;
        hotspot.p95_ms = scope.p95_ms;
        hotspot.max_ms = scope.max_ms;
        report.hotspots.push_back(std::move(hotspot));
    }
    std::sort(report.hotspots.begin(), report.hotspots.end(), [](const Hotspot& a, const Hotspot& b) {
        return a.exclusive_ms > b.exclusive_ms;
    });
    if (report.hotspots.size() > config_.max_hotspots) report.hotspots.resize(config_.max_hotspots);

    for (auto& diagnosis : worst_frames) {
        if (const auto it = load_by_index.find(diagnosis.frame_index); it != load_by_index.end()) {
            diagnosis.wall_ms = it->second->wall_ms;
            diagnosis.frame_ms = it->second->busy_ms;
        }
        for (auto& [domain, value] : diagnosis.domain_ms) {
            if (domain != Domain::GarbageCollection && domain != Domain::Loading && domain != Domain::ShaderCompilation &&
                domain != Domain::FileIO) {
                value = std::min(value, diagnosis.frame_ms);
            }
        }
    }
    std::sort(worst_frames.begin(), worst_frames.end(), [](const FrameDiagnosis& a, const FrameDiagnosis& b) {
        return a.frame_ms > b.frame_ms;
    });
    if (worst_frames.size() > config_.worst_frame_count) worst_frames.resize(config_.worst_frame_count);
    report.worst_frames = std::move(worst_frames);

    std::unordered_map<std::uint64_t, const FrameSample*> frame_by_index;
    for (const auto& frame : session.frames) frame_by_index.emplace(frame.index, &frame);
    for (const auto& diagnosis : report.worst_frames) {
        const auto frame_node_id = 0xF000000000000000ULL | diagnosis.frame_index;
        report.evidence_nodes.push_back({frame_node_id, "Frame " + std::to_string(diagnosis.frame_index), Domain::Other,
                                         0.0, diagnosis.frame_ms, std::min(1.0, diagnosis.frame_ms / 50.0), diagnosis.frame_index});
    }
    for (const auto& event : evidence_events) {
        report.evidence_nodes.push_back({event.id, event.name, classify_by_name(event), event.start_ms, event.end_ms,
                                         std::min(1.0, event.duration_ms() / 20.0), std::nullopt});
        for (const auto& diagnosis : report.worst_frames) {
            const auto frame_it = frame_by_index.find(diagnosis.frame_index);
            if (frame_it == frame_by_index.end()) continue;
            const FrameSample& frame = *frame_it->second;
            if (overlap_ms(frame.start_ms, frame.end_ms, event.start_ms, event.end_ms) <= 0.0) continue;
            const auto frame_node_id = 0xF000000000000000ULL | frame.index;
            report.evidence_edges.push_back({frame_node_id, event.id, Relation::Overlaps,
                                             std::min(1.0, event.duration_ms() / std::max(0.001, frame.duration_ms()))});
        }
    }

    AppendFindings(report);
    return report;
}

} // namespace zl::perf
