# Issue Log

This file records confirmed product problems that still require implementation work.
An issue is not complete until its acceptance checks have been verified in the real UI or runtime.

## CS-001: Received PNG file cannot be opened

- Status: Open
- Priority: Critical
- Area: File download authorization
- Reported: 2026-07-16

### Observed behavior

One user can upload and send a PNG file, but the recipient receives
`{"error":"file access denied"}` when opening it.

### Expected behavior

Both participants in an eligible private conversation can request a short-lived download URL and open the sent PNG while their access remains valid.

### Known boundary

The upload MIME allowlist accepts PNG successfully. The failure happens later, while requesting or using download authorization. A successful upload must not be treated as proof that file sending works end to end.

### Acceptance checks

- Send a real PNG from user A to user B through the running application.
- User B can preview or download the exact bytes without a 403 response.
- User A can also reopen the file from message history.
- An unrelated user still receives 403.
- The behavior remains correct after both users sign out and sign in again.
- The test exercises the real C++ server, gateway, database, and web client rather than a mocked authorization backend.

## CS-002: Account security is placed in the primary chat workspace

- Status: Open
- Priority: High
- Area: Information architecture
- Reported: 2026-07-16

### Observed behavior

Account security occupies a prominent position in the main chat interface and competes with everyday conversation actions.

### Expected direction

Move account security into an account/profile/settings entry. It should remain easy to find without occupying the primary conversation workflow. Confirm the exact destination with the user using a visual prototype before implementation.

### Acceptance checks

- The normal chat screen prioritizes conversations, messages, and message composition.
- Account security is reachable from an account/profile/settings entry in at most two actions.
- Moving it does not remove or weaken any security behavior.

## CS-003: Frontend layout and visual hierarchy require a major redesign

- Status: Open
- Priority: High
- Area: Web client UI/UX
- Reported: 2026-07-16
- Visual reference: WeChat desktop layout supplied by the user on 2026-07-16

### Problems reported

- The overall frontend lacks a coherent hierarchy and does not resemble a focused chat application.
- Room creation and joining consume space that should belong to the conversation workflow.
- Incoming friend messages are not visually prominent enough.
- The message composer is disproportionately large relative to the conversation area.
- Spacing, proportions, emphasis, and control placement feel inconsistent.

### Screenshot baseline (2026-07-16)

The supplied running-page screenshot confirms that the sidebar is acting as a stack of administration panels rather than a conversation list. Account state, connection state, security, logout, friend maintenance, room maintenance, and recent conversations all compete at the same visual level. The primary conversation list is pushed to the bottom.

The composer defect has a concrete layout cause. `.chat-panel` declares six positional grid rows, but `#historySearchResults` is removed from layout while hidden. The remaining grid children shift forward, so `.message-input-row` occupies the `minmax(0, 1fr)` row intended for message history and stretches vertically. This must be fixed structurally rather than compensated for with another fixed height.

The file picker, `Send File`, and `Send` are rendered as separate full-height columns, which fragments one message-composition action into four competing panels. Message bubbles also lack the compact avatar/time/content rhythm expected in a conversation view.

### Agreed design direction

- Use WeChat desktop as an interaction and proportion reference, without copying branding or assets.
- Keep the conversation list compact and visually distinct from the active conversation.
- Label the friend discovery field `寻找好友` and its action `寻找`.
- Add a `+` action in the upper-right area; its menu contains `Create room` and `Join room`.
- Show a prominent red unread badge on each conversation, including the unread count.
- Mark the active conversation clearly and clear/update its unread count according to confirmed read behavior.
- Reduce the height and visual weight of the `Type a message` composer.
- Move account security out of the primary chat workspace as described in CS-002.
- Preserve responsive behavior instead of assuming one fixed desktop resolution.

### Acceptance checks

- The user approves a static layout or screenshot before behavior is rewired.
- The user can identify the active conversation, unread conversations, and primary send action at a glance.
- The unread badge displays a count and remains legible for large counts (for example `99+`).
- `Create room` and `Join room` are available from the upper-right `+` menu.
- The composer is compact at rest and does not dominate the message history.
- Account security no longer competes with primary chat actions.
- The layout is visually checked at representative narrow and wide desktop sizes.
- Existing text chat, file send, room, friend, and account-security behaviors receive regression checks after the redesign.

### Implementation gate

Do not begin a broad CSS rewrite from prose alone. First capture the current real page, agree on one annotated target layout, and then implement in small visual slices with a screenshot review after each slice.
