#pragma once

#include <ReadingPlan.h>

#include <string>
#include <string_view>

inline const std::string PLAN_HEADER = "crosspoint-plan\t1\nid\tsample\ntitle\tSample Plan\n";

inline readingplan::PlanStatus parsePlan(readingplan::Plan& plan, std::string_view text) {
  while (!text.empty()) {
    const size_t end = text.find('\n');
    plan.addLine(text.substr(0, end));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
  }
  return plan.finish();
}
