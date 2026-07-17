-- Phase 6 reference migration: message identity, replies, receipts, recall.
-- Do not execute this file directly. ChatStorage::migrate is the executable
-- source of truth and applies the equivalent guarded statements inside one
-- BEGIN IMMEDIATE transaction after checking both schema version sources.
-- These ALTER statements are intentionally non-idempotent outside that guard.

ALTER TABLE messages ADD COLUMN client_message_id TEXT;
ALTER TABLE messages ADD COLUMN
  reply_to_message_id INTEGER REFERENCES messages(id);
ALTER TABLE messages ADD COLUMN recalled_at INTEGER;
ALTER TABLE messages ADD COLUMN payload_digest TEXT NOT NULL DEFAULT '';

CREATE UNIQUE INDEX idx_messages_sender_client
  ON messages(sender, client_message_id)
  WHERE client_message_id IS NOT NULL AND client_message_id <> '';
CREATE INDEX idx_messages_reply ON messages(reply_to_message_id);

CREATE TABLE message_receipts (
  message_id INTEGER NOT NULL REFERENCES messages(id) ON DELETE CASCADE,
  user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  session_id TEXT NOT NULL,
  delivered_at INTEGER NOT NULL,
  read_at INTEGER,
  PRIMARY KEY(message_id, user_id, session_id)
);
CREATE INDEX idx_message_receipts_user
  ON message_receipts(user_id, message_id);

INSERT INTO schema_migrations(version, applied_at)
VALUES (3, CAST(strftime('%s','now') AS INTEGER));
PRAGMA user_version = 3;
