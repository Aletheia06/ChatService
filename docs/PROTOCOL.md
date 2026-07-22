# ChatService JSON-Line Protocol

Every TCP request and response is one JSON object followed by `\n`. The
WebSocket gateway preserves the same message object without the newline.

## Transport Security

- The muduo listener remains plaintext on `127.0.0.1:8888` and is an internal
  loopback hop only. Public native clients must connect to a TLS entry that
  terminates TLS and forwards only to that loopback listener.
- `tools/tls-proxy.js` is the local/test TLS entry. It requires a certificate
  chain and key from `TLS_CERT_FILE` and `TLS_KEY_FILE`; its plaintext backend
  is rejected unless it is a literal loopback address.
- The Qt client uses `QSslSocket`, verifies the certificate chain and requested
  host name, and never ignores TLS errors. A test CA can be supplied through
  `CHATSERVICE_CA_CERT`; normal trusted certificates use the system trust store.
- The CLI client remains a plaintext loopback-only development tool. It is not
  a public native-client transport.
- Browser WebSocket upgrades require an exact `Origin` listed in the
  comma-separated `WS_ALLOWED_ORIGINS` environment variable. Missing origins,
  wildcards, paths, and prefix/suffix lookalikes are rejected before upgrade.
- The gateway sends WebSocket ping frames every `WS_HEARTBEAT_INTERVAL_MS`
  (default 30000). A peer that has not answered within
  `WS_HEARTBEAT_TIMEOUT_MS` (default 60000) is terminated, which also releases
  its paired backend TCP connection. Browser abnormal close and backend-first
  close release the other side of the bridge as well.

TLS and Origin checks do not change any JSON request or response fields.

## Authentication

- `register` -> `register_result`: `username`, `display_name`, `password`
- `login` -> `login_result`: `username`, `password`
- `authenticate` -> `login_result`: `token`
- `validate_session` -> `session_valid`: internal upload validation
- `logout` -> `logout_result`

Successful login returns `username`, `display_name`, `token`, `expires_at`,
and `duplicate_policy`. Passwords are accepted only by registration/login and
must never appear in logs or responses. WebSocket authentication is bound to
the connection. HTTP uploads use `Authorization: Bearer <token>`. An abnormal
disconnect removes only the live connection and keeps the token reusable;
explicit `logout` revokes the current token. If persistence cannot record the
revocation, the server returns `error` and intentionally keeps the connection
authenticated; it never reports logout success while the token remains valid.

### Session and password management

- `list_sessions` -> `sessions`
- `revoke_session` (`session_id`) -> `revoke_session_result`
- `revoke_other_sessions` -> `revoke_other_sessions_result`
- `change_password` (`old_password`, `new_password`) ->
  `change_password_result`
- `session_revoked` is sent to a live connection before the server closes it.

Each active session contains `session_id`, `created_at`, `last_seen_at`,
`expires_at`, and boolean `current`. `session_id` is the existing 64-character
token digest: it is an opaque management identifier, is scoped to the
authenticated account, and cannot be used in place of the raw bearer token.
The database continues to store only token digests.

Changing a password verifies the old password first and keeps PBKDF2 parameters
unchanged. Updating the password and revoking every other session are one SQLite
transaction; failure rolls both changes back. The current token remains valid.

## Friends And Presence

- `search_user` -> `search_user_result`
- `send_friend_request` -> `friend_request_result`
- `friend_request_received`
- `friend_requests` (includes both `incoming` and `outgoing` pending requests;
  each request contains a `direction` field)
- `accept_friend_request`
- `reject_friend_request`
- `remove_friend`
- `friends`
- `friend_online`
- `friend_offline`
- `blocked_users`
- `block_user` (`target`) -> `block_result`
- `unblock_user` (`target`) -> `block_result`

Private messages, private history, files, and video calls require an accepted
friendship. Presence events are sent only to accepted friends, and user search
reports `online: false` for non-friends instead of exposing their connection
state.

Blocks are directed and persisted in schema version 2. Creating a block also
removes the friendship and rejects pending friend requests in both directions
inside the same SQLite transaction. While either direction is blocked, neither
side can create a new friend request; without a friendship, private text/file
messages, private history, and call invites remain unavailable. Unblocking
removes only the caller's block and never recreates the old friendship.

## Messages And Files

- `create_room`
- `join`
- `leave`
- `private`
- `room_msg` -> live `room`
- `history_private` -> `history_private_result`
- `history_room` -> `history_room_result`
- `search_history` -> `search_history_result`
- `register_file` -> `file_metadata` (internal gateway request)
- `authorize_file_download` -> `file_download_authorized` (internal gateway request)
- `file_message`
- `image_message`
- `message_delivered` (`message_id`) -> live `message_receipt`
- `message_read` (`message_id`) -> live `message_receipt`
- `recall_message` (`message_id`) -> live `message_recalled`

Every new `private`, `room_msg`, `file_message`, and `image_message` request
must contain a stable `client_message_id` (1-128 alphanumeric, `_`, `-`, or
`.` characters). The server uniqueness key is sender plus client message ID.
Retrying the same payload returns the original database ID and timestamp and
does not fan out again; reusing the key for a different payload is rejected.
Private and room text messages may also contain `reply_to_message_id`, but the
target must exist in the same conversation.

