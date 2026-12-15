#pragma once

#include "budget.hpp"
#include "regression.hpp"

#include <string>

namespace zl::perf {

[[nodiscard]] std::string report_to_json(const Report& report, bool pretty = true);
[[nodiscard]] std::string regression_to_json(const RegressionReport& report, bool pretty = true);
[[nodiscard]] std::string budget_to_json(const BudgetResult& result, bool pretty = true);

} // namespace zl::perf
