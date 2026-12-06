# c3code architecture

c3code is a native Win32 C program. This document describes how the source is organised and where it's heading.

## The layout

Every module under `src/` is compiled on its own (about 90 object files, linked into one executable). What modules
share is declared in `app/c3.h`, which every module includes:

- `app/types.h`: the shared types and macros (Thread, Session, ThreadView, Style, the provider table...);
- `app/protos.h`: the functions one module offers the others (about 390);
- `app/globals.h`: the variables they share (about 150; most are UI state).

Everything else a module defines is `static`, private to it: the split (`tools/split_units.py`, run once) kept every
symbol private unless another module uses it. Where a module goes in the target architecture is its folder:
`core/`, `providers/`, `git/` and `work/` are the core; `ui/` and `features/` sit on top; `platform/` is the operating
system.

`make layers` checks the rule the compiler can't: the core layers don't use what `ui/` or `features/` define. The
violations that existed when the check arrived (148, mostly dialogs that still live in `work/` and `git/`, plus some false
positives from private names that look like UI ones) are listed in `tools/layers_baseline.txt`; a new one fails the
check, and the list should only shrink.

### src/app/

Includes, shared types (Thread, Style...), global state and forward declarations.

| File | Lines | Section |
|---|---|---|
| `app/prelude.c` | 173 | types, globals, forward declarations |

### src/core/

Threads, their storage (index.json and the per-thread logs), agent processes, folders. Mostly UI-free; the first candidates for the portable core.

| File | Lines | Section |
|---|---|---|
| `core/strings.c` | 78 | string helpers |
| `core/thread_state.c` | 66 | thread state |
| `core/storage.c` | 415 | storage: %APPDATA%\c3code\index.json + threads\<uid>.jsonl |
| `core/agent_process.c` | 843 | child processes (one per thread) |
| `core/thread_ops.c` | 294 | thread operations |
| `core/folders.c` | 414 | recent folders and per-folder defaults |

### src/providers/

The agent protocols: Claude Code (stream-json, in core/agent_process.c for now), Codex (app-server JSON-RPC), ACP (Grok, OpenCode, Cursor) and Cursor's extensions.

| File | Lines | Section |
|---|---|---|
| `providers/acp_catalog.c` | 439 | ACP agents: per-provider catalogue of models, reasoning levels and modes |
| `providers/codex.c` | 614 | Codex provider: `codex app-server` JSON-RPC over stdio |
| `providers/acp.c` | 559 | ACP provider: Grok Build (`grok agent stdio`) and OpenCode (`opencode acp`) |
| `providers/acp_cursor.c` | 316 | Cursor's ACP extensions |

### src/git/

Git status, checkpoints and undo, change summaries, worktrees, commit / push / pull request.

| File | Lines | Section |
|---|---|---|
| `git/status.c` | 196 | git status (background) |
| `git/change_summary.c` | 181 | per-turn change summary: git numstat before and after a turn |
| `git/checkpoints.c` | 218 | git workflow: checkpoints / undo, the review panel, commit / push / PR |
| `git/commit.c` | 386 | commit / push / pull request |
| `git/worktrees.c` | 190 | isolated worktrees: a thread on its own branch and folder |

### src/work/

Orchestration: loops, task batches, the allow list, routing, recipes, triage, project settings, GitHub issues.