Rooms and memberships are authoritative SQLite state. `create_room` creates
the durable room record but does not join the creator; clients retain the
existing explicit `join` step. Disconnecting a client or restarting the server
does not remove membership. Sending a room message, reading room history, and
acknowledging or recalling a room message require current persisted membership.
`created_by` is metadata only: every member has equal permission, and there are
no owner, administrator, approval, kick, or mute operations. An empty room
record remains available for a later `join`.

### Conversation history search

`search_history` searches only one currently authorized conversation. It uses:

- `conversation_type`: `private` or `room`;
- `conversation_id`: the peer username for private chat, or the room name;
- `query`: 1-200 non-whitespace bytes after trimming;
- optional `limit`: default 20, maximum 100;
- optional `before_message_id`: the previous page's
  `next_before_message_id`.

Private search requires the accepted friendship to still exist. Room search
requires current persisted membership. Results include only unrecalled
`message_type: "text"` rows from that exact conversation; filenames and file
contents are not searched. `%`, `_`, and `\\` in the query are matched as
literal characters rather than SQL wildcards. Results are newest first and the
response includes `has_more`, `next_before_message_id`, and `messages`.

Binary content is never sent over TCP or WebSocket. The browser uploads one
file to `POST /api/upload`; the gateway validates the session, MIME type, size,
and generated name, atomically publishes the bytes, then verifies the final
regular file and byte count before persisting metadata through `register_file`.

`register_file` is not a public client operation. It must contain the same
`internal_secret` configured as `CHATSERVICE_INTERNAL_SECRET` in the C++
server and upload gateway. The value must be at least 32 characters, must not
be committed or logged, and is compared in constant time. A normal user token
without this gateway credential cannot create file metadata. Clients must use
`POST /api/upload` instead.

Message acknowledgements retain `type: "ok"`, add `action: "message_ack"`, and
include `client_message_id`, the final `id`/`created_at`,
`persistence_status: "stored"`, `idempotent_replay`, and one
of these `fanout_status` values:

- `attempted`: at least one target connection existed and the server called
  its asynchronous send operation;
- `not_attempted_no_connection`: no target connection existed at that moment.
- `not_attempted_idempotent_replay`: this request was a retry of an already
  stored message, so no second live event was sent.

`persistence_status` and `fanout_status` never prove delivery. A receiving
device explicitly sends `message_delivered`; an active conversation sends
`message_read`, which also implies delivery. Receipts are keyed by message,
recipient, and the current session-token digest. `message_receipt` reports
`delivered_device_count` and aggregate `read` to all live devices of the
participants. Raw session tokens are never stored in receipt rows.

Live message events and history items preserve the existing message ID and add
`client_message_id`, `reply_to_message_id`, `reply_sender`, `reply_preview`,
`reply_recalled`, `recalled_at`, `delivered_device_count`, and `read`. Newly
stored private/file events are also echoed to the sender's other devices.
Only the sender may recall a message, and only through server time
`created_at + 120` seconds. Recall keeps identity/time, clears visible content
and the file reference, and synchronizes `message_recalled` to the sender's
devices and current online conversation participants.

The stored `url` field is a resource locator, not an authorization boundary.
Clients must not fetch it directly. To preview or download a file, they send an
authenticated `POST /api/files/<file_id>/download-url` with the same Bearer
session token used for upload. The gateway sends the internal
`authorize_file_download` request to the C++ service. Authorization succeeds
only when the file is already attached to a message in a conversation the
requesting user can currently access. A private-file grant therefore requires
the requester to be a participant and the accepted friendship to remain valid;
room membership is checked from SQLite when a room file record exists.

The gateway returns a short-lived `file_download_grant` containing `url` and
`expires_at`. The URL is an HMAC capability over the file ID, stored filename,
and expiration time. It never contains the session token. The default lifetime
is 300 seconds and can be shortened with `DOWNLOAD_URL_TTL_SECONDS` (maximum
3600). `GET /uploads/<generated-name>` rejects missing, expired, or modified
signatures with HTTP 403. A grant may remain usable until its short expiration
even if access is revoked immediately afterward; clients obtain a new grant
only after a fresh server authorization check.

The checked-in Nginx template contains the reviewed upload, grant, and signed
download proxy routes, but remains non-executable because the cloud target is
`UNKNOWN / BLOCKED`.

## WebRTC Signaling

- `call_invite`
- `call_accept`
- `call_reject`
- `call_cancel`
- `call_hangup`
- `call_timeout`
- `call_busy`
- `call_error`
- `webrtc_offer`
- `webrtc_answer`
- `ice_candidate`

Only signaling traverses ChatService. Audio and video remain peer-to-peer
WebRTC media.

## Compatibility

Username-only login is intentionally no longer accepted because it bypasses
password authentication. The Qt client and CLI parser were updated together.
Existing text, room, history, and WebRTC message names remain unchanged.
