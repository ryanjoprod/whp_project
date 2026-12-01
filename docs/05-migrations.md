# WHP Program - Schema Versions and Migrations

Code: `libs/storage/include/storage/schema_version.h`, `migrations.h`, `src/migrations.cpp`, `Database::Impl::ensureSchemaVersion` in `database.cpp`.
Tests: `tests/storage/test_schema_version.cpp`, `test_migrations.cpp`.

## Versions

- `kSchemaVersion` (10): the layout this build creates.
- `kMinSupportedVersion` (9): the oldest layout this build can open or upgrade from.
- v9 was the frozen baseline; v10 is the first real step (below). v8 and lower were pre-release drafts and are refused with a "create a new project" message.
- The version lives in `PRAGMA user_version`. A new database is stamped with the target version when it is created (table count == 0).

## What happens when a project is opened

1. Below `kMinSupportedVersion`: refused (pre-release project).
2. Above the target version: refused ("created by a newer version of WHP").
3. Below the target version: `runMigrations(from)`:
   1. Check that a step exists for every version from `from + 1` to the target. If one is missing, throw before touching the file.
   2. Back up the project with `VACUUM INTO '<file>.v<from>.bak'` (skipped for `:memory:`).
   3. Run each step in its own transaction (see below).
4. Only then `createSchema()` runs (`CREATE ... IF NOT EXISTS` for tables and indexes). Migrating must come BEFORE it: `CREATE INDEX` on an old table that lacks the column fails.
5. If anything throws while opening, the SQLite handle is closed in the `Impl` constructor's catch block (a constructor that throws never runs its destructor, so the file would stay locked on Windows).

## One step

A step is `Migration{toVersion, needsForeignKeysOff, apply}`; `apply` receives a `SqlRunner` that runs SQL inside the step's transaction.

- The transaction contains the step's SQL AND `PRAGMA user_version = toVersion`. SQLite DDL and the version are transactional, so a failed step rolls back completely and the file stays at the old version (it can simply be retried).
- `needsForeignKeysOff = true` is for table rebuilds (SQLite cannot change constraints or column types in place; dropping a parent table would cascade-delete its children). `PRAGMA foreign_keys = OFF` is issued before the transaction, because it does nothing inside one. Before commit, `PRAGMA foreign_key_check` must return no rows or the step fails. Foreign keys are switched back on whether the step succeeds or fails.
- Errors are reported as "Upgrade to database vN failed: ... Your original project was backed up at <file>".

## The v10 step (the first real one)

`ADD COLUMN relationships.child_order`, plus the new tables `custom_types`, `people_groups`, `people_group_members` and the index `idx_people_group_members_person_id`. All additive, so `needsForeignKeysOff = false`. The statements use plain `CREATE TABLE` (not `IF NOT EXISTS`) so a step run twice fails loudly. They are written a second time in `kSchemaSql`; the equivalence test keeps the two identical.

Tests in `test_migrations.cpp`:
- The old tests start from `v9_family.db` (`makeV9Project` copies the fixture), so they still test a real v9 file after the version bump. The test "already current makes no backup" creates a new project instead.
- "Upgrading a v9 project gives exactly the layout of a new project": for both fixtures, compares table, column (with declared type, not-null, default and primary-key position), index and foreign-key lines between a fresh database and an upgraded one. A failure prints the exact lines that differ.
- "Upgrading a v9 project keeps every row and adds empty tables": row counts of the main tables before and after, `child_order` all NULL, new tables empty, `pragma_foreign_key_check` clean, backup is version 9.
- "An upgraded project loads its children with no order set".

Opening a v9 project in the app upgrades it and leaves `<file>.db.v9.bak` next to it (seen on a real test project).

## The rule for every future schema change

Three edits, always together:
1. Edit `kSchemaSql` (new databases get the new layout).
2. Bump `kSchemaVersion`.
3. Add a step in `defaultMigrationPlan()` in `migrations.cpp` (old databases get upgraded).

Which kind of change is cheap or expensive:
- Cheap (additive): `ADD COLUMN`, new tables, new indexes.
- Expensive: changing constraints, column types, or keys. These are table rebuilds: create the new table, copy rows, drop the old one, rename, recreate indexes, with `needsForeignKeysOff = true`.

Every step is covered by the equivalence test (fresh database against an upgraded fixture). When adding v11, run it against both v9 fixtures and add the same checks for the new tables, and consider a v10 fixture.

## Test fixtures

- `tests/fixtures/v9_family.db` and `v9_rich.db`, found through the compile definition `WHP_TEST_FIXTURES`; tests copy them to a temp file before opening (opening upgrades in place). Fake data only: the repository is public.
- GEDCOM X export and File -> Back Up Project are the safety nets before risky upgrades; the migration also writes its own `.bak`.

## Not built yet

- Repairs of existing rows that need C++ (for example filling `date_sort` on rows imported before the importer computed it).
- Steps that need C++ logic (for example computing `date_sort` for existing rows) cannot be written yet: `SqlRunner` only runs SQL. Extend the step context with a `query` function when the first such step is needed.
- A user-facing message in the app for the backup location (the text is already in the exception message that the log window shows).