| File | Lines | Section |
|---|---|---|
| `work/batches.c` | 325 | task batches: a list of tasks run as separate threads, N at a time |
| `work/allow_list.c` | 83 | per-project allow list for command approvals |
| `work/loops.c` | 529 | loops: repeat agent turns under rules, until done, stuck or a limit |
| `work/triage.c` | 317 | ticket triage: results |
| `work/project_settings.c` | 313 | per-project settings: worktree setup and hooks |
| `work/extra_repos.c` | 94 | a thread's other repositories (roadmap 101): the rules for attaching and removing one, and the words, for c3code-server (and so the remote page and c3 tui); portable |
| `work/saved_prompts.c` | 89 | saved prompts (roadmap 104): prompts.md read as the desktop reads it, and the starter set, for c3code-server (and so the remote page and c3 tui); portable |
| `work/ci_checks.c` | 64 | a pull request's CI checks (roadmap 105): gh's answer read into what's said and which runs failed, and the message for the agent with their logs, for c3code-server (and so the remote page and c3 tui); portable |
| `work/pull_reqs.c` | 99 | other people's pull requests (roadmap 107): gh's list and a pull request's review comments read as the desktop reads them, and the review and address requests, for c3code-server (and so the remote page and c3 tui); portable |
| `work/thread_budget.c` | 35 | a thread's spending limit (roadmap 108): the warning at 80%, the limit reached, a message refused, and the words, as the desktop keeps them, for c3code-server (and so the remote page and c3 tui); portable |
| `work/routing.c` | 139 | model routing: the right model for each kind of work |
| `work/recipes.c` | 124 | recipes: a whole workflow, saved and run in one go (recipes.md) |
| `work/github_issues.c` | 79 | GitHub issues on the board |

### src/features/

User-facing features built on the above: reviews, compaction, background processes, digest, insights, project context, the sharpener, export, search...

| File | Lines | Section |
|---|---|---|
| `features/shell_command.c` | 100 | "!command": run a shell command in the project folder |
| `features/export.c` | 380 | export to Markdown |
| `features/saved_prompts.c` | 307 | saved prompts: type "/" in the composer |
| `features/usage.c` | 243 | usage overview (built from the logs, in the background) |
| `features/cross_review.c` | 122 | cross-agent review: a second agent reviews a turn's changes |
| `features/compaction.c` | 97 | context management: compact, or continue in a fresh thread with a summary |
| `features/side_question.c` | 97 | a question on the side, to Claude Code: "/btw" in the message box (roadmap 87a; the history built in providers/claude_stream, 87b) |
| `features/steer_back.c` | 25 | a message sent while Claude Code works, taken back while it waits (roadmap 88a; the uuid, the lifecycle and the request in providers/claude_stream and engine/turn) |
| `features/fast_mode.c` | 56 | Fast, chosen for a thread (roadmap 89a): "Turn on Fast" in Ctrl+K, and what the agent says of it; the words, Claude Code's state and Codex's tier in work/fast_mode (portable) and engine/turn |
| `features/fallback_model.c` | 77 | Another model when Claude's fails (roadmap 90a): the app-wide setting, chosen in Ctrl+K, given as `--fallback-model` (engine/agent_cmd); what Claude Code says of a switch is worded by work/agent_say, and the turn's line names the model it ran on (ui/render) |
| `features/agent_git_ui.c` | 20 | What Claude Code did to the repository, followed (roadmap 91a): git looked at again when it says it changed, what it did said (work/agent_git, portable), and its push followed as c3code's own is (EV_PUSHED) |
| `features/processes.c` | 319 | background processes: dev servers, watchers, long builds |
| `features/fix_this.c` | 24 | "Ask the agent to fix this" (errors, failed tools and commands) |
| `features/bookmarks.c` | 56 | bookmarks in a thread |
| `features/placeholders.c` | 57 | saved prompts: {{placeholders}} filled in when inserted |
| `features/resend.c` | 21 | "Resend with": your message again, with another model for just this turn |
| `features/digest.c` | 136 | "while you were away": what happened since you last looked |
| `features/insights.c` | 187 | cost and cache insights |
| `features/project_context.c` | 210 | project context: AGENTS.md (and CLAUDE.md importing it) |
| `features/sharpener.c` | 62 | the prompt sharpener: a rough request becomes a clear brief |
| `features/search.c` | 167 | search inside conversations (background) |

### src/ui/

Win32: the main window, sidebar, tabs, transcript rendering (RichEdit), palette, dialogs and windows (review, board, inbox, loops...).

