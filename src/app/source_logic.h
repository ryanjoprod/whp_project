#include <string>
#include <vector>

#include "gedcomx/citation.h"
#include "gedcomx/source_description.h"

namespace whp {
// One line of the source picker. The keys are lowercase copies, made once, for
// filtering and sorting
struct CitationRow {
  std::string id, label, key;
};
struct SourceRow {
  std::string id, title, author, abbreviation;
  std::string titleKey, authorKey, abbreviationKey;
  std::vector<CitationRow> citations; // without the "whole source" one: the
                                      // source row stands for that
};

enum class SourceColumn {
  Title,
  Author,
  Abbreviation
}; // same order as the table's columns

std::vector<SourceRow>
sourceRows(const std::vector<gedcomx::SourceDescription> &sources,
           const std::vector<gedcomx::Citation> &citations);

// A source to show, with the citations to show under it. The points are into
// the rows.
struct VisibleSource {
  const SourceRow *source = nullptr;
  std::vector<const CitationRow *> citations;
  bool matchedByCitation =
      false; // only a citation matched, so the row should be shown open
};

// A source matches the filter on its title, autor or abbreviation and keeps all
// its citations. Otherwise it is listed only for the citations that match.
std::vector<VisibleSource> visibleSourceRows(const std::vector<SourceRow> &rows,
                                             const std::string &filter,
                                             SourceColumn sortBy,
                                             bool ascendaing);
} // namespace whp
