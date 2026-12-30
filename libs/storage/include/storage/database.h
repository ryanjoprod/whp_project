#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "gedcomx/agent.h"
#include "gedcomx/citation.h"
#include "gedcomx/document.h"
#include "gedcomx/event.h"
#include "gedcomx/person.h"
#include "gedcomx/place_description.h"
#include "gedcomx/relationship.h"
#include "gedcomx/source_description.h"
#include "storage/migrations.h"

namespace storage {
// Strips a known sourceId prefix off a row-key to recover the bare local id
// (e.g. stripRowKeyPrefix("S1:P1", "S1") -> "P1"). Used anywhere a Person's
// or Relationship's row-key needs converting back to its original GEDCOM X
// local id - for creating new relationships/facts, or exporting data.
std::string stripRowKeyPrefix(const std::string &rowKey,
                              const std::string &sourceId);

struct PersonRef {
  std::string sourceId;
  std::string localId;
};

struct AggregatePerson {
  std::string aggregateId;
  std::vector<gedcomx::Name> names;
  std::vector<gedcomx::Fact> facts;

  std::string primaryFullText() const {
    if (!names.empty() && !names[0].nameForms.empty()) {
      return names[0].nameForms[0].fullText;
    }

    return "";
  }
};

struct SourceExport {
  std::vector<gedcomx::Person> persons;
  std::vector<gedcomx::Relationship> relationships;
  std::vector<gedcomx::SourceDescription>
      otherSources; // other sources the export cites,so the files is
                    // self-contained
  std::vector<gedcomx::Citation>
      citations; // real citations only; bare ones are just "#S1" on a reference
  std::vector<gedcomx::Event> events;
  std::vector<gedcomx::PlaceDescription>
      places; // used by this souce, with their ancestors; ids as the file knows
              // them
};

struct Reference {
  std::string kind; // "Person", "Person fact", "Relationship", "Relationship
                    // fact", "Event", "Event role", "Place"
  std::string ownerKey; // row key or id of the citing record; kept so a later
                        // step can jump to it
  std::string
      label; // readable, e.g. "Birth of Abraham", "Marriage: Abraham & Sarah"
  std::string
      citationId; // which citation it cites; tells a source's list which one
};

struct PersonSummary {
  std::string key; // row key
  std::string sourceId;
  std::string name;       // the primary name
  std::string otherNames; // the rest, one per line, so a filter can find them
  std::string gender;     // type URI, "" if not set
  std::string birth;      // the birth date as writte
  std::optional<long long> birthSort;
};

struct CustomType {
  std::string category;
  std::string value;
};

struct PeopleGroup {
  long long id = 0; // 0 = not save yet
  std::string name;
  std::string color; // "#RRGGBB" or ""
  std::string description;
  std::string founderKey; // person row key or ""
};

class Database {
public:
  explicit Database(const std::string &path);
  explicit Database(const std::string &path, const MigrationPlan &plan);
  ~Database();

  // Non-copyable: this class owns a raw sqlite3* handle.
  Database(const Database &) = delete;
  Database &operator=(const Database &) = delete;

  // Movable: ownership of the impl can transfer safely.
  Database(Database &&) noexcept;
  Database &operator=(Database &&) noexcept;

  // Writes a consistent copy of this database to a NEW file; throws if the file
  // exists.
  void backupTo(const std::string &targetPath);

  void save(const gedcomx::Person &person, const std::string &sourceId);
  std::vector<gedcomx::Person> loadAll();
  std::optional<gedcomx::Person> loadPerson(const std::string &personKey);
  void linkPersons(const std::string &aggregateId,
                   const std::vector<PersonRef> &refs);
  std::vector<AggregatePerson> loadAggregatePersons();
  std::optional<std::string>
  getAggregateIdForPerson(const std::string &personKey);
  void mergeAggreates(const std::string &keepId, const std::string &absorbId);
  bool areSamePerson(const std::string &personKeyA,
                     const std::string &personKeyB);
  std::vector<std::string> getLinkedPersonKeys(const std::string &personKey);
  bool deletePerson(const std::string &personKey);