| File | Lines | Section |
|---|---|---|
| `ui/dark_mode.c` | 60 | dark mode plumbing |
| `ui/transcript.c` | 263 | transcript (RichEdit) |
| `ui/render.c` | 618 | transcript primitives |
| `ui/streaming.c` | 241 | live streaming drafts |
| `ui/actions.c` | 150 | actions |
| `ui/attachments.c` | 206 | image attachments |
| `ui/history.c` | 236 | prompt history (Up / Down in an empty composer) |
| `ui/model_menus.c` | 390 | model & effort |
| `ui/draw.c` | 94 | drawing helpers |
| `ui/sidebar.c` | 758 | sidebar |
| `ui/tabs.c` | 185 | tab strip |
| `ui/find.c` | 168 | find in transcript (Ctrl+F) |
| `ui/transcript_menu.c` | 250 | transcript context menu: copy actions |
| `ui/mentions.c` | 100 | @-mention files: a background index of the project's files |
| `ui/navigation.c` | 50 | "↓ New output" and message navigation |
| `ui/bulk_actions.c` | 129 | bulk actions on selected threads, and tidying up |
| `ui/palette.c` | 413 | command palette (Ctrl+K): every action and thread, searchable |
| `ui/fonts.c` | 117 | fonts: interface face and size, code face (settings, applied live) |
| `ui/tray_hotkey.c` | 99 | global hotkey and the tray |
| `ui/review_panel.c` | 283 | the review panel |
| `ui/split_view.c` | 94 | split view: two threads side by side |
| `ui/quick_nav.c` | 55 | quick navigation and small conveniences |
| `ui/history_search.c` | 61 | Ctrl+R: search everything you've sent, in every thread |
| `ui/quick_wins.c` | 132 | quick wins: cheat sheet, previous thread, focus mode, tooltips, renaming tabs |
| `ui/undo_send.c` | 49 | undo send |
| `ui/find_highlight.c` | 56 | find: highlight every match |
| `ui/board.c` | 485 | the board: all the work by stage |
| `ui/inbox.c` | 163 | the approval inbox: every pending approval and question, in one place |
| `ui/loop_dialog.c` | 160 | the loop dialog |
| `ui/loops_board.c` | 122 | the Loops board |
| `ui/open_in.c` | 57 | open the project in VS Code / a terminal / Explorer |
| `ui/taskbar.c` | 105 | taskbar: progress while working, yellow when waiting, unread badge |
| `ui/main_window.c` | 1537 | main window: controls |

### src/text/

Markdown (md4c) and syntax highlighting. Compiled separately already.

| File | Lines |
|---|---|
| `text/markdown.c` | 530 |
| `text/highlight.c` | 576 |

## Portable modules (compiled on their own)

These are plain C with a header and no `windows.h`. The Windows build links them like any other object file, and
`make test` builds them natively on Linux with their unit tests (`tests/unit/`); `make portable-check` fails if one of
them stops compiling without Windows.

