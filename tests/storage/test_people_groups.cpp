#include <doctest/doctest.h>

#include "gedcomx/parent_child.h"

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

TEST_CASE("A group holds the founder's descendants, but not adopted ones") {
  storage::Database db(":memory:");
  gedcomx::SourceDescription source;
  source.id = "S1";
  db.save(source);
  for (const char* id : { "P1", "P2", "P3" }) {
    gedcomx::Person person;
    person.id = id;
    db.save(person, "S1");
  }
  gedcomx::Relationship born;
  born.id = "R1";
  born.type = gedcomx::kParentChildType;
  born.person1Id = "P1";
  born.person2Id = "P2";
  db.save(born, "S1");

  gedcomx::Relationship adopted = born;
  adopted.id = "R2";
  adopted.person2Id = "P3";
  gedcomx::Fact fact;
  fact.type = gedcomx::kAdoptiveParent;
  adopted.facts.push_back(fact);
  db.save(adopted, "S1");

  const auto id = db.savePeopleGroup({0, "Moabites", "", "", "S1:P1" });
  CHECK(db.loadGroupPeople(id) == std::vector<std::string>{ "S1:P1", "S1:P2" });
}
