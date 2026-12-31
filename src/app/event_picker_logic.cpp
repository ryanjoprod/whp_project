#include <algorithm>

#include "event_picker_logic.h"
#include "text_format.h"

#include "gedcomx/fact.h"

namespace whp {
std::vector<EventRow>
eventRows(const std::vector<gedcomx::Event> &events,
          const std::unordered_map<std::string, std::string> &names,
          const PlaceIndex &places, const std::string &excludedPersonKey) {
  std::vector<EventRow> rows;
  for (const auto &e : events) {
    const bool alreadyIn = std::any_of(e.roles.begin(), e.roles.end(),
                                       [&](const gedcomx::EventRole &r) {
                                         return r.personId == excludedPersonKey;
                                       });
    if (alreadyIn)
      continue;

    EventRow row;
    row.id = e.id;
    row.type = gedcomx::formatTypeUri(e.type);
    if (!e.description.empty())
      row.type += " - " + e.description;

    std::vector<std::string> people;
    for (const auto &role : e.roles) {
      const auto it = names.find(role.personId);
      people.push_back(it != names.end() && !it->second.empty() ? it->second
                                                                : "(unnamed)");
    }
    row.participants = joinNonEmpty(people, ", ");

    row.date = e.date.original;
    row.dateSort = e.date.sortValue;

    row.place = e.place.original; // what the source says, else the linked place
    if (row.place.empty()) {
      const auto it = places.find(e.place.descriptionId);
      if (it != places.end())
        row.place = placeTitle(*it->second, places);
    }

    row.typeKey = lowercase(row.type);
    row.participantKey = lowercase(row.participants);
    row.placeKey = lowercase(row.place);
    row.dateKey = lowercase(row.date);
    rows.push_back(std::move(row));
  }

  return rows;
}

std::vector<const EventRow *>
visibleEventRows(const std::vector<EventRow> &rows, const std::string &filter,
                 EventColumn sortBy, bool ascending) {
  const std::string needle = lowercase(filter);
  const auto matches = [&](const std::string &key) {
    return key.find(needle) != std::string::npos;
  };

  std::vector<const EventRow *> found;
  for (const auto &row : rows) {
    if (matches(row.typeKey) || matches(row.participantKey) ||
        matches(row.dateKey) || matches(row.placeKey))
      found.push_back(&row);
  }

  std::stable_sort(
      found.begin(), found.end(), [&](const EventRow *a, const EventRow *b) {
        const EventRow *first = ascending ? a : b;
        const EventRow *second = ascending ? b : a;

        if (sortBy == EventColumn::Date) {
          if (a->dateSort.has_value() != b->dateSort.has_value())
            return a->dateSort.has_value();
          return a->dateSort && *first->dateSort < *second->dateSort;
        }
        const auto key = sortBy == EventColumn::Type ? &EventRow::typeKey
                         : sortBy == EventColumn::Participants
                             ? &EventRow::participantKey
                             : &EventRow::placeKey;
        return first->*key < second->*key;
      });
  return found;
}
} // namespace whp
