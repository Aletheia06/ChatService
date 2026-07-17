-- ChatService migration 002: persistent directed user blocks.
-- Apply only after taking a SQLite backup. ChatStorage::init applies the same
-- idempotent migration inside its migration transaction.

PRAGMA foreign_keys = ON;

BEGIN IMMEDIATE;

CREATE TEMP TABLE chatservice_migration_002_guard (
  version INTEGER NOT NULL CHECK (version <= 2)
);

INSERT INTO chatservice_migration_002_guard(version)
SELECT user_version FROM pragma_user_version;

INSERT INTO chatservice_migration_002_guard(version)
SELECT COALESCE(MAX(version), 0) FROM schema_migrations;

DROP TABLE chatservice_migration_002_guard;

CREATE TABLE IF NOT EXISTS blocks (
  blocker_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  blocked_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  created_at INTEGER NOT NULL,
  PRIMARY KEY (blocker_id, blocked_id),
  CHECK (blocker_id <> blocked_id)
);

CREATE INDEX IF NOT EXISTS idx_blocks_blocked
ON blocks(blocked_id, blocker_id);

INSERT OR IGNORE INTO schema_migrations(version, applied_at)
VALUES (2, CAST(strftime('%s', 'now') AS INTEGER));

PRAGMA user_version = 2;

COMMIT;
