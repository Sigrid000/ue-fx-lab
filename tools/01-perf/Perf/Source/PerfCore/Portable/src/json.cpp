#include "perf/json.hpp"

#include <iomanip>
#include <sstream>

namespace zl::perf {
namespace {

std::string esc(const std::string& value)
{
    std::string out;
    out.reserve(value.size() + 8);
    for (const char c : value) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out += c; break;
        }
    }
    return out;
}

class Writer {
public:
    explicit Writer(const bool pretty) : pretty_(pretty) {}

    void nl(const int depth)
    {
        if (pretty_) stream_ << '\n' << std::string(static_cast<std::size_t>(depth * 2), ' ');
    }

    void str(const std::string& value) { stream_ << '"' << esc(value) << '"'; }

    std::ostringstream stream_;
    bool pretty_ = false;
};

void write_distribution(Writer& w, const Distribution& d, const int depth)
{
    w.stream_ << '{';
    w.nl(depth + 1); w.stream_ << "\"average\":" << d.average << ',';
    w.nl(depth + 1); w.stream_ << "\"p50\":" << d.p50 << ',';
    w.nl(depth + 1); w.stream_ << "\"p95\":" << d.p95 << ',';
    w.nl(depth + 1); w.stream_ << "\"p99\":" << d.p99 << ',';
    w.nl(depth + 1); w.stream_ << "\"max\":" << d.maximum;
    w.nl(depth); w.stream_ << '}';
}

void write_string_array(Writer& w, const std::vector<std::string>& values, const int depth)
{
    w.stream_ << '[';
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i) w.stream_ << ',';
        w.nl(depth + 1); w.str(values[i]);
    }
    if (!values.empty()) w.nl(depth);
    w.stream_ << ']';
}

template <typename T>
void write_number_array(Writer& w, const std::vector<T>& values, const int depth)
{
    w.stream_ << '[';
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i) w.stream_ << ',';
        w.nl(depth + 1); w.stream_ << values[i];
    }
    if (!values.empty()) w.nl(depth);
    w.stream_ << ']';
}

} // namespace

std::string report_to_json(const Report& report, const bool pretty)
{
    Writer w(pretty);
    w.stream_ << std::fixed << std::setprecision(3) << '{';
    w.nl(1); w.stream_ << "\"schema_version\":1,";
    w.nl(1); w.stream_ << "\"session\":"; w.str(report.session_name); w.stream_ << ',';
    w.nl(1); w.stream_ << "\"build_id\":"; w.str(report.build_id); w.stream_ << ',';
    w.nl(1); w.stream_ << "\"scenario\":"; w.str(report.scenario); w.stream_ << ',';
    w.nl(1); w.stream_ << "\"platform\":"; w.str(report.platform); w.stream_ << ',';
    w.nl(1); w.stream_ << "\"frame_time\":"; write_distribution(w, report.frame_time, 1); w.stream_ << ',';
    w.nl(1); w.stream_ << "\"frame_interval\":"; write_distribution(w, report.frame_interval, 1); w.stream_ << ',';

    w.nl(1); w.stream_ << "\"hitches\":{";
    w.stream_ << "\"over_25\":" << report.hitch_25_count
              << ",\"over_33\":" << report.hitch_33_count
              << ",\"over_50\":" << report.hitch_50_count
              << ",\"over_100\":" << report.hitch_100_count << "},";

    w.nl(1); w.stream_ << "\"hotspots\":[";
    for (std::size_t i = 0; i < report.hotspots.size(); ++i) {
        const auto& h = report.hotspots[i];
        if (i) w.stream_ << ',';
        w.nl(2); w.stream_ << '{' << "\"name\":"; w.str(h.name);
        w.stream_ << ",\"domain\":"; w.str(to_string(h.domain));
        w.stream_ << ",\"occurrences\":" << h.occurrences
                  << ",\"inclusive_ms\":" << h.inclusive_ms
                  << ",\"exclusive_ms\":" << h.exclusive_ms
                  << ",\"average_ms\":" << h.average_ms
                  << ",\"p95_ms\":" << h.p95_ms
                  << ",\"max_ms\":" << h.max_ms << '}';
    }
    if (!report.hotspots.empty()) w.nl(1);
    w.stream_ << "],";

    w.nl(1); w.stream_ << "\"findings\":[";
    for (std::size_t i = 0; i < report.findings.size(); ++i) {
        const auto& f = report.findings[i];
        if (i) w.stream_ << ',';
        w.nl(2); w.stream_ << '{' << "\"id\":"; w.str(f.id);
        w.stream_ << ",\"severity\":"; w.str(to_string(f.severity));
        w.stream_ << ",\"category\":"; w.str(f.category);
        w.stream_ << ",\"title\":"; w.str(f.title);
        w.stream_ << ",\"explanation\":"; w.str(f.explanation);
        w.stream_ << ",\"confidence\":" << f.confidence;
        if (f.frame_index) w.stream_ << ",\"frame_index\":" << *f.frame_index;
        w.stream_ << ",\"evidence\":"; write_number_array(w, f.evidence, 2);
        w.stream_ << ",\"recommendations\":"; write_string_array(w, f.recommendations, 2);
        w.stream_ << '}';
    }
    if (!report.findings.empty()) w.nl(1);
    w.stream_ << "],";

    w.nl(1); w.stream_ << "\"worst_frames\":[";
    for (std::size_t i = 0; i < report.worst_frames.size(); ++i) {
        const auto& frame = report.worst_frames[i];
        if (i) w.stream_ << ',';
        w.nl(2); w.stream_ << "{\"frame_index\":" << frame.frame_index << ",\"frame_ms\":" << frame.frame_ms
                           << ",\"wall_ms\":" << frame.wall_ms << ",\"domains\":{";
        std::size_t d = 0;
        for (const auto& [domain, ms] : frame.domain_ms) {
            if (d++) w.stream_ << ',';
            w.str(to_string(domain)); w.stream_ << ':' << ms;
        }
        w.stream_ << "},\"event_ids\":"; write_number_array(w, frame.event_ids, 2); w.stream_ << '}';
    }
    if (!report.worst_frames.empty()) w.nl(1);
    w.stream_ << "],";

    w.nl(1); w.stream_ << "\"evidence_graph\":{\"nodes\":[";
    for (std::size_t i = 0; i < report.evidence_nodes.size(); ++i) {
        const auto& node = report.evidence_nodes[i];
        if (i) w.stream_ << ',';
        w.nl(3); w.stream_ << "{\"id\":" << node.id << ",\"label\":"; w.str(node.label);
        w.stream_ << ",\"domain\":"; w.str(to_string(node.domain));
        w.stream_ << ",\"start_ms\":" << node.start_ms << ",\"end_ms\":" << node.end_ms << ",\"severity\":" << node.severity;
        if (node.frame_index) w.stream_ << ",\"frame_index\":" << *node.frame_index;
        w.stream_ << '}';
    }
    if (!report.evidence_nodes.empty()) w.nl(2);
    w.stream_ << "],\"edges\":[";
    for (std::size_t i = 0; i < report.evidence_edges.size(); ++i) {
        const auto& edge = report.evidence_edges[i];
        if (i) w.stream_ << ',';
        w.nl(3); w.stream_ << "{\"from\":" << edge.from << ",\"to\":" << edge.to << ",\"relation\":";
        w.str(to_string(edge.relation));
        w.stream_ << ",\"weight\":" << edge.weight << '}';
    }
    if (!report.evidence_edges.empty()) w.nl(2);
    w.stream_ << "]}";

    w.nl(0); w.stream_ << '}';
    return w.stream_.str();
}

