#include <algorithm>

#include "source_logic.h"
#include "text_format.h"

namespace whp {
std::vector<SourceRow>
sourceRows(const std::vector<gedcomx::SourceDescription> &sources,
           const std::vector<gedcomx::Citation> &citations) {
  std::vector<SourceRow> rows;
  rows.reserve(sources.size());
  for (const auto &s : sources) {
    SourceRow row;
    row.id = s.id;
    row.title =
        s.primaryTitle().empty() ? "(untitled source)" : s.primaryTitle();
    row.author = s.author;
    row.abbreviation = s.abbreviation;
    row.titleKey = lowercase(row.title);
    row.authorKey = lowercase(row.author);
    row.abbreviationKey = lowercase(row.abbreviation);

    for (const auto &c : citations) {
      if (c.sourceId != s.id || gedcomx::isBare(c))
        continue;
      const std::string label = gedcomx::citationSummary(c);
      row.citations.push_back({c.id, label, lowercase(label)});
    }
    std::sort(row.citations.begin(), row.citations.end(),
              [](const CitationRow &a, const CitationRow &b) {
                return a.key < b.key;
              });
    rows.push_back(std::move(row));
  }
  return rows;
}

std::vector<VisibleSource> visibleSourceRows(const std::vector<SourceRow> &rows,
                                             const std::string &filter,
                                             SourceColumn sortBy,
                                             bool ascending) {
  const std::string needle = lowercase(filter);
  const auto matches = [&](const std::string &key) {
    return key.find(needle) != std::string::npos;
  };

  std::vector<VisibleSource> found;
  for (const auto &row : rows) {
    const bool itself = matches(row.titleKey) || matches(row.authorKey) ||
                        matches(row.abbreviationKey);

    VisibleSource visible;
    visible.source = &row;
    for (const auto &c : row.citations)
      if (itself || matches(c.key))
        visible.citations.push_back(&c);

    if (!itself && visible.citations.empty())
      continue;
    visible.matchedByCitation = !itself;
    found.push_back(std::move(visible));
  }

  const auto key = sortBy == SourceColumn::Title ? &SourceRow::titleKey
                   : sortBy == SourceColumn::Author
                       ? &SourceRow::authorKey
                       : &SourceRow::abbreviationKey;
  std::sort(found.begin(), found.end(),
            [&](const VisibleSource &a, const VisibleSource &b) {
              const SourceRow *first = ascending ? a.source : b.source;
              const SourceRow *second = ascending ? b.source : a.source;
              if (first->*key != second->*key)
                return first->*key < second->*key;
              return a.source->titleKey <
                     b.source->titleKey; // ties stay in title order either way
            });

  return found;
}
} // namespace whp
