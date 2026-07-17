# Cloud Deployment Target Status

## Current status

**BLOCKED — TARGET UNKNOWN**

No cloud host is currently authorized for ChatService operations.

The following values are intentionally unknown and must not be inferred from Git
history, prior conversations, local shell history, old configuration files,
password managers, deployment logs, or agent memory:

- public hostname or IP address;
- SSH account, port, and authentication source;
- target environment (test, staging, or production);
- application, static-file, upload, database, backup, and log paths;
- process manager, service names, reverse-proxy configuration, and firewall rules;
- database location and migration state;
- credentials, tokens, private keys, and internal shared secrets.

## Required confirmation gate

Before any cloud-related command is executed, all of the following must happen in
the same deployment session:

1. The user provides the latest target information.
2. Codex presents a redacted target summary containing host, SSH account and port,
   environment, relevant paths, and intended operation.
3. The user explicitly confirms that summary.
4. A read-only preflight verifies the connection target and remote environment.
5. Any database migration or destructive operation remains blocked until a fresh,
   verified backup exists at the newly confirmed location.

Until all five conditions are satisfied, deployment documentation and configuration
under this directory are historical references only and must not be executed.
