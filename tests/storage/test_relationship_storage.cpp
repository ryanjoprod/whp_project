#include <doctest/doctest.h>

#include <stdexcept>
#include <optional>
#include <string>
#include <vector>
#include <filesystem>
#include <sqlite3.h>

#include "test_helpers.h"
#include "storage/database.h"
#include "gedcomx/relationship.h"

namespace {
	// Saves persons "P1"..."Pn" in souce S1, and returns nothing: the tests below only need the rows to exist.
	void savePeople(storage::Database& db, std::initializer_list<const char*> ids) {
		for (const char* id : ids) {
			gedcomx::Person p;
			p.id = id;
			db.save(p, "S1");
		}
	}

	gedcomx::Relationship parentChild(const std::string& id, const std::string& parent, const std::string& child, std::optional<int> order) {
		gedcomx::Relationship r;
		r.id = id;
		r.type = "http://gedcomx.org/ParentChild";
		r.person1Id = parent;
		r.person2Id = child;
		r.childOrder = order;
		return r;
	}

	std::vector<std::string> childIds(storage::Database& db, const std::string& parentKey) {
		std::vector<std::string> ids;
		for (const auto& link : db.loadChildLinks(parentKey))
			ids.push_back(link.person2Id);
		return ids;
	}
}

TEST_CASE("Relationship round-trip through storage correctly") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");
	
	gedcomx::Person person1;
	person1.id = "P1";
	person1.conclusion.confidence = "http://gedcomx.org/High";
	person1.conclusion.lang = "en";
	person1.conclusion.notes.push_back({ "en", "", "Test note 1" });

	gedcomx::Name name1;
	gedcomx::NameForm form1;
	form1.fullText = "Adam";
	form1.parts.push_back({ "Adam", "http://gedcomx.org/Given" });
	name1.nameForms.push_back(form1);
	person1.names.push_back(name1);

	db.save(person1, "S1");

	gedcomx::Person person2;
	person2.id = "P2";
	person2.conclusion.confidence = "http://gedcomx.org/Medium";
	person2.conclusion.lang = "en";
	person2.conclusion.notes.push_back({ "en", "", "Test note 2" });

	gedcomx::Name name2;
	gedcomx::NameForm form2;
	form2.fullText = "Eve";
	form2.parts.push_back({ "Eve", "http://gedcomx.org/Given" });
	name2.nameForms.push_back(form2);
	person2.names.push_back(name2);

	db.save(person2, "S1");

	gedcomx::Relationship rel;
	rel.id = "R1";
	rel.type = "http://gedcomx.org/Couple";
	rel.person1Id = "P1";
	rel.person2Id = "P2";

	gedcomx::Fact fact;
	fact.id = "F1";
	fact.type = "http://gedcomx.org/Marriage";
	rel.facts.push_back(fact);

	// save() takes local ids and prefixes the source; load returns row keys.
	db.save(rel, "S1");

	auto loaded = db.loadPerson("S1:P1");
	REQUIRE(loaded.has_value());

	CHECK(loaded->id == "S1:P1");
	CHECK(loaded->primaryFullText() == "Adam");

	auto loadedRels = db.loadRelationshipsForPerson("S1:P1");
	REQUIRE(loadedRels.size() == 1);
	CHECK(loadedRels[0].type == "http://gedcomx.org/Couple");
	CHECK(loadedRels[0].person1Id == "S1:P1");
	CHECK(loadedRels[0].person2Id == "S1:P2");
	CHECK(loadedRels[0].facts[0].type == "http://gedcomx.org/Marriage");
}

