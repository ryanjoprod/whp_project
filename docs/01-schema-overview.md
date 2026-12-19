# WHP Program - Database Schema Overview (v11)

Source of truth: `libs/storage/src/schema.h` (`kSchemaVersion = 11`, run through `exec(kSchemaSql)` in `database.cpp`).
`PRAGMA user_version` is set to `kSchemaVersion` when a database is created (table count == 0).
`PRAGMA foreign_keys = ON` is always set.

## Table groups (51 tables + indexes)

| Group | Tables |
|---|---|
| Sources | `sources`, `source_notes`, `source_attributes` |
| Citations | `citations`, `citation_notes`, `citation_attributes` |
| Persons | `persons`, `names`, `name_forms`, `name_parts`, `person_facts`, `person_fact_notes`, `person_fact_citations`, `person_fact_attributes`, `person_notes`, `person_citations`, `person_attributes`, `person_addresses`, `person_links` |
| Relationships | `relationships`, `relationship_facts`, `relationship_fact_notes`, `relationship_fact_citations`, `relationship_fact_attributes` (unused), `relationship_notes`, `relationship_citations`, `relationship_attributes` (v11) |
| Events | `events`, `event_roles`, `event_notes`, `event_citations`, `event_attributes`, `event_role_notes`, `event_role_citations`, `event_role_attributes` |
| Places | `places`, `place_names`, `place_jurisdictions`, `place_urls`, `place_notes`, `place_citations` |
| Agents | `agents`, `agent_names`, `agent_emails`, `agent_phones`, `agent_addresses` |
| Documents | `documents`, `document_notes` |
| Groups and custom types (v10) | `people_groups`, `people_group_members`, `custom_types` |

## Id schemes

- **Row keys (`sourceId:localId`)**: persons, relationships, events, documents, and their owned children. The table has `row_key` (PK), `local_id`, `source_id`. `save()` takes LOCAL ids plus the source id; loads return ROW KEYS in `id` and fill `sourceId`. Exports strip prefixes with `storage::stripRowKeyPrefix`.
- **Global ids**: sources, citations, places, agents. Places and agents imported from a file are remapped to `<sourceId>:<fileId>` so files cannot collide (see import/export doc); sources and citations keep their own ids. A citation id from a file (`C1`) is therefore global: a second file using the same id for a different source is refused on import (see the import/export doc).
- Events and documents are source-scoped (`source_id NOT NULL`, FK to `sources` RESTRICT). Event roles reference persons by row key and must be in the same source; a dangling role fails the import and rolls back.

## Foreign key policy

- Owned children: `ON DELETE CASCADE`.
- References to sources and citations: `ON DELETE RESTRICT` (cannot delete something still cited).
- `place_jurisdictions.parent_id` is RESTRICT and DEFERRABLE INITIALLY DEFERRED.
- `place_description_id` on facts and events is deliberately UNCONSTRAINED (no FK) so an import can resolve place ids after the fact; unresolved ids are cleared and the original text is kept.
- `person_links`: `person_id` is the PRIMARY KEY (a person belongs to at most one aggregate); `aggregate_id` is a plain column. Linking an already linked person MOVES them (`ON CONFLICT(person_id) DO UPDATE`). `mergeAggregates(keep, absorb)` folds a whole group into another.

## Sibling order (v10)

`relationships.child_order INTEGER` is the position of a child among its siblings on a ParentChild link (NULL = not set; it is always NULL on Couple links). It is the LAST column of `relationships`, because the v10 migration appends it with `ADD COLUMN` and the equivalence test compares column order.
- The Children tab numbers its list 1..n and every saved link of that list gets its number. A save with no order keeps the stored value (`COALESCE(excluded.child_order, relationships.child_order)`), so a re-import, which cannot carry an order, never wipes it.
- `loadChildLinks` returns `ORDER BY child_order IS NULL, child_order, row_key`: numbered children first, the rest in key order.
- A child's order is per link. The layout uses the smallest value over the child's parent links. Order edited from a couple's Children tab updates both parents' links; the single-parent popup updates only that parent's.
- The three relationship SELECTs and `loadRelationshipRow` share `kRelationshipColumns`; keep the column order in one place.
- Not exported: GEDCOM X has no sibling order.

