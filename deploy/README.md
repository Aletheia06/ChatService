# Deployment Preparation

> **BLOCKED — TARGET UNKNOWN**
>
> No command in this directory authorizes a remote connection or deployment.
> Complete the confirmation gate in `TARGET_STATUS.md` first. Never infer target
> values from Git history, prior conversations, local history, or old logs.

## Prepared components

- `chat-server.service` is a non-executable systemd template. Every `@TOKEN@`
  must be replaced from the newly confirmed target inventory.
- `ecosystem.config.cjs` manages the loopback WebSocket/HTTP gateway. The native
  TCP TLS entry is disabled by default; set `ENABLE_NATIVE_TLS=true` only when a
  public Qt endpoint is intentionally deployed. It fails closed when required
  paths, origins, certificates, or the shared internal secret are missing.
- `chatservice.nginx.template` serves the web client and proxies `/ws`, the
  authenticated upload endpoint, download-grant endpoint, and signed download
  endpoint to the loopback gateway.

The Muduo server remains loopback-only plaintext. Browser traffic reaches it
through the loopback gateway. When explicitly enabled, Qt reaches it through
the TLS entry. The native CLI remains a loopback test client and must not be
exposed publicly.

## Local template validation

These checks inspect local files only and do not contact a server:

```sh
node --test tests/deployment_readiness_test.js
node --check deploy/ecosystem.config.cjs
node --check tools/tls-proxy.js
cd ws-gateway && npm ci && npm run check && npm test
```

Render each `@TOKEN@` into a separate, untracked staging file. Reject rendering
if any token remains. Load PM2 values from a non-committed environment file and
run `nginx -t` only on the newly confirmed target during the read-only/config
preflight stage.

## Authorized deployment sequence

Only after the target gate is satisfied:

1. Record a redacted target inventory: environment, host, account/port, service
   identity, install/state/web/backup paths, database path, public origins,
   certificate paths, and intended operation.
2. Run read-only host, process, listener, filesystem, database-version, and
   configuration preflight checks.
3. Create and verify a fresh SQLite online backup plus a separate upload-tree
   snapshot before migration or replacement. Preserve the previous binaries and
   rendered configuration for rollback.
4. Build and test in staging, render the templates, and validate systemd, PM2,
   Nginx, certificate permissions, exact Origin policy, and loopback-only
   backend bindings.
5. Change one layer at a time, run the focused smoke checks, then verify login,
   private/room messaging, upload, signed download, search, TLS failure paths,
   restart persistence, logs, and rollback readiness.

Rollback restores the previous binaries and rendered configuration, then the
verified SQLite backup and matching upload snapshot when data restoration is
required. Never force a downgrade by editing `PRAGMA user_version` or migration
records.