TEST_CASE("Relationship sources round-trip through storage correctly") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");
	testutil::saveSourceWithCitation(db, "SD1");

	gedcomx::Person person1;
	person1.id = "P1";
	person1.conclusion.confidence = "http://gedcomx.org/High";
	person1.conclusion.lang = "en";
	person1.conclusion.notes.push_back({ "en", "", "Test note 1" });

	db.save(person1, "S1");

	gedcomx::Person person2;
	person2.id = "P2";
	person2.conclusion.confidence = "http://gedcomx.org/Given";
	person2.conclusion.lang = "en";
	person2.conclusion.notes.push_back({ "en", "", "Test note 2" });

	db.save(person2, "S1");

	gedcomx::Relationship rel;
	rel.id = "R1";
	rel.type = "http://gedcomx.org/Couple";
	rel.person1Id = "P1";
	rel.person2Id = "P2";
	rel.conclusion.confidence = "http://gedcomx.org/High";

	gedcomx::Fact fact;
	fact.id = "F1";
	fact.type = "http://gedcomx.org/Marriage";
	rel.facts.push_back(fact);

	gedcomx::SourceReference srcRef;
	srcRef.citationId = gedcomx::bareCitationId("SD1");
	rel.conclusion.sources.push_back(srcRef);

	db.save(rel, "S1");

	auto loaded = db.loadPerson("S1:P1");
	REQUIRE(loaded.has_value());

	CHECK(loaded->id == "S1:P1");

	auto loadedRels = db.loadRelationshipsForPerson("S1:P1");
	REQUIRE(loadedRels.size() == 1);
	CHECK(loadedRels[0].type == "http://gedcomx.org/Couple");
	CHECK(loadedRels[0].sourceId == "S1");
	CHECK(loadedRels[0].person1Id == "S1:P1");
	CHECK(loadedRels[0].person2Id == "S1:P2");
	CHECK(loadedRels[0].facts[0].type == "http://gedcomx.org/Marriage");
	CHECK(loadedRels[0].conclusion.sources[0].citationId == gedcomx::bareCitationId("SD1"));
}

TEST_CASE("Family relationship saveAll() correctly saves all relationships") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");

	std::vector<gedcomx::Relationship> batch;

	gedcomx::Person p1;
	p1.id = "P1";
	p1.names.push_back({});
	p1.names[0].nameForms.push_back({ "Adam", {} });
	db.save(p1, "S1");

	gedcomx::Person p2;
	p2.id = "P2";
	p2.names.push_back({});
	p2.names[0].nameForms.push_back({ "Eve", {} });
	db.save(p2, "S1");

	gedcomx::Person p3;
	p3.id = "P3";
	p3.names.push_back({});
	p3.names[0].nameForms.push_back({ "Seth", {} });
	db.save(p3, "S1");

	gedcomx::Relationship r1;
	r1.id = "R1";
	r1.type = "http://gedcomx.org/Couple";
	r1.person1Id = "P1";
	r1.person2Id = "P2";
	batch.push_back(r1);

	gedcomx::Relationship r2;
	r2.id = "R2";
	r2.type = "http://gedcomx.org/ParentChild";
	r2.person1Id = "P1";
	r2.person2Id = "P3";
	batch.push_back(r2);

	gedcomx::Relationship r3;
	r3.id = "R3";
	r3.type = "http://gedcomx.org/ParentChild";
	r3.person1Id = "P2";
	r3.person2Id = "P3";
	batch.push_back(r3);

	db.saveAll(batch, "S1");

	auto loaded = db.loadPerson("S1:P1");
	REQUIRE(loaded.has_value());

	CHECK(loaded->id == "S1:P1");

	auto loadedRels = db.loadRelationshipsForPerson(loaded->id);
	REQUIRE(loadedRels.size() == 2);
	CHECK(loadedRels[0].type == "http://gedcomx.org/Couple");
	CHECK(loadedRels[0].person1Id == "S1:P1");
	CHECK(loadedRels[0].person2Id == "S1:P2");
	CHECK(loadedRels[1].type == "http://gedcomx.org/ParentChild");
	CHECK(loadedRels[1].person1Id == "S1:P1");
	CHECK(loadedRels[1].person2Id == "S1:P3");

	auto p3Rels = db.loadRelationshipsForPerson("S1:P3");
	REQUIRE(p3Rels.size() == 2);			// R2 and R3: proves the whole batch was written
	CHECK(p3Rels[0].person1Id == "S1:P1");	// ordered by row_key: R2, then R3
	CHECK(p3Rels[1].person1Id == "S1:P2");
}