## People groups and custom types (v10)

People groups are tables only: no code or UI yet (issue #29). Custom types are in use (issue #16, design decision 31).
- `people_groups(id, name UNIQUE NOCASE, color, description, founder_person_id)`: `founder_person_id` is `ON DELETE SET NULL`, so deleting the founder keeps the group.
- `people_group_members(group_id, person_id)`, primary key on both: `ON DELETE CASCADE` from the group and from `persons(row_key)`, so deleting a person removes their memberships. Index `idx_people_group_members_person_id`. In the Aggregate view a merged person belongs to the groups of any of their records (through `person_links`).
- `custom_types(id, category, value, UNIQUE(category, value))`: the saved words behind the type dropdowns. The `type` columns on rows stay free text, so a custom type needs no change to existing tables. Categories in use: `person_fact`, `relationship_fact`, `event`, `event_role`, `place`. A value is saved as typed (trimmed); removing one deletes only the dropdown entry, never the rows that use it.
- All three are project-local (like agents they are not scoped to a source) and are not part of a source export; File -> Back Up Project keeps them.

## Dates (inline on every dated row)

Columns: `date_original`, `date_formal`, `date_calendar`, `date_quality`, `date_sort INTEGER`.
- `""` in calendar/quality means Gregorian/none. `date_sort` NULL means unknown.
- **`date_sort` = Julian Day Number of the date's START**, NULL if unknown: month-only = 1st of the month, year-only = Jan 1, range/span = start, before/after/about = X. Quality does not change it.
- Gregorian JDN: `a=(14-m)/12; yy=y+4800-a; mm=m+12*a-3; JDN = d + (153*mm+2)/5 + 365*yy + yy/4 - yy/100 + yy/400 - 32045` (2000-01-01 = 2451545).
- Dates read from a file get `date_sort` computed from `date_formal` on import (Gregorian, Julian and Hebrew), unless the file carries its own `sortValue`. Rows saved before that change keep NULL until Data -> Fill Missing Date Sort Values is run (decision 56).
- Hebrew months are numbered from Tishrei and each number always means the same month: 1 Tishrei ... 5 Shevat, 6 Adar I (leap years only), 7 Adar II (the one Adar in a plain year), 8 Nisan ... 13 Elul; a bare year sorts as 1 Tishrei (decision 56). French Republican, Persian, Islamic and Swedish dates have no conversion and no sort value yet (issue #45). Dual dating and "new year begins" stay inside the original text.
- In SQL column lists, date columns go LAST (`kDateColumns`, `kDatePlaceholders`, `kDateUpdateSet`, `bindDate`, `readDate`).

## Places

`places(id, type, latitude REAL, longitude REAL, code, confidence, lang)`; dated `place_names`; hierarchy through `place_jurisdictions(place_id, parent_id, date...)`; `place_urls`. A place `title` is derived, not stored. Place and agent ids are `<sourceId>:<fileId>` when imported (generated ids when made in the app). A place can never be its own ancestor: `save(PlaceDescription)` refuses a cycle (see the import/export doc).

## Attributes

`Attribute{id, type, value}` tables exist for source, citation, person, person fact, event, event role, relationship fact. Code exists for source, citation and person; the others are tables only (adding the code changes no schema). Attribute-level citations and notes are intentionally skipped (additive later).

## Indexes

Every foreign key column that is not the leading column of its primary key has an index named `idx_<table>_<column>`, plus `idx_person_links_aggregate_id`. They are `CREATE INDEX IF NOT EXISTS` at the end of `kSchemaSql`. Adding indexes is additive; removing or changing them needs no data migration.

## Known leftovers

- `date_sort` is NULL on dated rows that were imported before the importer computed it (the `v9_rich.db` fixture has such rows on purpose); Data -> Fill Missing Date Sort Values repairs them.
- `sources.citation` is the legacy single free-text citation. Kept: dropping it would lose data from imported files. Exported as `citations[0]`.
