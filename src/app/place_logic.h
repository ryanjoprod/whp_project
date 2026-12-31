#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "gedcomx/place_description.h"

namespace whp {
using gedcomx::PlaceDescription;

using PlaceIndex = std::unordered_map<std::string, const PlaceDescription *>;

PlaceIndex indexPlaces(const std::vector<PlaceDescription> &places);

// "Fairfax, Fairfax County, Virginia": primary names up the FIRST parent chain.
// The place itself need not be in the index (a new, unsaed place).
std::string placeTitle(const PlaceDescription &place, const PlaceIndex &index);

// Every place that has placeId as an ancestor (not placeId itself). These
// cannot be its parents.
std::unordered_set<std::string>
placeDescendants(const std::string &placeId,
                 const std::vector<PlaceDescription> &places);

// Empty text means "no value" (out is reset, no error). Returns an error
// message or "".
std::string parseCoordinate(const std::string &text, double limit,
                            std::optional<double> &out);
std::string
formatCoordinate(double value); // up to 6 deciamls, trailing zeros trimmed

// "" when fine, otherwise the first problem found
std::string validatePlace(const PlaceDescription &place);

// One line of a place picker. The keys are lowercase copies, made once, for
// filtering and sorting
struct PlaceRow {
  std::string id, name, type, title;
  std::string parentId; // the first parent, "" for none
  std::string nameKey, typeKey, titleKey;
};
enum class PlaceColumn {
  Name,
  Type,
  Title
}; // same order as the table's columns

std::vector<PlaceRow> placeRows(const std::vector<PlaceDescription> &places);

// The rows to show: not excluded, with the filter somewhere in the type or
// title (any case), sorted by one column. The pointers are into rows.
std::vector<const PlaceRow *>
visiblePlaceRows(const std::vector<PlaceRow> &rows, const std::string &filter,
                 const std::unordered_set<std::string> *excluded,
                 PlaceColumn sortBy, bool ascending);

// The same rows nested inside their parents. Parents of a match are shown, too.
// Siblings keep the sort order. The pointers are into rows.
struct PlaceTree {
  std::vector<const PlaceRow *> roots;
  std::unordered_map<std::string, std::vector<const PlaceRow *>>
      children; // by parent id
};
PlaceTree placeTree(const std::vector<PlaceRow> &rows,
                    const std::string &filter,
                    const std::unordered_set<std::string> *excluded,
                    PlaceColumn sortBy, bool ascending);

// Every place above placeId (not placeId itself): what to open to show it
std::unordered_set<std::string>
placeAncestors(const std::vector<PlaceRow> &rows, const std::string &placeId);
} // namespace whp