TEST_CASE("Round-trip edits don't contain stale facts") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");

	gedcomx::Person p1;
	p1.id = "P1";
	gedcomx::Person p2;
	p2.id = "P2";
	db.save(p1, "S1");
	db.save(p2, "S1");

	gedcomx::Relationship rel;
	rel.id = "R1";
	rel.type = "http://gedcomx.org/Couple";
	rel.person1Id = p1.id;  // local ids go in; row keys come out
	rel.person2Id = p2.id;

	gedcomx::Fact marriage;
	marriage.id = "F1";
	marriage.type = "http://gedcomx.org/Marriage";
	gedcomx::Fact divorce;
	divorce.id = "F2";
	divorce.type = "http://gedcomx.org/Divorce";
	rel.facts = { marriage, divorce };
	db.save(rel, "S1");

	auto before = db.loadRelationshipsForPerson("S1:P1");
	REQUIRE(before.size() == 1);
	REQUIRE(before[0].facts.size() == 2);  // proves the setup

	rel.facts.pop_back();  // simulate removing an event in the editor
	db.save(rel, "S1");

	auto after = db.loadRelationshipsForPerson("S1:P1");
	REQUIRE(after.size() == 1);  // still one relationship, not a duplicate
	REQUIRE(after[0].facts.size() == 1);  // the removed event stays removed
	CHECK(after[0].facts[0].type == "http://gedcomx.org/Marriage");
}

TEST_CASE("Resaving a relationship replaces its citations") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");
	testutil::saveSourceWithCitation(db, "SD1");
	testutil::saveSourceWithCitation(db, "SD2");

	gedcomx::Person p1;
	p1.id = "P1";
	gedcomx::Person p2;
	p2.id = "P2";
	db.save(p1, "S1");
	db.save(p2, "S1");

	gedcomx::Relationship rel;
	rel.id = "R1";
	rel.type = "http://gedcomx.org/Couple";
	rel.person1Id = "P1";
	rel.person2Id = "P2";
	rel.conclusion.sources = { { gedcomx::bareCitationId("SD1") },{ gedcomx::bareCitationId("SD2") } };
	db.save(rel, "S1");

	REQUIRE(db.loadRelationshipsForPerson("S1:P1")[0].conclusion.sources.size() == 2);

	rel.conclusion.sources.pop_back();  // user removes a citation in the editor
	db.save(rel, "S1");

	auto after = db.loadRelationshipsForPerson("S1:P1");
	REQUIRE(after.size() == 1);
	REQUIRE(after[0].conclusion.sources.size() == 1);
	CHECK(after[0].conclusion.sources[0].citationId == gedcomx::bareCitationId("SD1"));
}

TEST_CASE("saveAll rolls back the whole batch when one relationship is invalid") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");

	gedcomx::Person p1;
	p1.id = "P1";
	gedcomx::Person p2;
	p2.id = "P2";
	db.save(p1, "S1");
	db.save(p2, "S1");

	gedcomx::Relationship good;
	good.id = "R1";
	good.type = "http://gedcomx.org/Couple";
	good.person1Id = "P1";
	good.person2Id = "P2";

	gedcomx::Relationship bad;
	bad.id = "R2";
	bad.type = "http://gedcomx.org/Couple";
	bad.person1Id = "P1";
	bad.person2Id = "P99";  // no such person

	CHECK_THROWS_AS(db.saveAll({ good, bad }, "S1"), std::runtime_error);
	CHECK(db.loadRelationshipsForPerson("S1:P1").empty());	// 'good' was rolled back, too
}