| Module | What it decides |
|---|---|
| `core/textutil` | branch-name slugs, the tail of command output, allow-list rules (derive one from a command, match a command against it) |
| `core/placeholders` | `{{name}}` expansion; the values come from a lookup callback (the app supplies the thread's branch, changes, clipboard...) |
| `work/recipe_parse` | parsing recipes.md, and the default recipes |
| `work/loop_rules` | after an iteration: done, a limit, stuck, or the next iteration |
| `work/triage_parse` | splitting pasted tickets, reading the agent's result lines, priority order |
| `work/board_rules` | which board column a thread's card belongs in |
| `work/insights_calc` | the cost and cache arithmetic: totals, the share read from the cache, expensive turns; the report c3code-server answers (`usage_report`, roadmap 110) |
| `work/next_steps` | what to do next after a turn (roadmap 111): which steps are due, best first, the chip's words, whether a turn ran the tests, the likely test command |
| `work/sharpen_brief` | the prompt sharpener's request to its helper (roadmap 112), as the desktop and c3code-server ask it, and its reply made ready for the message box (a whole-reply fence taken off) |
| `work/project_notes` | project notes (roadmap 118): the request to a helper for at most three new rules from a thread's last exchange and AGENTS.md, its answer read, one rule added under "## Notes" in the project's main context file (the desktop's and c3code-server's) |
| `work/done_checks` | a definition of done (.c3code/done.json): load, run, summarise, the report for the agent; and a project's test command as the one check, with the words it has always been said in (roadmap 113: the desktop's and c3code-server's) |
| `text/lexer` | the syntax lexers (languages, diff, HTML/XML): tokens to a callback; `text/highlight.c` lays them out in RichEdit |
| `git/git_core` | running git, the repository's top folder, checkpoints and restores (the machinery behind Undo / Redo) |
| `providers/acp_rpc` | the Agent Client Protocol (Grok, OpenCode, Cursor): initialize, sign-in, sessions, prompts, updates, permissions |
| `providers/codex_rpc` | the Codex app-server JSON-RPC: requests with their ids, responses and notifications as events, approval answers |
| `providers/claude_stream` | Claude Code's stream-json lines as plain events (session, text, tool, result); the stdin lines; the arguments |
| `core/http` | HTTP/1.1 request parsing, URL decoding, responses, constant-time token comparison (the remote page) |
| `work/automations_core` | parsing automations.md; whether a schedule (daily, weekdays, every N) is due, catching up missed runs; when it next runs; the message to the agent and whether its reply is quiet (NOTHING_TO_REPORT); one turned off or on in the file (roadmap 114: the desktop's and c3code-server's) |
| `work/push_req` | phone notification requests (ntfy, Telegram): the URL, headers and body to POST; and the desktop's words for each push, its title and its tags (roadmap 115: the desktop's and c3code-server's) |
| `work/linear_api` | Linear's GraphQL API with a personal key: who it is, your open issues or a team's, one with its comments and states, moved, a pull request attached, a comment, one created; an issue as an agent's task (the desktop's and, since roadmap 116, c3code-server's) |

### The platform layer

`platform/platform.h` is what the portable code may ask of the operating system, all in UTF-8:

- **commands:** run one and capture its output (extra environment, a size cap, a timeout); find a program; temp paths;
- **files:** read, write, copy, delete, exists;
- **long-running processes (the agents):** start with pipes, output lines and the end delivered to callbacks, write to
  stdin, kill the whole process tree (a job object on Windows, a process group on POSIX);
- **threads and the main loop:** start a background thread; `pl_post_main` runs a function on the main thread (on
  Windows through a message-only window, so it works from any thread);
- **the desktop:** clipboard text, opening a URL, file or folder;
- **networking:** TCP listen / accept / send / receive, the machine's network address, a semaphore (a background thread
  waits for the main thread's answer), and cryptographically random bytes.

The remote page (`features/remote.c`) shows the pattern for serving the core to the outside: a background thread per
connection parses the request (`core/http`), then hands it to the main thread with `pl_post_main` and waits on a
semaphore, so every answer reads the threads exactly as the window sees them.

Every process c3code starts goes through it: the agents and the background processes panel (`pl_proc_*`), and every
short command, git included (`pl_run`; the app's older `run_capture` is now a wrapper). Every background job runs on
`pl_thread_start` and reports back with `pl_post_main`: git status, checkpoints and undo, change snapshots, commit / push /
PR, loop checks, project hooks, webhooks, `!command`, usage, search, @-mention indexing. Outside `src/platform/` there is
no `CreateProcess`, `CreatePipe` or job object left, and no worker posts window messages.

### The provider table

`providers/provider_ops.c` is the contract every agent honours, one row per agent:

| Operation | Claude | Codex | Grok / OpenCode / Cursor (ACP) |
|---|---|---|---|
| `begin`: the handshake once the process runs | (none) | initialize, thread start / resume | initialize, authenticate, session new / load |
| `on_line`: a line of output | stream-json | JSON-RPC | JSON-RPC (ACP), plus Cursor's extensions |
| `send`: a message, held until the session is ready | a user message | `turn/start` | `session/prompt` |
| `interrupt` | a control request | `turn/interrupt` | `session/cancel` |
| `not_started`: still only queued? | (never) | no turn or session yet | no prompt sent yet |
| `answer`: an approval decision | (never asks) | the decision | the permission outcome |
| `can_compact` / `compact` | `/compact`, when listed | `thread/compact/start` | (hand-off instead) |
| `apply_model` | relaunch and resume | per turn | applied to the session |

The shared code (sending, interrupting with its watchdog, answering approvals, compacting, model changes) asks
`provider_ops(t->provider)` and keeps the bookkeeping that's the same for every agent. A new agent is a new row and its
protocol file.

Each protocol has its own module and its own state:

| Provider | Module | State (in `Thread`, defined in `providers/provider_state.h`) |
|---|---|---|
| Claude Code | `providers/claude.c` (stream-json) | `t->cl`: the interrupt request in flight, whether `/compact` is available |
| Codex | `providers/codex.c` (app-server JSON-RPC) | `t->cx`: request ids, the turn and item, the streamed item, token counters, pending compaction |
| ACP | `providers/acp.c`, `providers/acp_cursor.c` | `t->acp`: readiness and capabilities, request ids, thoughts, tools, permission options, the plan |

What every provider shares stays in `Thread`: the session id, the JSON-RPC id counter (Codex and ACP both speak
JSON-RPC), queued input and images, and the approval being asked. Only provider code touches `t->cl`, `t->cx` and `t->acp`.

### The event bus

`core/events` (portable, unit-tested) is how the core says what happened. Providers and the rest of the core publish;
the Win32 UI subscribes once, in `ui/event_wiring.c`:

| Event | Published when | The Win32 UI |
|---|---|---|
| `EV_RECORDED` | an event was stored in a thread's log (`emit_c3`, `log_c3`) | draws it in the transcript |
| `EV_STREAM` | the reply being written: begin, append, commit, discard | the live draft |
| `EV_CHANGED` | a thread's state changed | repaints; refreshes the controls for the current thread |
| `EV_APPROVAL` | an approval or question was asked or answered | the approval bar |
| `EV_ATTENTION` | a thread needs you | unread mark, sidebar notice, desktop notification, taskbar flash |
| `EV_TURN_DONE` | a turn finished | the finished notice and notification |

| `EV_CLOSING` | a thread is about to be deleted | destroys its transcript control |
| `EV_SENT` | you sent a message (`send_text`, in `core/session.c`) | the message box's history; on a thread's first message, drops the welcome text |

The protocol modules (`claude.c`, `codex.c`, `acp.c`, `acp_cursor.c`) no longer call the UI at all: Cursor's question
captions, clicks and choices menu are in `ui/cursor_questions.c`, and the after-turn orchestration (git, the change
summary, batches, hooks, budgets, reviews, hand-offs, loops, queued messages) is `turn_finished` in `core/session.c`.

### The thread's session

The live agent lives in `t->session` (`core/session.h`): its process (`agent`), whether a turn is running and since
when, the handshake and stop flags, the session id (`t->session.id`, used to resume), relaunch flags, the JSON-RPC id
counter, the interrupt watchdog, the message and images held until the session is ready, the agent's pending approval
or Cursor question, and each protocol's own state (`t->session.cx`, `.acp`, `.cl`). What's left directly in `Thread` is
the thread's data (ids, title, folder, settings, labels, history) plus app features (queue, attachments, loops, worktree).

### Text in the data model

A thread's title, folder and worktree root are UTF-8 (`char`), like everything in the portable core. At the Windows
boundary, `WT(s)` gives a short-lived wide copy for a Windows API (from a ring of 16 buffers, so use it right away), and
`wset(dst, size, w)` / `wsetf(dst, size, fmt, ...)` store a wide string into a UTF-8 field, cutting only at a character
boundary (`u8_set` does the same for UTF-8). Code that still calls Windows APIs converts at the call; it can move to
UTF-8 functions as it moves to the core. Wide `printf` functions aren't type-checked, so a thread field passed to `%ls`
must be wrapped in `WT()`.

### The thread's view

What it takes to show a thread lives in `t->view` (`ui/thread_view.h`): the RichEdit control, what it was last drawn
for, the scroll position, the span map from transcript positions to events, and the live draft of the reply being
written. Showing threads (tabs, switching, releasing transcripts) is `ui/thread_switch.c`; `core/thread_ops.c` keeps
creating, deleting, forking and naming them. In `core/`, the view is touched only to save and restore each thread's
scroll position (a UI preference the store persists) and to default a new thread to following the end.
`platform/win32/platform_win32.c` implements it for the app; `platform/posix/platform_posix.c` for native builds, which
is how `git_core`'s unit tests run against real git on Linux (checkpoint, restore, redo, ignored files, history).

The app keeps the parts that touch Windows or the UI (reading files, the thread's state, drawing) and calls these for
the decisions. That's the pattern for the rest of the core: facts in, a decision or a value out.

## Commands (phase 6)

A feature registers its own command-palette commands from its own file, with `CMD()` (`ui/commands.h`): a name (or a
function for a name that changes), a description, a shortcut, when to show it, what to run, and an order. Registration
happens at start-up (a GCC constructor), so the palette doesn't list features: it shows the registered commands that
apply, after "New thread", sorted by order (the first few are the suggestions you see in an empty palette). Adding a
feature with commands touches only the feature's file. 32 commands live with their features this way (loops, the board,
the inbox, insights, routing, project context and settings, the sharpener, recipes, worktrees, batches, compaction,
split view, background processes, the review panel and commit, navigation); the palette keeps the dynamic lists
(threads, new thread per agent, split with a tab, recipes, past messages) and the core actions.

## Plugging in without the core knowing

Three more ways a feature attaches itself, so the core never names it:

- **Chips** above the message box: `offer_set(t, label, fn, data)` shows a feature's own action (CI fixes, project notes).
- **Helper threads** (hidden, read-only, usually on the quick model): the feature that makes one sets
  `sc->scratch_done`, and the session layer calls it when the helper's turn ends (the prompt sharpener, project notes).
- **Events**: a feature can subscribe to the event bus from its own file (project notes and automations listen for
  `EV_TURN_DONE`, the terminal for `EV_CLOSING`).
- **Hooks** where the core hands work over: `g_commit_gate` (in `git/commit.c`) lets a feature look at a commit before it
  runs; the review gate (`features/review_gate.c`) sets it and calls `commit_job_start` when it's done.

## Menu items

The same for menus, with `MENU_ITEM()` (`ui/menus.h`): a feature adds its own items to the settings menu, a project's
right-click menu or the transcript's right-click menu, with a name (or a function), when it shows, when it's enabled,
a tick, and what to run. Each callback gets a `MenuCtx`: the thread, plus the project's folder (a project's menu) or the
event under the mouse and the transcript (the transcript's menu). A menu inserts ranges of orders at its own places, so
the separators stay where they belong (a project's menu: 0-99 after "New thread here with", 100-199 after the first
separator, 200-299 before "Archive"). 16 items live with their features this way: the tray, grouping, undo send, the
sound and model routing (settings); isolated threads, batches, loops, review, commit, allowed commands, project settings
and project context (a project's menu); fix this, bookmark and remember (the transcript's menu).

## The headless server

`src/server/server.c` is a second front end: no window, POSIX only, built natively with `make server`. It uses nothing
from `ui/`, `features/` or Win32: the POSIX platform layer for processes, threads and sockets, `core/http` for requests,
`providers/claude_stream` for the protocol, and the same page (`features/remote_page.h`, a plain C string). It has its
own small thread store (an index and one `.jsonl` per thread). This is what the modularisation was for: the portable
parts are enough to run agents without the Windows app. It runs every agent: Claude Code, Codex, and Grok, OpenCode and
Cursor through ACP, with approvals answered from the page. The desktop app builds its messages with the same protocol cores
(each provider bridges its request-id counter in and out), so every message both front ends send is written once. The
app still parses incoming events itself, because it renders much more (live drafts, usage, models, Cursor's
extensions); moving that onto the cores' events, extended as needed, is the remaining step.

## Chips

A feature can offer an action above the message box with `offer_set(t, label, fn, data)`: a label, what clicking it
does, and data the chip owns (freed when it's replaced). CI fixes (`work/ci_checks.c`) and suggested project notes
(`features/notes_suggest.c`) use it. Hidden helper threads (`scratch_for`) have a `scratch_kind` saying whose job they
are; `core/session.c` hands the finished helper back to that feature.

## Secrets

`pl_protect` / `pl_unprotect` seal a secret (the Linear key, a Telegram bot token) for the current user. On Windows
that's DPAPI (`CryptProtectData`): the sealed text is stored in the settings. On Linux and macOS the secret goes into the
system keyring (`secret-tool`, the Secret Service; `security`, the Keychain) and the settings keep only a reference,
`keyring:<random id>`. The secret reaches the keyring tool through a private temporary file, never a command line, and
with no keyring tool `pl_protect` returns NULL: nothing is ever stored as plain text.

## The terminal client

`src/client/c3.c` is `c3`, a terminal client for `c3code-server`: plain C on `core/http.c` (whose sockets come from the
platform layer), cJSON and the POSIX platform, built with `make client`. It uses only the server's HTTP API, so it's
the first front end with no Windows code at all. Its checks run in `make server-test`.

## Registries for features' own pieces

Besides commands (`CMD`) and menu items (`MENU_ITEM`), a feature registers its settings (`SETTINGS_HOOK(name, save,
load)`: its keys in index.json) and its after-turn step (`AFTER_TURN(name, order, fn)`: run in order until one takes the
turn's chip). Storage and the session layer run what's registered and name no feature; `make layers` keeps it so.

## The TUI

`tui/` is portable: `keys` (VT input bytes to keys, the same on every platform), `screen` (cells, diffed frames), `app`
(the event loop). The terminal itself is `pl_term_*` in the platform layer. `make tui-test` runs `c3 tui` in a
pseudo-terminal and reads it back through `text/vt.c`.

## Plugins

`features/plugins.c` reads `%APPDATA%\c3code\plugins\<name>\plugin.json` (checked by `work/plugin_manifest`) and registers each
command or menu item with the same registries the built-in features use, with a context pointer (`run_ctx`, `when_ctx`,
`ctx`) and `cmd_unregister` / `menu_unregister` so Reload works. A plugin's first run asks for trust, kept by the
manifest's SHA-256.

## Where it's heading

The target is a **portable core** (plain C, UTF-8, no `windows.h`) with two thin layers around it: **platform** (processes,
pipes, files, threads, clipboard, opening URLs: Win32 now, POSIX later) and **UI** (Win32 now). In C, SOLID comes down to:

- **Single responsibility:** one module per job, each with a public header.
- **Open/closed:** a provider interface (a struct of function pointers): a new agent is a new file, not edits to every `switch (provider)`.
- **Liskov:** every provider honours the same contract (start, send, interrupt, answer an approval, set the model, compact), so loops, reviews and the inbox work with any agent.
- **Interface segregation:** small headers (`session.h`, `git.h`, `store.h`, `platform.h`) instead of one shared header.
- **Dependency inversion:** the core reports through an event bus and uses `platform.h`; it never calls the UI or Win32 directly.

The phases (each keeps the app working; the regression suite runs after every step):

1. ~~Safety net: tests/regress/~~ and ~~the split into modules~~ (done).
2. Pure logic into separately compiled modules with headers, built and unit-tested natively on Linux: ~~recipes, allow-list rules, board columns, loop decisions, triage parsing, placeholders~~ (done); ~~the insights maths, the lexers~~ (done); still to do: Markdown producing styled spans (md4c already parses it; the rendering into RichEdit is the part to separate).
3. ~~The platform layer: commands, files, processes, threads and the main loop, clipboard, opening URLs; every process and background job runs on it~~ (done). Left over, to do alongside phase 4: the git code outside `git_core` (status, worktrees, commit, the review data) still builds its commands in wide strings through `gitf`; moving it onto `git_run` makes it portable too.
4. ~~The provider interface and the event bus: the provider table; each provider's own state and module; the event bus, with the providers publishing instead of calling the UI~~ (done).
5. ~~Split the `Thread` struct: the view (`ThreadView`), the live agent (`Session`); UTF-8 for the thread's text~~ (done). Other structs that copy a folder for background work (jobs, loops, processes) still use wide strings; they convert as their code moves into the core.
6. ~~The UI as modules over core APIs: features register their own palette commands and menu items~~ (done).

## Rules

- `core/`, `providers/`, `git/` and `work/` move towards having no `windows.h`; once a module is separately compiled, the Linux build enforces it.
- `ui/` may call into the core, never the reverse (the event bus is how the core says something changed).
- A module's functions and globals carry its prefix (`git_`, `loop_`, `board_`...).
- New code goes in the module it belongs to, not in `app/prelude.c` (which should only shrink).

## Tests

`make test` runs the unit tests for the portable modules natively (no Wine; a few milliseconds).

`tests/regress/run_all.sh` drives the real c3code.exe under Wine and Xvfb against stand-in agents (`tests/fake_*.c`) and checks
what it saved: Claude, Codex and ACP turns, approvals, settings, git checkpoints (with Git for Windows in the Wine prefix), the
Ralph loop, GitHub import on the board, recipes, the allow list, ticket triage, the background processes panel,
interrupting a turn (Claude and Codex), model routing in a staged loop and the prompt sharpener (which creates and
deletes a hidden thread), and a thread with a non-ASCII title in an accented folder. The full run takes about nine
minutes. (The runner sets `LANG=C.UTF-8` so Wine maps non-ASCII file names.) Run it after every change: `./run_all.sh` (or `./run_all.sh t05`).

## The turn engine (engine/turn, roadmap 3d)

One state machine for an agent session, shared by c3code-server and (from 3d-2) the desktop, instead of each keeping its
own. It sits between the parts that were already shared and the parts that stay each front end's own:

    shared already      providers/claude_stream, codex_rpc, acp_rpc (parsing)     platform pl_proc (the process)
    engine/turn         the handshake, a message waiting for the session, lines into events, approvals and their answers,
                        stopping, a turn's end, the process ending
    each front end      a TurnSink: what an event means there (the server: an entry in the conversation and an event on
                        the stream; the desktop: its log, its transcript, its notifications), and the agent's command line

The engine writes nothing itself: lines to the agent go through sink.write, and everything it learns comes out as one of
the sink's events, so it is unit-tested by feeding it recorded agent lines and checking what comes out.

Traces (roadmap 21) are built here for the same reason: with `turn_trace_on`, the engine turns each turn into an
OpenTelemetry span (work/trace: `invoke_agent <agent>`, with an `execute_tool <tool>` child for each tool step, paired by
the agent's ids) from the events it already sees, and hands it to `sink.trace` as one line of OTLP/JSON when the turn
ends (or the process does). The front ends only decide whether, with content or not, and where the line goes (the data
folder's `traces/YYYY-MM-DD.jsonl`, on the desktop and the server alike). The GenAI conventions' attribute names are in
one place, work/trace.c, since the conventions are still marked Development.
