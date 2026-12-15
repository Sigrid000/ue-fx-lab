#include "perf/model.hpp"

namespace zl::perf {

const char* to_string(const Domain value) noexcept {
    switch (value) {
    case Domain::GameThread: return "GameThread";
    case Domain::RenderThread: return "RenderThread";
    case Domain::RHIThread: return "RHIThread";
    case Domain::GPU: return "GPU";
    case Domain::Task: return "Task";
    case Domain::Loading: return "Loading";
    case Domain::GarbageCollection: return "GarbageCollection";
    case Domain::FileIO: return "FileIO";
    case Domain::Memory: return "Memory";
    case Domain::ShaderCompilation: return "ShaderCompilation";
    case Domain::Other: return "Other";
    }
    return "Other";
}

const char* to_string(const Severity value) noexcept {
    switch (value) {
    case Severity::Info: return "Info";
    case Severity::Warning: return "Warning";
    case Severity::High: return "High";
    case Severity::Critical: return "Critical";
    }
    return "Info";
}

const char* to_string(const Relation value) noexcept {
    switch (value) {
    case Relation::Contains: return "Contains";
    case Relation::Overlaps: return "Overlaps";
    case Relation::CorrelatesWith: return "CorrelatesWith";
    case Relation::Blocks: return "Blocks";
    case Relation::WaitsFor: return "WaitsFor";
    case Relation::Triggers: return "Triggers";
    case Relation::Loads: return "Loads";
    case Relation::Allocates: return "Allocates";
    case Relation::RunsOn: return "RunsOn";
    case Relation::Precedes: return "Precedes";
    }
    return "CorrelatesWith";
}

} // namespace zl::perf