TEST_CASE("Deleting a relationship leaves both people") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");

	gedcomx::Person p1;
	p1.id = "P1";
	db.save(p1, "S1");
	gedcomx::Person p2;
	p2.id = "P2";
	db.save(p2, "S1");

	gedcomx::Relationship rel;
	rel.id = "R1";
	rel.type = "http://gedcomx.org/Couple";
	rel.person1Id = "P1";
	rel.person2Id = "P2";
	db.save(rel, "S1");

	CHECK(db.deleteRelationship("S1:R1"));
	CHECK(db.loadPerson("S1:P1").has_value());
	CHECK(db.loadPerson("S1:P2").has_value());
	CHECK(db.loadRelationshipsForPerson("S1:P1").empty());
	CHECK_FALSE(db.deleteRelationship("S1:R1"));  // already gone;
	CHECK_FALSE(db.deletePerson("S1:NOBODY"));
}

TEST_CASE("Re-saving a person keeps their relationships") {
	// Guards the upsert change: INSERT OR REPLACE would have cascaded and deleted these.
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");

	gedcomx::Person p1;
	p1.id = "P1";
	db.save(p1, "S1");
	gedcomx::Person p2;
	p2.id = "P2";
	db.save(p2, "S1");

	gedcomx::Relationship rel;
	rel.id = "R1";
	rel.type = "http://gedcomx.org/Couple";
	rel.person1Id = "P1";
	rel.person2Id = "P2";
	db.save(rel, "S1");

	p1.gender = gedcomx::Gender{ "http://gedcomx.org/Male" };  // an "edit"
	db.save(p1, "S1");

	CHECK(db.loadRelationshipsForPerson("S1:P1").size() == 1);
	CHECK(db.loadPerson("S1:P1")->gender.has_value());
}

TEST_CASE("loadChildLinks returns only ParentChild links where the person is the parent") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");

	for (const char* id : { "P1", "P2", "P3", "P4" }) {
		gedcomx::Person p;
		p.id = id;
		db.save(p, "S1");
	}

	gedcomx::Relationship couple;
	couple.id = "R1";
	couple.type = "http://gedcomx.org/Couple";
	couple.person1Id = "P1";
	couple.person2Id = "P2";

	gedcomx::Relationship toP3;  // P1 is a biological parent of P3
	toP3.id = "R2";
	toP3.type = "http://gedcomx.org/ParentChild";
	toP3.person1Id = "P1";
	toP3.person2Id = "P3";
	gedcomx::Fact bio;
	bio.id = "F1";
	bio.type = "http://gedcomx.org/BiologicalParent";
	toP3.facts.push_back(bio);

	gedcomx::Relationship toP4;	 // P1 -> P4, parentage unspecified
	toP4.id = "R3";
	toP4.type = "http://gedcomx.org/ParentChild";
	toP4.person1Id = "P1";
	toP4.person2Id = "P4";

	gedcomx::Relationship p2Top3;  // the other parent of P3
	p2Top3.id = "R4";
	p2Top3.type = "http://gedcomx.org/ParentChild";
	p2Top3.person1Id = "P2";
	p2Top3.person2Id = "P3";

	db.saveAll({ couple, toP3, toP4, p2Top3 }, "S1");

	auto links = db.loadChildLinks("S1:P1");
	REQUIRE(links.size() == 2);  // the couple is excluded
	CHECK(links[0].person2Id == "S1:P3");
	CHECK(links[1].person2Id == "S1:P4");
	REQUIRE(links[0].facts.size() == 1);
	CHECK(links[0].facts[0].type == "http://gedcomx.org/BiologicalParent");
	CHECK(links[1].facts.empty());  // unspecified stays unspecified

	CHECK(db.loadChildLinks("S1:P2").size() == 1);  // the other parent sees only their own link
	CHECK(db.loadChildLinks("S1:P3").empty());  // a child is not a parent
}

