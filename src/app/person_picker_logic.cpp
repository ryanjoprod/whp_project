#include <algorithm>
#include <unordered_map>

#include "person_picker_logic.h"
#include "text_format.h"

#include "gedcomx/fact.h"

namespace whp {
std::vector<PersonRow>
personRows(const std::vector<storage::PersonSummary> &people,
           const std::vector<gedcomx::SourceDescription> &sources) {
  std::unordered_map<std::string, std::string> sourceLabels;
  for (const auto &s : sources)
    sourceLabels[s.id] =
        s.abbreviation.empty() ? s.primaryTitle() : s.abbreviation;

  std::vector<PersonRow> rows;
  rows.reserve(people.size());
  for (const auto &p : people) {
    PersonRow row;
    row.key = p.key;
    row.name = p.name.empty() ? "(no name)" : p.name;
    row.gender = p.gender.empty() ? "" : gedcomx::formatTypeUri(p.gender);
    row.birth = p.birth;
    row.birthSort = p.birthSort;
    row.source = sourceLabels[p.sourceId];
    row.nameKey = lowercase(row.name);
    row.genderKey = lowercase(row.gender);
    row.sourceKey = lowercase(row.source);
    row.searchKey =
        lowercase(row.name + '\n' + p.otherNames + '\n' + row.birth);
    rows.push_back(std::move(row));
  }
  return rows;
}

std::vector<const PersonRow *>
visiblePersonRows(const std::vector<PersonRow> &rows, const std::string &filter,
                  const std::unordered_set<std::string> &excluded,
                  PersonColumn sortBy, bool ascending) {
  const std::string needle = lowercase(filter);

  std::vector<const PersonRow *> found;
  for (const auto &row : rows) {
    if (excluded.count(row.key))
      continue;
    if (!needle.empty() && row.searchKey.find(needle) == std::string::npos)
      continue;
    found.push_back(&row);
  }

  std::sort(
      found.begin(), found.end(), [&](const PersonRow *a, const PersonRow *b) {
        const PersonRow *first = ascending ? a : b;
        const PersonRow *second = ascending ? b : a;

        if (sortBy == PersonColumn::Birth) {
          if (a->birthSort.has_value() != b->birthSort.has_value())
            return a->birthSort.has_value();
          if (a->birthSort && *a->birthSort != *b->birthSort)
            return *first->birthSort < *second->birthSort;
        } else {
          const auto key = sortBy == PersonColumn::Name ? &PersonRow::nameKey
                           : sortBy == PersonColumn::Gender
                               ? &PersonRow::genderKey
                               : &PersonRow::sourceKey;
          if (first->*key != second->*key)
            return first->*key < second->*key;
        }
        return a->nameKey < b->nameKey; // ties stay in name order either way
      });
  return found;
}
} // namespace whp
