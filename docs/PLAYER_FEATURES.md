# Player view

The server window's **Players** tab maps UUIDs to names from `usercache.json`
(with `ops.json` as a fallback) and reads player data from the `playerdata`
folder under the world named by `level-name` in `server.properties`. It displays
the main inventory and hotbar as a 9-by-4 grid with item IDs and counts; item
icons are not yet shown. Online state comes from the server-console `/list`
command when the user requests a refresh or when
join/leave/disconnect/system-chat output is detected, not from saved `.dat`
files, which persist after players disconnect. The list can be filtered by name
without affecting the server process. A manual refresh flushes the server save
before rereading player data so current online inventories can be loaded too.

## Planned features

These are intentionally separate from the current read-only view:

- player actions such as kick, ban, pardon, and whitelist changes
- player UUID and skin/avatar metadata
- first-seen and last-seen timestamps
- session duration and join/leave history
- sorting by online state, name, or recent activity
- player notes and moderation history
- permission-aware controls for servers that expose a supported command interface

Player actions should be implemented as explicit server commands with clear
feedback and should not be inferred from local UI state alone.