TEST_CASE("A bad child link rolls back the couple saved in the same transaction") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");

	gedcomx::Person p1;
	p1.id = "P1";
	db.save(p1, "S1");
	gedcomx::Person p2;
	p2.id = "P2";
	db.save(p2, "S1");

	gedcomx::Relationship couple;
	couple.id = "R1";
	couple.type = "http://gedcomx.org/Couple";
	couple.person1Id = "P1";
	couple.person2Id = "P2";

	gedcomx::Relationship link;
	link.id = "R2";
	link.type = "http://gedcomx.org/ParentChild";
	link.person1Id = "P1";
	link.person2Id = "NOBODY";  // child doesn't exist

	CHECK_THROWS_AS(db.runInTransaction([&] {
		db.save(couple, "S1");
		db.saveAll({ link }, "S1");
	}), std::runtime_error);

	CHECK(db.loadRelationshipsForPerson("S1:P1").empty());  // the couple went with it
}

TEST_CASE("A relationship without a type is rejected") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");

	gedcomx::Person p1;
	p1.id = "P1";
	db.save(p1, "S1");
	gedcomx::Person p2;
	p2.id = "P2";
	db.save(p2, "S1");

	gedcomx::Relationship rel;
	rel.id = "R1";
	rel.person1Id = "P1";
	rel.person2Id = "P2";  // type left empty

	CHECK_THROWS_AS(db.save(rel, "S1"), std::runtime_error);
}

TEST_CASE("A new child is not created if the family save fails") {
	storage::Database db(":memory:");

	testutil::saveSource(db, "S1");

	gedcomx::Person p1;
	p1.id = "P1";
	db.save(p1, "S1");
	gedcomx::Person p2;
	p2.id = "P2";
	db.save(p2, "S1");

	gedcomx::Person child;
	child.id = "P3";

	gedcomx::Relationship couple;
	couple.id = "R1";
	couple.type = "http://gedcomx.org/Couple";
	couple.person1Id = "P1";
	couple.person2Id = "P2";

	gedcomx::Relationship badLink;  // points at someone who doesn't exist
	badLink.id = "R2";
	badLink.type = "http://gedcomx.org/ParentChild";
	badLink.person1Id = "P1";
	badLink.person2Id = "NOBODY";

	CHECK_THROWS_AS(db.runInTransaction([&] {
		db.save(child, "S1");
		db.save(couple, "S1");
		db.saveAll({ badLink }, "S1");
	}), std::runtime_error);

	CHECK_FALSE(db.loadPerson("S1:P3").has_value());  // the child went with it
	CHECK(db.loadRelationshipsForPerson("S1:P1").empty());
}

TEST_CASE("A realtionship fact's calendar, quality and sort value round-trip") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");

	gedcomx::Person p1;
	p1.id = "P1";
	gedcomx::Person p2;
	p2.id = "P2";
	db.save(p1, "S1");
	db.save(p2, "S1");

	gedcomx::Relationship rel;
	rel.id = "R1";
	rel.type = "http://gedcomx.org/Couple";
	rel.person1Id = "P1";
	rel.person2Id = "P2";

	gedcomx::Fact marriage;
	marriage.id = "F1";
	marriage.type = "http://gedcomx.org/Marriage";
	marriage.place.original = "Jerusalem";
	marriage.date = testutil::makeHebrewDate();
	rel.facts.push_back(marriage);
	db.save(rel, "S1");
	
	auto loaded = db.loadRelationshipsForPerson("S1:P1");
	REQUIRE(loaded.size() == 1);
	REQUIRE(loaded[0].facts.size() == 1);
	testutil::checkHebrewDate(loaded[0].facts[0].date);
	CHECK(loaded[0].facts[0].place.original == "Jerusalem");
}

TEST_CASE("A child order is stored and loaded back") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePeople(db, { "P1", "P2", "P3" });
	db.save(parentChild("R1", "P1", "P2", 4), "S1");
	db.save(parentChild("R2", "P1", "P3", std::nullopt), "S1");

	auto links = db.loadChildLinks("S1:P1");
	REQUIRE(links.size() == 2);
	REQUIRE(links[0].childOrder.has_value());
	CHECK(*links[0].childOrder == 4);
	CHECK_FALSE(links[1].childOrder.has_value());

	auto forPerson = db.loadRelationshipsForPerson("S1:P2");
	REQUIRE(forPerson.size() == 1);
	REQUIRE(forPerson[0].childOrder.has_value());
	CHECK(*forPerson[0].childOrder == 4);
}