std::string regression_to_json(const RegressionReport& report, const bool pretty)
{
    Writer w(pretty);
    w.stream_ << std::fixed << std::setprecision(3) << '{';
    w.nl(1); w.stream_ << "\"schema_version\":1,";
    w.nl(1); w.stream_ << "\"regressed\":" << (report.regressed ? "true" : "false") << ',';
    w.nl(1); w.stream_ << "\"severity\":"; w.str(to_string(report.severity)); w.stream_ << ',';
    w.nl(1); w.stream_ << "\"metrics\":[";
    for (std::size_t i = 0; i < report.metrics.size(); ++i) {
        const auto& m = report.metrics[i];
        if (i) w.stream_ << ',';
        w.nl(2); w.stream_ << '{' << "\"name\":"; w.str(m.name);
        w.stream_ << ",\"baseline\":" << m.baseline << ",\"current\":" << m.current
                  << ",\"delta\":" << m.delta << ",\"delta_percent\":" << m.delta_percent << ",\"severity\":";
        w.str(to_string(m.severity)); w.stream_ << '}';
    }
    if (!report.metrics.empty()) w.nl(1);
    w.stream_ << "],";
    w.nl(1); w.stream_ << "\"new_findings\":"; write_string_array(w, report.new_findings, 1);
    w.nl(0); w.stream_ << '}';
    return w.stream_.str();
}

std::string budget_to_json(const BudgetResult& result, const bool pretty)
{
    Writer w(pretty);
    w.stream_ << std::fixed << std::setprecision(3) << '{';
    w.nl(1); w.stream_ << "\"schema_version\":1,";
    w.nl(1); w.stream_ << "\"profile\":"; w.str(result.profile); w.stream_ << ',';
    w.nl(1); w.stream_ << "\"passed\":" << (result.passed ? "true" : "false") << ',';
    w.nl(1); w.stream_ << "\"violations\":[";
    for (std::size_t i = 0; i < result.violations.size(); ++i) {
        const auto& v = result.violations[i];
        if (i) w.stream_ << ',';
        w.nl(2); w.stream_ << '{' << "\"metric\":"; w.str(v.metric);
        w.stream_ << ",\"budget\":" << v.budget << ",\"actual\":" << v.actual << ",\"severity\":";
        w.str(to_string(v.severity)); w.stream_ << '}';
    }
    if (!result.violations.empty()) w.nl(1);
    w.stream_ << ']';
    w.nl(0); w.stream_ << '}';
    return w.stream_.str();
}

} // namespace zl::perf
