#include <doctest/doctest.h>

#include "storage/database.h"

TEST_CASE("Group names are unique, ignoring case") {
  storage::Database db(":memory:");
  db.savePeopleGroup({ 0, "Edomites" });
  CHECK_THROWS(db.savePeopleGroup({0, "EDOMITES"}));
}

TEST_CASE("Members go away with their group or their person") {
  storage::Database db(":memory:");
  gedcomx::SourceDescription source;
  source.id = "S1";
  db.save(source);
  gedcomx::Person person;
  person.id = "P1";
  db.save(person, "S1");

  const auto id = db.savePeopleGroup({ 0, "Kenites", "", "", "S1:P1" });
  db.addGroupMember(id, "S1:P1");
  CHECK_THROWS(db.addGroupMember(id, "S1:nobody"));

  db.deletePerson("S1:P1");
  CHECK(db.loadGroupMembers(id).empty());
  CHECK(db.loadPeopleGroups()[0].founderKey.empty());
}