TEST_CASE("Children come back in child order, unset ones last in key order") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePeople(db, { "P1", "A", "B", "C", "D" });
	db.save(parentChild("R1", "P1", "A", 3), "S1");
	db.save(parentChild("R2", "P1", "B", 1), "S1");
	db.save(parentChild("R3", "P1", "C", std::nullopt), "S1");
	db.save(parentChild("R4", "P1", "D", 2), "S1");

	const std::vector<std::string> expected = { "S1:B", "S1:D", "S1:A", "S1:C" };
	CHECK(childIds(db, "S1:P1") == expected);
}

TEST_CASE("Saving a link without an order keeps the stored one; a new number replaces it") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePeople(db, { "P1", "P2" });
	db.save(parentChild("R1", "P1", "P2", 2), "S1");

	db.save(parentChild("R1", "P1", "P2", std::nullopt), "S1");  // like a re-import: the file know no order
	auto kept = db.loadChildLinks("S1:P1");
	REQUIRE(kept.size() == 1);
	REQUIRE(kept[0].childOrder.has_value());
	CHECK(*kept[0].childOrder == 2);

	db.save(parentChild("R1", "P1", "P2", 7), "S1");
	auto replaced = db.loadChildLinks("S1:P1");
	REQUIRE(replaced.size() == 1);
	REQUIRE(replaced[0].childOrder.has_value());
	CHECK(*replaced[0].childOrder == 7);
}

TEST_CASE("fillMissingChildOrder numbers children in the order they were stored") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePeople(db, { "P1", "K1", "K2", "K3" });
	db.save(parentChild("r3", "P1", "K3", std::nullopt), "S1");
	db.save(parentChild("r2", "P1", "K1", std::nullopt), "S1");
	db.save(parentChild("r1", "P1", "K2", std::nullopt), "S1");

	CHECK(db.fillMissingChildOrder() == 3);

	const std::vector<std::string> expected = { "S1:K3", "S1:K1", "S1:K2" };
	CHECK(childIds(db, "S1:P1") == expected);
	const auto links = db.loadChildLinks("S1:P1");
	CHECK(*links[0].childOrder == 1);
	CHECK(*links[1].childOrder == 2);
	CHECK(*links[2].childOrder == 3);
}

TEST_CASE("fillMissingChildOrder leaves a parent who already has an order alone") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePeople(db, { "P1", "K1", "K2" });
	db.save(parentChild("r1", "P1", "K1", 2), "S1");
	db.save(parentChild("r2", "P1", "K2", std::nullopt), "S1");

	CHECK(db.fillMissingChildOrder() == 0);

	const auto links = db.loadChildLinks("S1:P1");
	CHECK(*links[0].childOrder == 2);
	CHECK_FALSE(links[1].childOrder.has_value());
}

TEST_CASE("fillMissingChildOrder numbers each parent's children separately") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePeople(db, { "P1", "P2", "K1", "K2", "K3" });
	db.save(parentChild("r1", "P1", "K1", std::nullopt), "S1");
	db.save(parentChild("r2", "P1", "K2", std::nullopt), "S1");
	db.save(parentChild("r3", "P2", "K2", std::nullopt), "S1");
	db.save(parentChild("r4", "P2", "K3", std::nullopt), "S1");

	CHECK(db.fillMissingChildOrder() == 4);

	const auto fromP1 = db.loadChildLinks("S1:P1");
	const auto fromP2 = db.loadChildLinks("S1:P2");
	CHECK(*fromP1[1].childOrder == 2);  // K2 is P1's second child...
	CHECK(*fromP2[0].childOrder == 1);  // ...and P2's first
}

