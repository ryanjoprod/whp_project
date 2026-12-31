#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "gedcomx/event.h"
#include "place_logic.h"

namespace whp {
// One line of the event picker. The keys are lowercase copies, made one, for
// filtering and sorting
struct EventRow {
  std::string id, type, participants, date, place;
  std::optional<long long> dateSort; // nullopt = unknown;
  std::string typeKey, participantKey, placeKey, dateKey;
};
enum class EventColumn {
  Type,
  Participants,
  Date,
  Place
}; // same order as the table's columns

// The events the person is not already in. names maps a person key to the name
// to show.
std::vector<EventRow>
eventRows(const std::vector<gedcomx::Event> &events,
          const std::unordered_map<std::string, std::string> &names,
          const PlaceIndex &places, const std::string &excludedPersonKey);

// The rows with the filter in any column (any case), sorted by column.
// Unknown dates stay at the bottom. The pointers are into rows.
std::vector<const EventRow *>
visibleEventRows(const std::vector<EventRow> &rows, const std::string &filter,
                 EventColumn sortBy, bool ascending);
} // namespace whp
