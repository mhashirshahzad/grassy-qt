# Server completion bridges

Grassy keeps the command-completion UI and request protocol in the app, while each server platform gets a small adapter that asks that platform's registered command system for suggestions.

## Protocol

The app sends a hidden server-console command:

```text
grassy-complete <request-id> <base64url-command-prefix>
```

Use `~` for an empty prefix. A bridge responds on server console output with:

```text
GRASSY_COMPLETION:<request-id>:<base64url-suggestion>[,<base64url-suggestion>...]
```

Each suggestion is encoded separately as UTF-8 using URL-safe Base64 without padding. An empty payload means there are no matches. Request IDs let Grassy discard stale responses while the user continues typing.

## Paper adapter

`paper/` registers the hidden request command and calls Paper's `CommandMap.tabComplete` using the console sender. That asks Paper and its plugins for completions, including arguments. The resulting JAR has no bundled libraries; Paper provides the API at runtime. `paper/build.sh` compiles the small adapter with the JDK and an internal compile-time `JavaPlugin` stub, which is not included in the JAR.

Future adapters can implement the same wire protocol by querying their own live command registry (for example Forge's Brigadier dispatcher). They should live in separate subdirectories and must not add loader APIs to Grassy's C++ build.
