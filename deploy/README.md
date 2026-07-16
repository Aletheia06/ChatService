# Staged Deployment Procedure

> **DEPLOYMENT BLOCKED — CURRENT CLOUD TARGET UNKNOWN**
>
> This document and every file in this directory may contain historical deployment
> examples. Historical IP addresses, accounts, paths, configuration values, keys,
> and deployment records are invalid and must not be reused. Do not connect, copy
> files, migrate data, restart services, or deploy until the user supplies the
> current target and explicitly confirms it immediately before the operation.
> See `TARGET_STATUS.md` for the required confirmation gate.

These steps are for local/staging validation only. Phase 1 explicitly forbids
production deployment; stop after the staging checks below.

1. Create a staging copy of the current SQLite database and upload directory.
2. Run an online database backup and a separate upload-directory snapshot:

   ```sh
   sudo install -d -o root -g root -m 0750 /var/backups/aletheia-chat
   stamp="$(date +%Y%m%d-%H%M%S)"
   db_backup="/var/backups/aletheia-chat/chat-$stamp.sqlite3"
   upload_backup="/var/backups/aletheia-chat/uploads-$stamp.tar"
   sudo sqlite3 /var/lib/aletheia-chat/chat_history.sqlite3 \
     ".backup '$db_backup'"
   test "$(sudo sqlite3 "$db_backup" 'PRAGMA integrity_check;')" = ok
   sudo tar -C /var/lib/aletheia-chat -cpf \
     "$upload_backup" uploads
   ```

   The SQLite `.backup` file is the canonical database restore input. A raw DB
   copy plus WAL/SHM files is diagnostic evidence only, not a guaranteed
   point-in-time restore set. The upload snapshot is separate because SQLite
   and the filesystem do not share a transaction.

3. Install build/runtime dependencies including `libssl-dev` and
   `libsqlite3-dev`.
4. Build the C++ server, but start it first against the staging database. Its
   first startup applies the idempotent migration transaction.
5. Create the service account and writable storage:

   ```sh
   sudo useradd --system --home /var/lib/aletheia-chat --shell /usr/sbin/nologin aletheia-chat
   sudo install -d -o aletheia-chat -g aletheia-chat -m 0750 \
     /var/lib/aletheia-chat /var/lib/aletheia-chat/uploads
   ```

6. Generate one internal upload credential and store it outside the repository.
   The C++ service reads it from its systemd environment file. The PM2 command
   in step 9 explicitly exports the same file and uses `--update-env`:

   ```sh
   sudo install -d -o root -g root -m 0750 /etc/aletheia-chat
   secret="$(openssl rand -hex 32)"
   printf 'CHATSERVICE_INTERNAL_SECRET=%s\n' "$secret" | \
     sudo tee /etc/aletheia-chat/chat-server.env >/dev/null
   sudo chown root:aletheia-chat /etc/aletheia-chat/chat-server.env
   sudo chmod 0640 /etc/aletheia-chat/chat-server.env
   ```

   Never print this value into logs or commit it. Missing or shorter-than-32
   values make the production PM2 configuration refuse to load; the generic
   local gateway still makes `POST /api/upload` fail closed with HTTP 503.
7. Install gateway dependencies with `npm ci`, then run `npm run check` and
   `npm test`.
8. Install the staged systemd and PM2 templates. The checked-in Nginx template
   intentionally excludes upload/download routes; do not add them in phase 1.
9. Start/reload the staging services with the shared environment. The
   `test` command and `ecosystem.config.cjs` both reject a missing secret:

   ```sh
   sudo systemctl restart chat-server.service
   sudo -u aletheia-chat sh -c '
     set -a
     . /etc/aletheia-chat/chat-server.env
     set +a
     test "${#CHATSERVICE_INTERNAL_SECRET}" -ge 32
     pm2 startOrReload /opt/aletheia-chat/deploy/ecosystem.config.cjs --update-env
   '
   ```

10. Run `nginx -t`, reload Nginx, and verify `/ws` on staging. Verify upload
    functionality only against the loopback gateway (for example
    `http://127.0.0.1:9000/api/upload`) with the mandatory HTTP E2E test.
    The gateway's `/uploads/` endpoint is publicly readable to processes that
    can reach it, so use non-sensitive test files and keep port 9000 private.
11. Complete the manual checklist in the root README, then stop. Do not add
   externally reachable `/api/upload` or `/uploads/` locations until authorized
   download is implemented in its later phase and a new production review is
   approved.

Rollback means restoring the previous binaries/configuration and the
pre-migration database backup; if files changed, restore the matching upload
snapshot as a separate operation. Do not attempt to drop migration tables from
a live database. The server refuses to start if either `PRAGMA user_version`
or `schema_migrations` reports a version newer than the code supports; do not
downgrade that marker to force startup.