TEST_CASE("fillMissingChildOrder is safe to run twice and ignores couples") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePeople(db, { "P1", "P2", "K1" });
	gedcomx::Relationship couple;
	couple.id = "c1";
	couple.type = "http://gedcomx.org/Couple";
	couple.person1Id = "P1";
	couple.person2Id = "P2";
	db.save(couple, "S1");
	db.save(parentChild("r1", "P1", "K1", std::nullopt), "S1");

	CHECK(db.fillMissingChildOrder() == 1);
	CHECK(db.fillMissingChildOrder() == 0);

	for (const auto& rel : db.loadRelationshipsForPerson("S1:P2"))
		CHECK_FALSE(rel.childOrder.has_value());
}

TEST_CASE("A relationship's attributes round-trip through storage") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePeople(db, { "P1", "P2" });

	gedcomx::Relationship r;
	r.id = "R1";
	r.type = "http://gedcomx.org/Couple";
	r.person1Id = "P1";
	r.person2Id = "P2";
	r.attributes.push_back({ "AT_1", "Dowry", "Two oxen" });
	r.attributes.push_back({ "AT_2", "Witness", "Laban" });
	db.save(r, "S1");

	const auto loaded = db.loadRelationshipsForPerson("S1:P1");
	REQUIRE(loaded.size() == 1);
	REQUIRE(loaded[0].attributes.size() == 2);
	const std::string type0 = loaded[0].attributes[0].type;
	const std::string value1 = loaded[0].attributes[1].value;
	CHECK(type0 == "Dowry");
	CHECK(value1 == "Laban");
}

TEST_CASE("Resaving a relationship replaces its attributes") {
	storage::Database db(":memory:");
	testutil::saveSource(db, "S1");
	savePeople(db, { "P1", "P2" });

	gedcomx::Relationship r;
	r.id = "R1";
	r.type = "http://gedcomx.org/Couple";
	r.person1Id = "P1";
	r.person2Id = "P2";
	r.attributes.push_back({ "AT_1", "Dowry", "Two oxen" });
	r.attributes.push_back({ "AT_2", "Witness", "Laban" });
	db.save(r, "S1");

	r.attributes.clear();  // what the editor does when the user removes both and adds one
	r.attributes.push_back({ "AT_3", "Residence notes", "Haran" });
	db.save(r, "S1");

	const auto loaded = db.loadRelationshipsForPerson("S1:P1");
	REQUIRE(loaded.size() == 1);
	REQUIRE(loaded[0].attributes.size() == 1);  // not 3
	const std::string type0 = loaded[0].attributes[0].type;
	CHECK(type0 == "Residence notes");
}

TEST_CASE("Deleting a relationship removes its attributes") {
	const auto path = (std::filesystem::temp_directory_path() / "whp_rel_attrs.db").string();
	std::filesystem::remove(path);
	{
		storage::Database db(path);
		testutil::saveSource(db, "S1");
		savePeople(db, { "P1", "P2" });

		gedcomx::Relationship r;
		r.id = "R1";
		r.type = "http://gedcomx.org/Couple";
		r.person1Id = "P1";
		r.person2Id = "P2";
		r.attributes.push_back({ "AT_1", "Dowry", "Two oxen" });
		db.save(r, "S1");

		CHECK(db.deleteRelationship("S1:R1"));
	}

	sqlite3* raw = nullptr;
	REQUIRE(sqlite3_open(path.c_str(), &raw) == SQLITE_OK);
	sqlite3_stmt* stmt = nullptr;
	REQUIRE(sqlite3_prepare_v2(raw, "SELECT COUNT(*) FROM relationship_attributes;", -1, &stmt, nullptr) == SQLITE_OK);
	REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
	const int remaining = sqlite3_column_int(stmt, 0);
	sqlite3_finalize(stmt);
	sqlite3_close(raw);
	std::filesystem::remove(path);

	CHECK(remaining == 0);
}