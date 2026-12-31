#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "place_logic.h"
#include "text_format.h"

namespace {
std::string trimmed(const std::string &s) {
  const auto first = s.find_first_not_of("\t\r\n");
  if (first == std::string::npos)
    return "";
  const auto last = s.find_last_not_of(" \t\r\n");
  return s.substr(first, last - first + 1);
}
} // namespace

namespace whp {
PlaceIndex indexPlaces(const std::vector<PlaceDescription> &places) {
  PlaceIndex index;
  for (const auto &p : places)
    index.emplace(p.id, &p);
  return index;
}

std::string placeTitle(const PlaceDescription &place, const PlaceIndex &index) {
  std::string title;
  std::unordered_set<std::string> seen;
  const PlaceDescription *current = &place;

  while (current) {
    if (!seen.insert(current->id).second)
      break; // never loops, even on bad data

    const std::string name = current->primaryName();
    if (!name.empty()) {
      if (!title.empty())
        title += ", ";
      title += name;
    }

    if (current->jurisdictions.empty())
      break;
    auto it = index.find(current->jurisdictions.front().parentId);
    current = it == index.end() ? nullptr : it->second;
  }

  return title.empty() ? "(unnamed place)" : title;
}

std::unordered_set<std::string>
placeDescendants(const std::string &placeId,
                 const std::vector<PlaceDescription> &places) {
  std::unordered_map<std::string, std::vector<std::string>> children;
  for (const auto &p : places)
    for (const auto &j : p.jurisdictions)
      children[j.parentId].push_back(p.id);

  std::unordered_set<std::string> found;
  std::vector<std::string> todo{placeId};
  while (!todo.empty()) {
    const std::string id = todo.back();
    todo.pop_back();
    auto it = children.find(id);
    if (it == children.end())
      continue;
    for (const auto &child : it->second)
      if (child != placeId && found.insert(child).second)
        todo.push_back(child);
  }
  return found;
}

std::string parseCoordinate(const std::string &text, double limit,
                            std::optional<double> &out) {
  out.reset();
  const std::string t = trimmed(text);
  if (t.empty())
    return "";

  char *end = nullptr;
  const double value = std::strtod(t.c_str(), &end);
  if (end == t.c_str() || *end != '\0' || !std::isfinite(value))
    return "Enter a number in decimal degrees, like 38.8462.";
  if (std::fabs(value) > limit) {
    char message[64];
    std::snprintf(message, sizeof(message), "Must be ebtween -%g and %g.",
                  limit, limit);
    return message;
  }
  out = value;
  return "";
}

std::string formatCoordinate(double value) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.6f", value);
  std::string s = buffer;
  while (!s.empty() && s.back() == '0')
    s.pop_back();
  if (!s.empty() && s.back() == '.')
    s.pop_back();
  if (s == "-0")
    s = "0";
  return s;
}

std::string validatePlace(const PlaceDescription &p) {
  bool anyName = false;
  for (const auto &n : p.names)
    if (!trimmed(n.value).empty())
      anyName = true;
  if (!anyName)
    return "A place needs at least one name.";

  for (const auto &u : p.urls)
    if (trimmed(u.url).empty())
      return "A web link is empty.";

  for (const auto &j : p.jurisdictions) {
    if (j.parentId.empty())
      return "A parent place is not chosen.";
    if (!p.id.empty() && j.parentId == p.id)
      return "A place cannot be its own parent.";
  }

  return "";
}

std::vector<PlaceRow> placeRows(const std::vector<PlaceDescription> &places) {
  const PlaceIndex index = indexPlaces(places);

  std::vector<PlaceRow> rows;
  rows.reserve(places.size());
  for (const auto &p : places) {
    PlaceRow row;
    row.id = p.id;
    row.name = p.primaryName().empty() ? "(unnamed place)" : p.primaryName();
    row.type = p.type;
    row.title = placeTitle(p, index);
    if (!p.jurisdictions.empty())
      row.parentId = p.jurisdictions.front().parentId;
    row.nameKey = lowercase(row.name);
    row.typeKey = lowercase(row.type);
    row.titleKey = lowercase(row.title);
    rows.push_back(std::move(row));
  }
  return rows;
}

std::vector<const PlaceRow *>
visiblePlaceRows(const std::vector<PlaceRow> &rows, const std::string &filter,
                 const std::unordered_set<std::string> *excluded,
                 PlaceColumn sortBy, bool ascending) {
  const std::string needle = lowercase(filter);

  std::vector<const PlaceRow *> found;
  for (const auto &row : rows) {
    if (excluded && excluded->count(row.id))
      continue;
    // the title includes the name, so two checks cover all three columns
    if (!needle.empty() && row.titleKey.find(needle) == std::string::npos &&
        row.typeKey.find(needle) == std::string::npos)
      continue;
    found.push_back(&row);
  }

  const auto key = sortBy == PlaceColumn::Name   ? &PlaceRow::nameKey
                   : sortBy == PlaceColumn::Type ? &PlaceRow::typeKey
                                                 : &PlaceRow::titleKey;
  std::sort(
      found.begin(), found.end(), [&](const PlaceRow *a, const PlaceRow *b) {
        const PlaceRow *first = ascending ? a : b;
        const PlaceRow *second = ascending ? b : a;
        if (first->*key != second->*key)
          return first->*key < second->*key;
        return a->titleKey < b->titleKey; // ties stay in title order either way
      });
  return found;
}

std::unordered_set<std::string>
placeAncestors(const std::vector<PlaceRow> &rows, const std::string &placeId) {
  std::unordered_map<std::string, std::string> parents;
  for (const auto &row : rows)
    parents.emplace(row.id, row.parentId);

  std::unordered_set<std::string> found;
  auto it = parents.find(placeId);
  while (it != parents.end()) {
    const std::string &parent = it->second;
    if (parent == placeId || !parents.count(parent) ||
        !found.insert(parent).second)
      break; // the top, a missing parent, or a loop
    it = parents.find(parent);
  }
  return found;
}

PlaceTree placeTree(const std::vector<PlaceRow> &rows,
                    const std::string &filter,
                    const std::unordered_set<std::string> *excluded,
                    PlaceColumn sortBy, bool ascending) {
  // everything allowed, sorted once; the matches decide what stays
  const auto all = visiblePlaceRows(rows, "", excluded, sortBy, ascending);
  std::unordered_map<std::string, const PlaceRow *> byId;
  for (const PlaceRow *row : all)
    byId.emplace(row->id, row);

  // A place with no usable parent is a root. So is each place in a loop (bad
  // data), or none of them would ever be drawn.
  const auto parentOf = [&](const PlaceRow *row) -> const PlaceRow * {
    const auto first = byId.find(row->parentId);
    if (first == byId.end())
      return nullptr;
    std::unordered_set<const PlaceRow *> seen;
    for (auto it = first; it != byId.end();
         it = byId.find(it->second->parentId)) {
      if (it->second == row)
        return nullptr;
      if (!seen.insert(it->second).second)
        break;
    }
    return first->second;
  };

  std::unordered_set<const PlaceRow *> shown;
  for (const PlaceRow *row :
       filter.empty()
           ? all
           : visiblePlaceRows(rows, filter, excluded, sortBy, ascending)) {
    for (const PlaceRow *p = row; p && shown.insert(p).second;
         p = parentOf(p)) {
    }
  }

  PlaceTree tree;
  for (const PlaceRow *row : all) {
    if (!shown.count(row))
      continue;
    if (const PlaceRow *parent = parentOf(row))
      tree.children[parent->id].push_back(row);
    else
      tree.roots.push_back(row);
  }
  return tree;
}

} // namespace whp
