#pragma once

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// When built inside the UE module DLL, export symbols other modules call.
#if defined(PERFCORE_API)
#define ZLPERF_PORTABLE_API PERFCORE_API
#elif defined(ZLPERFGUARDCORE_API)
#define ZLPERF_PORTABLE_API ZLPERFGUARDCORE_API
#else
#define ZLPERF_PORTABLE_API
#endif

namespace zl::perf {

enum class Domain : std::uint8_t {
    GameThread,
    RenderThread,
    RHIThread,
    GPU,
    Task,
    Loading,
    GarbageCollection,
    FileIO,
    Memory,
    ShaderCompilation,
    Other
};

enum class Severity : std::uint8_t { Info, Warning, High, Critical };

enum class Relation : std::uint8_t {
    Contains,
    Overlaps,
    CorrelatesWith,
    Blocks,
    WaitsFor,
    Triggers,
    Loads,
    Allocates,
    RunsOn,
    Precedes
};

struct TimelineEvent {
    std::uint64_t id = 0;
    std::string name;
    Domain domain = Domain::Other;
    std::uint32_t thread_id = 0;
    std::string thread_name;
    double start_ms = 0.0;
    double end_ms = 0.0;
    std::uint32_t depth = 0;

    [[nodiscard]] double duration_ms() const noexcept { return end_ms > start_ms ? end_ms - start_ms : 0.0; }
};

struct FrameSample {
    std::uint64_t index = 0;
    double start_ms = 0.0;
    double end_ms = 0.0;

    [[nodiscard]] double duration_ms() const noexcept { return end_ms > start_ms ? end_ms - start_ms : 0.0; }
};

struct Session {
    std::string name;
    std::string source;
    std::string build_id;
    std::string scenario;
    std::string platform;
    double duration_ms = 0.0;
    /** Inclusive analysis window. Equals the whole session unless a capture bookmark or Trace.File log trims it. */
    double window_start_ms = 0.0;
    double window_end_ms = 0.0;
    std::vector<FrameSample> frames;
    std::vector<TimelineEvent> events;
    std::unordered_map<std::string, double> counters;
};

struct Distribution {
    double average = 0.0;
    double p50 = 0.0;
    double p95 = 0.0;
    double p99 = 0.0;
    double maximum = 0.0;
};

struct Hotspot {
    std::string name;
    Domain domain = Domain::Other;
    std::uint64_t occurrences = 0;
    double inclusive_ms = 0.0;
    double exclusive_ms = 0.0;
    double average_ms = 0.0;
    double p95_ms = 0.0;
    double max_ms = 0.0;
};

struct EvidenceNode {
    std::uint64_t id = 0;
    std::string label;
    Domain domain = Domain::Other;
    double start_ms = 0.0;
    double end_ms = 0.0;
    double severity = 0.0;
    std::optional<std::uint64_t> frame_index;
};

struct EvidenceEdge {
    std::uint64_t from = 0;
    std::uint64_t to = 0;
    Relation relation = Relation::CorrelatesWith;
    double weight = 1.0;
};

struct Finding {
    std::string id;
    Severity severity = Severity::Info;
    std::string category;
    std::string title;
    std::string explanation;
    double confidence = 0.0;
    std::optional<std::uint64_t> frame_index;
    std::vector<std::uint64_t> evidence;
    std::vector<std::string> recommendations;
};

struct FrameDiagnosis {
    std::uint64_t frame_index = 0;
    /** Busy work in the frame (wall minus pacing idle). Used for hitch / ranking. */
    double frame_ms = 0.0;
    /** Raw Game-frame wall interval (includes MaxTickRate / IdleWait sleep). */
    double wall_ms = 0.0;
    std::unordered_map<Domain, double> domain_ms;
    std::vector<std::uint64_t> event_ids;
};

struct Report {
    std::string session_name;
    std::string build_id;
    std::string scenario;
    std::string platform;
    /** Busy frame time (idle/wait for tick-rate removed). Primary hitch / budget metric. */
    Distribution frame_time;
    /** Raw wall-clock Game frame interval (includes intentional pacing sleep). */
    Distribution frame_interval;
    std::size_t hitch_25_count = 0;
    std::size_t hitch_33_count = 0;
    std::size_t hitch_50_count = 0;
    std::size_t hitch_100_count = 0;
    std::vector<Hotspot> hotspots;
    std::vector<Finding> findings;
    std::vector<EvidenceNode> evidence_nodes;
    std::vector<EvidenceEdge> evidence_edges;
    std::vector<FrameDiagnosis> worst_frames;
};

[[nodiscard]] ZLPERF_PORTABLE_API const char* to_string(Domain value) noexcept;
[[nodiscard]] ZLPERF_PORTABLE_API const char* to_string(Severity value) noexcept;
[[nodiscard]] ZLPERF_PORTABLE_API const char* to_string(Relation value) noexcept;

} // namespace zl::perf
