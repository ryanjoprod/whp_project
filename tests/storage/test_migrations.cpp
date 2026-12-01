#include <doctest/doctest.h>

#include <filesystem>
#include <functional>
#include <string>
#include <set>
#include <vector>

#include <sqlite3.h>

#include "storage/database.h"
#include "storage/migrations.h"
#include "storage/schema_version.h"
#include "test_helpers.h"

namespace {
	std::string tempPath(const std::string& name) {
		auto p = std::filesystem::temp_directory_path() / name;
		std::filesystem::remove(p);
		std::filesystem::remove(p.string() + ".v9.bak");
		return p.string();
	}

	int intQuery(const std::string& path, const std::string& sql) {
		sqlite3* raw = nullptr;
		REQUIRE(sqlite3_open(path.c_str(), &raw) == SQLITE_OK);
		sqlite3_stmt* s = nullptr;
		REQUIRE(sqlite3_prepare_v2(raw, sql.c_str(), -1, &s, nullptr) == SQLITE_OK);
		int v = -1;
		if (sqlite3_step(s) == SQLITE_ROW) v = sqlite3_column_int(s, 0);
		sqlite3_finalize(s);
		sqlite3_close(raw);
		return v;
	}

	int versionOf(const std::string& path) {
		return intQuery(path, "PRAGMA user_version;");
	}

	bool hasColumn(const std::string& path, const std::string& table, const std::string& column) {
		return intQuery(path, "SELECT COUNT(*) FROM pragma_table_info('" + table + "') WHERE name = '" + column + "';") > 0;
	}

	void makeV9Project(const std::string& path) {
		std::filesystem::copy_file(std::filesystem::path(WHP_TEST_FIXTURES) / "v9_family.db", path, std::filesystem::copy_options::overwrite_existing);
	}

	storage::MigrationPlan planTo(int target, int stepVersion, bool fkOff, std::function<void(const storage::SqlRunner&)> apply) {
		storage::MigrationPlan plan;
		plan.targetVersion = target;
		plan.steps.push_back({ stepVersion, fkOff, std::move(apply) });
		return plan;
	}

	std::string openError(const std::string& path, const storage::MigrationPlan& plan) {
		try {
			storage::Database ddb(path, plan);
		}
		catch (const std::exception& e) {
			return e.what();
		}
		return "";
	}

	auto addColumn = [](const storage::SqlRunner& sql) {
		sql("ALTER TABLE sources ADD COLUMN extra TEXT;");
	};

	std::string copyFixture(const std::string& fixture, const std::string& tempName) {
		const auto path = tempPath(tempName);
		std::filesystem::copy_file(std::filesystem::path(WHP_TEST_FIXTURES) / fixture, path, std::filesystem::copy_options::overwrite_existing);
		return path;
	}

	std::vector<std::string> textRows(const std::string& path, const std::string& sql) {
		sqlite3* raw = nullptr;
		REQUIRE(sqlite3_open(path.c_str(), &raw) == SQLITE_OK);
		sqlite3_stmt* s = nullptr;
		REQUIRE(sqlite3_prepare_v2(raw, sql.c_str(), -1, &s, nullptr) == SQLITE_OK);
		std::vector<std::string> rows;
		while (sqlite3_step(s) == SQLITE_ROW) {
			const unsigned char* text = sqlite3_column_text(s, 0);
			rows.push_back(text ? reinterpret_cast<const char*>(text) : "");
		}
		sqlite3_finalize(s);
		sqlite3_close(raw);
		return rows;
	}

	// One line per table, column, index and foreign key, so a difference between two databases shows what differs.
	std::set<std::string> schemaLines(const std::string& path) {
		std::set<std::string> lines;
		const char* queries[] = {
			"SELECT 'table ' || name FROM sqlite_master WHERE type = 'table' AND name NOT LIKE 'sqlite_%';",
			"SELECT 'column ' || m.name || '.' || c.cid || ' ' || c.name || ' ' || c.type || ' notnull=' || c.[notnull] "
			"|| ' default=' || COALESCE(c.dflt_value, '') || ' pk=' || c.pk "
			"FROM sqlite_master m JOIN pragma_table_info(m.name) c WHERE m.type = 'table' AND m.name NOT LIKE 'sqlite_%';",
			"SELECT 'index ' || name || ' on ' || tbl_name FROM sqlite_master WHERE type = 'index';",
			"SELECT 'fk ' || m.name || '.' || f.[from] || ' -> ' || f.[table] || '.' || COALESCE(f.[to], '') || ' delete=' || f.on_delete "
			"FROM sqlite_master m JOIN pragma_foreign_key_list(m.name) f WHERE m.type = 'table' AND m.name NOT LIKE 'sqlite_%';"
		};
		for (const char* q : queries)
			for (const auto& row : textRows(path, q))
				lines.insert(row);
		return lines;
	}

	std::string onlyIn(const std::set<std::string>& a, const std::set<std::string>& b) {
		std::string out;
		for (const auto& line : a)
			if (!b.count(line)) out += line + "\n";
		return out;
	}
}

TEST_CASE("An older project is upgraded and keeps its data") {
	const auto path = tempPath("whp_mig_upgrade.db");
	makeV9Project(path);

	{
		storage::Database db(path, planTo(10, 10, false, addColumn));
		CHECK(db.loadAllSourceDescriptions().size() == 1);
	}
	CHECK(versionOf(path) == 10);
	CHECK(hasColumn(path, "sources", "extra"));
}

