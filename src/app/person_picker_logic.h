#pragma once

#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "storage/database.h"

namespace whp {
// One line of the person picker. The keys are lowercase copies, made once, for
// filtering and sorting
struct PersonRow {
  std::string key, name, gender, birth, source;
  std::optional<long long> birthSort; // nullopt = unknown
  std::string nameKey, genderKey, sourceKey, searchKey;
};
enum class PersonColumn {
  Name,
  Gender,
  Birth,
  Source
}; // same order as the table's columns

std::vector<PersonRow>
personRows(const std::vector<storage::PersonSummary> &people,
           const std::vector<gedcomx::SourceDescription> &sources);

// The rows to show: not excluded, with the filter in any of the names or the
// birth date (any case), sorted by one column. Unknown birth dates stay at the
// bottom. The pointers are into rows.
std::vector<const PersonRow *>
visiblePersonRows(const std::vector<PersonRow> &rows, const std::string &filter,
                  const std::unordered_set<std::string> &excluded,
                  PersonColumn sortBy, bool ascending);
} // namespace whp
