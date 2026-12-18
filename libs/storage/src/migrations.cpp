#include "storage/migrations.h"
#include "storage/schema_version.h"

namespace storage {
	MigrationPlan defaultMigrationPlan() {
		MigrationPlan plan;
		plan.targetVersion = kSchemaVersion;

		// v10: sibling order, custom types, people groups. All additive, so no foreign-key switch-off.
		// Keep these statements in steps with kSchemaSql: the equivalence test fails if they drift.
		plan.steps.push_back({ 10, false, [](const SqlRunner& sql) {
			sql("ALTER TABLE relationships ADD COLUMN child_order INTEGER;");
			sql(R"(CREATE TABLE custom_types (
				id INTEGER PRIMARY KEY AUTOINCREMENT,
				category TEXT NOT NULL,
				value TEXT NOT NULL,
				UNIQUE (category, value)		
			);)");
			sql(R"(CREATE TABLE people_groups (
				id INTEGER PRIMARY KEY AUTOINCREMENT,
				name TEXT NOT NULL COLLATE NOCASE UNIQUE,
				color TEXT,
				description TEXT,
				founder_person_id TEXT,
				FOREIGN KEY	(founder_person_id) REFERENCES persons(row_key) ON DELETE SET NULL
			);)");
			sql(R"(CREATE TABLE people_group_members (
				group_id INTEGER NOT NULL,
				person_id TEXT NOT NULL,
				PRIMARY KEY (group_id, person_id),
				FOREIGN KEY (group_id) REFERENCES people_groups(id) ON DELETE CASCADE,
				FOREIGN KEY (person_id) REFERENCES persons(row_key) ON DELETE CASCADE
			);)");
			sql("CREATE INDEX idx_people_group_members_person_id ON people_group_members(person_id);");
		} });

		// v11: relationship attributes
		plan.steps.push_back({ 11, false, [](const SqlRunner& sql) {
			sql(R"(CREATE TABLE relationship_attributes (
				row_key TEXT PRIMARY KEY,
				relationship_id TEXT NOT NULL,
				type TEXT,
				value TEXT,
				FOREIGN KEY (relationship_id) REFERENCES relationships(row_key) ON DELETE CASCADE
			);)");
			sql("CREATE INDEX idx_relationship_attributes_relationship_id ON relationship_attributes(relationship_id);");
		} });

		return plan;
	}
}