  void saveRelationshipRow(const gedcomx::Relationship &relationship,
                           const std::string &sourceId);
  std::vector<gedcomx::Relationship>
  loadRelationshipsForPerson(const std::string &personKey);
  std::vector<gedcomx::Relationship>
  loadChildLinks(const std::string &parentKey);
  void save(const gedcomx::Relationship &relationship,
            const std::string &sourceId);
  void saveAll(const std::vector<gedcomx::Relationship> &relationships,
               const std::string &sourceId);
  bool deleteRelationship(const std::string &relationshipKey);

  // Gives every ParentChild link with no child_order its position among that
  // parent's children, in the order the links were stored (for an imported
  // file, the file's order). A parent who already has any order set is left
  // alone. Returns how many links were changed.
  int fillMissingChildOrder();

  // Gives everyy dated row that has a formal date but no sort value the value
  // the date editor would give it (Gregorian, Julian and Hebrew). Rows that
  // already have a value, and dates that cannot be read, are left alone.
  // Returns how many dattes were changed.
  int fillMissingSortValues();

  void save(const gedcomx::SourceDescription &source);
  std::vector<gedcomx::SourceDescription> loadAllSourceDescriptions();

  void save(const gedcomx::Citation &citation); // upsert, notes replaced
  std::optional<gedcomx::Citation> loadCitation(const std::string &id);
  std::vector<gedcomx::Citation>
  loadCitationsForSource(const std::string &sourceId);
  std::vector<gedcomx::Citation> loadAllCitations();
  // Creates the source's bare citation if it doesn't exist yet; returns its id.
  // Safe to call repeatedly
  std::string ensureBareCitation(const std::string &sourceId);
  void importCitations(
      const gedcomx::Citation &citation); // like save(), but refuses to take
                                          // over another source's citation id

  void save(const gedcomx::Agent &agent);
  std::vector<gedcomx::Agent> loadAllAgents();

  void save(const gedcomx::Event &event, const std::string &sourceId);
  std::vector<gedcomx::Event> loadAllEvents();
  std::vector<gedcomx::Event> loadEventsForSource(const std::string &sourceId);
  std::vector<gedcomx::Event> loadEventsForPerson(
      const std::string &personRowKey); // events the person has a role in;
                                        // earliest first, undated last
  void deleteEvent(
      const std::string
          &eventRowKey); // its roles, notes and citations links go with it

  void save(const gedcomx::Document &document, const std::string &sourceId);
  std::vector<gedcomx::Document> loadAllDocuments();
  std::vector<gedcomx::Document>
  loadDocumentsForSource(const std::string &sourceId);

  void save(const gedcomx::PlaceDescription &place);
  std::vector<gedcomx::PlaceDescription> loadAllPlaces();

  std::vector<gedcomx::Event> events; // events owned by this source; ids and
                                      // role persons are local, prefix stripped

  std::vector<Reference> loadCitationReferences(const std::string &citationId);
  std::vector<Reference> loadSourceReferences(
      const std::string
          &sourceId); // every citation of the source, bare one included

  // Requests methods
  std::vector<gedcomx::Person>
  searchPersonsByName(const std::string &query,
                      const std::string &sourceIdFilter = "", int limit = 20);
  std::vector<PersonSummary>
  loadPersonSummaries(const std::string &sourceIdFilter = "");

  // Custom Types
  std::vector<CustomType> loadCustomTypes();
  void saveCustomType(const std::string &category,
                      const std::string &value); // ignore blanks and duplicates
  void deleteCustomType(const std::string &category, const std::string &value);

  long long savePeopleGroup(const PeopleGroup &group); // inserts when id is 0
  std::vector<PeopleGroup> loadPeopleGroups();
  void deletePeopleGroup(long long groupId);
  int changeCount() const;
  void addGroupMember(long long groupId, const std::string &personKey);
  void removeGroupMember(long long groupId, const std::string &personKey);
  std::vector<std::string> loadGroupMembers(long long groupId);
  std::vector<std::string> loadGroupPeople(long long groupId);

  // Exports
  SourceExport gatherSourceExport(const std::string &sourceId);

  void runInTransaction(const std::function<void()> &work);

private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace storage