TEST_CASE("An upgrade leaves a backup of the project as it was") {
	const auto path = tempPath("whp_mig_backup.db");
	makeV9Project(path);
	{
		storage::Database db(path, planTo(10, 10, false, addColumn));
	}

	const std::string backup = path + ".v9.bak";
	REQUIRE(std::filesystem::exists(backup));
	CHECK(versionOf(backup) == 9);
	CHECK_FALSE(hasColumn(backup, "sources", "extra"));
	CHECK(intQuery(backup, "SELECT COUNT(*) FROM sources;") == 1);
}

TEST_CASE("A step that fails is rolled back completely") {
	const auto path = tempPath("whp_mig_fail.db");
	makeV9Project(path);

	auto plan = planTo(10, 10, false, [](const storage::SqlRunner& sql) {
		sql("ALTER TABLE sources ADD COLUMN extra TEXT;");
		sql("THIS IS NOT SQL;");
	});
	const std::string error = openError(path, plan);

	CHECK(error.find("Upgrade to database v10 failed") != std::string::npos);
	CHECK(versionOf(path) == 9);
	CHECK_FALSE(hasColumn(path, "sources", "extra"));
	CHECK(std::filesystem::exists(path + ".v9.bak"));
}

TEST_CASE("A missingstep is refused before anything is touched") {
	const auto path = tempPath("whp_mig_gap.db");
	makeV9Project(path);

	const std::string error = openError(path, planTo(11, 10, false, addColumn));  // no step to 11

	CHECK(error.find("No upgrade path") != std::string::npos);
	CHECK(versionOf(path) == 9);
	CHECK_FALSE(std::filesystem::exists(path + ".v9.bak"));
}

TEST_CASE("A table-rebuild step that breaks a foreign key is refused") {
	const auto path = tempPath("whp_mig_fk.db");
	makeV9Project(path);

	auto plan = planTo(10, 10, true, [](const storage::SqlRunner& sql) {
		sql("INSERT INTO person_links (person_id, aggregate_id) VALUES ('NOPE:P1', 'AGG1');");
	});
	const std::string error = openError(path, plan);

	CHECK(error.find("foreign key") != std::string::npos);
	CHECK(versionOf(path) == 9);
	CHECK(intQuery(path, "SELECT COUNT(*) FROM person_links;") == 0);
}

TEST_CASE("Foreign keys are switched back on after a rebuild step") {
	const auto path = tempPath("whp_mig_fkon.db");
	makeV9Project(path);

	storage::Database db(path, planTo(10, 10, true, addColumn));
	gedcomx::Person p;
	p.id = "P1";
	CHECK_THROWS(db.save(p, "S_MISSING"));  // would succeed if foreign keys were still off
}

TEST_CASE("Opening a project that is already current makes no backup") {
	const auto path = tempPath("whp_mig_current.db");
	// makeV9Project(path);
	{
		storage::Database db(path);	 // a new project is already at the current version
	}

	CHECK_FALSE(std::filesystem::exists(path + ".v9.bak"));
	CHECK(versionOf(path) == storage::kSchemaVersion);
}

TEST_CASE("Upgrading a v9 project gives exactly the layout of a new project") {
	for (const char* fixture : { "v9_family.db", "v9_rich.db" }) {
		CAPTURE(fixture);
		const auto fresh = tempPath("whp_equiv_fresh.db");
		{
			storage::Database db(fresh);
		}
		const auto upgraded = copyFixture(fixture, "whp_equiv_upgraded.db");
		{
			storage::Database db(upgraded);
		}

		CHECK(versionOf(upgraded) == storage::kSchemaVersion);
		const auto a = schemaLines(fresh);
		const auto b = schemaLines(upgraded);
		CHECK(onlyIn(a, b) == "");  // in a new project, missing after the upgrade
		CHECK(onlyIn(b, a) == "");  // after the upgrade only
	}
}

TEST_CASE("Upgrading a v9 project keeps every row and adds empty tables") {
	const char* tables[] = { "sources", "persons", "relationships", "relationship_facts", "person_facts",
		"names", "citations", "events", "event_roles", "places", "person_links" };

	for (const char* fixture : { "v9_family.db", "v9_rich.db" }) {
		CAPTURE(fixture);
		const auto path = copyFixture(fixture, "whp_keep.db");

		std::vector<int> before;
		for (const char* t : tables)
			before.push_back(intQuery(path, std::string("SELECT COUNT(*) FROM ") + t + ";"));
		{
			storage::Database db(path);
		}

		for (size_t i = 0; i < before.size(); ++i) {
			CAPTURE(tables[i]);
			CHECK(intQuery(path, std::string("SELECT COUNT(*) FROM ") + tables[i] + ";") == before[i]);
		}
		CHECK(intQuery(path, "SELECT COUNT(*) FROM relationships WHERE child_order IS NOT NULL;") == 0);
		CHECK(intQuery(path, "SELECT COUNT(*) FROM custom_types;") == 0);
		CHECK(intQuery(path, "SELECT COUNT(*) FROM people_groups;") == 0);
		CHECK(intQuery(path, "SELECT COUNT(*) FROM people_group_members;") == 0);
		CHECK(intQuery(path, "SELECT COUNT(*) FROM pragma_foreign_key_check;") == 0);
		CHECK(versionOf(path + ".v9.bak") == 9);
	}
}

TEST_CASE("An upgraded project loads its children with no order set") {
	const auto path = copyFixture("v9_rich.db", "whp_children.db");
	storage::Database db(path);

	auto links = db.loadChildLinks("S1:P1");  // Edmund: Thomas, Rose, Agnes, Walter, in relationship-key order
	REQUIRE(links.size() == 4);
	const std::vector<std::string> expected = { "S1:P3", "S1:P6", "S1:P4", "S1:P5" };
	std::vector<std::string> actual;
	for (const auto& link : links) {
		actual.push_back(link.person2Id);
		CHECK_FALSE(link.childOrder.has_value());
	}
	CHECK(actual == expected);
}