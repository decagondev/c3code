# c3code roadmap, round 3: 20 features for usability

Written down here so the plan survives the conversation that made it. Rounds 1 and 2 (v0.1 to v0.86) are in the
changelog in README.md.

## What this round is for

Research in November 2026 points the same way from several sides:

- Developers' top frustration with AI coding tools is output that is *almost* right, and the debugging that follows
  (Stack Overflow's 2025 survey: 66% and 45%). Trust in AI output is falling while use rises.
- Experienced developers want plans, control and quality, not autonomy; collaboration is the lowest-rated benefit of
  agents.
- The terminal is where serious agent work happens now. The best-loved terminal UIs (Crush, OpenCode) are praised for
  polish, mid-session model switching, themes and session continue / fork / share.
- The big tools converged on rewind (code *and* conversation), agent teams with shared task lists, long-running goals,
  and OS-level sandboxing.

So this round is about **trust, understanding and control**, in every front end, starting with a real terminal UI.

## Design rules (unchanged, extended)

- **One engine, several front ends.** The Win32 desktop, the TUI, the web remote page and `c3` all drive the same
  engine through narrow interfaces. No front end depends on another (dependency inversion).
- **Portable core.** New logic goes in portable modules (`core/`, `work/`, `git/`, `providers/`, `text/`, `tui/`) with a
  header each and unit tests that run natively. `make portable-check` and `make layers` keep it so.
- **Open/closed.** Features register commands, menu items, screens and panes; front ends render what's registered.
- **Interface segregation.** Small engine interfaces (threads, approvals, git/review, models, events), not one big API.
- **Testable without a screen.** Every screen renders to a cell buffer first; tests compare buffers, and end-to-end tests
  drive the TUI in a pseudo-terminal and read it back with c3code's own VT parser (`text/vt.c`).

## The 20 features

Effort: S (a day), M (a few days), L (a week), XL (several weeks, in milestones).

### Stage J: one engine, live, and a real TUI

**1. The TUI: `c3`, full screen, cross-platform (XL).** A keyboard-first terminal UI for Linux, macOS and Windows
(Windows Terminal and the classic console, through their VT mode): a thread sidebar with states; the conversation with
Markdown and syntax colours; a multi-line composer with history; approvals inline; agent and model switching mid-session;
the command palette; a diff viewer and the review flow; split panes; themes; mouse support; resize handling; key hints
on screen. It connects to a local engine (started for you) or a remote c3code-server. Milestones:
  - 1a. *Done (v0.87).* `platform` terminal layer: raw mode, size, key / mouse / resize events (termios on POSIX, the console API on
    Windows); `tui/screen`: a cell buffer with diff rendering, so only changed cells are redrawn.
  - 1b. *Done (v0.88).* `tui/widgets`: list, scroll view, text input, modal, palette, status bar, tabs; `tui/md_term`: Markdown to styled
    cells (md4c + `text/lexer`).
  - 1c. *Done (v0.89).* Screens: threads, conversation, composer, approvals; agent / model / mode switching.
  - 1d. *Done (v0.90).* Diff and review: files, hunks, comments on lines, revert, commit.
  - 1e. Parity. *Done: spending (v0.91), keymaps and F1 (v0.91, v0.98), themes incl. high contrast (v0.99).* Left, each after its
    engine slice: 1e-i loops and races (after 3f), 1e-ii the board (after 3g), 1e-iii plugins' commands (after 3j).

**2. Live events from the engine (M).** *Done in v0.87.* A server-sent events stream (`/api/events`) for thread changes, streaming text,
approvals and status, replacing polling in the TUI, `c3` and the remote page. Built on the existing event bus.

**3. One engine for every front end (XL).** The desktop's thread engine (providers, sessions, checkpoints, loops, spec,
memory, git workflow) and c3code-server's simpler copy converge into one portable engine that both link. The server then
offers everything the desktop can do, so the TUI and the remote page reach parity, and the same thread can be continued
from the desktop, the TUI or a phone. Slices (each one release; see the plan of record for their order):
  - 3a. *Done (v0.90).* Review: `git/review_core` (changes, diffs, revert, commit).
  - 3b. *Done (v0.91).* Spending: the server records turns; `/api/spending`.
  - 3c. *Done (v0.92-v1.00).* Shared logic grown with stages K and L, used by the desktop and the server alike: `work/done_checks`,
    `explain`, `rewind`, `sandbox_policy`, `context_report`, `onboarding`, `focus`.
  - 3d. *Done (v1.03-v1.08).* Sessions: one portable turn engine (start an agent, send, stream, approvals, stop, a turn's end) that the desktop and
    the server both run, instead of the server's own copy. The parsers and the process layer (`pl_proc`) are shared already;
    this is the state machine around them. In three slices (decided at v1.02, before starting, because the desktop's
    providers are ~1,280 lines that drive everything it shows during a turn): 3d-1 the engine, with the server on it;
    3d-2 the desktop's Codex and ACP providers (itself in three: 3d-2a the engine's richer events, 3d-2b Codex, 3d-2c ACP;
    decided at v1.03 after mapping the providers); 3d-3 the desktop's Claude provider and the command lines.
    3d-2b, mapped at v1.04 against the desktop's Codex provider: the engine first gains (i) options when it opens a thread
    (model, approval policy, sandbox, Codex's extra settings, a fork of another thread); (ii) images with a message;
    (iii) the model Codex reports; (iv) requests the front end makes (the model catalogue) and their answers; (v) a turn's
    token usage and its failure message; and, found when reading the desktop's provider closely, (vi) recovery where the
    desktop always has (a resume or a fork that fails starts a new thread and says so; a start that fails says so and
    stops waiting) and (vii) an event when the thread is open (for follow-ups). The desktop keeps what's its own (how
    items look, live streaming of the reply, token figures, compactions), read from the same lines the engine passes
    through. Then the desktop's Codex provider runs on the engine, the old code goes, and the
    desktop's Codex tests (t02, t13, t16, t30's Codex parts...) pass unchanged.
    3d-2c, mapped at v1.05 against the desktop's ACP provider (providers/acp.c, acp_cursor.c; all seven ACP agents):
    the engine first gains (i) the agent's requests it doesn't own (Cursor's questions, its to-dos) passed to the front
    end, which answers them through the engine; (ii) the front end's own requests (a model or a mode) and their answers,
    for ACP too; (iii) recovery as the desktop has it (a start or a sign-in that fails says so and stops waiting; a
    session that can't be reopened starts a new one and says so; one that can't be opened says so); (iv) the session-open
    event for ACP (the desktop then applies your model and mode, and sends what waited); (v) a session's history, replayed
    as it reopens, marked so it isn't shown twice; (vi) images in a prompt; (vii) a turn's end with its stop reason and
    error; and, found reading acp_begin and the permission UI closely, (viii) the project's MCP servers in the session
    (the server too, which never sent them), (ix) "this agent can't reopen earlier sessions" said, (x) whether an
    approval is a command (the allow list applies to those), (xi) whether the agent takes images, (xii) "always" when
    there's no "allow once". Then the same switch as Codex's: presentation split out, the engine's path behind a setting
    and a mark, the ACP tests on it, the default, the old code gone.
    3d-3b, mapped at v1.07 against the desktop's Claude provider: Claude's protocol is thin (no handshake; the session
    from its first line; a turn ends with a result), and nearly all of providers/claude.c is the desktop's own (logging
    its raw lines, which the history is replayed from; live streaming; accounting; the interrupt's bookkeeping). The
    engine gains (i) images with a message, in Claude's format, and (ii) the interrupt's id, exposed (the desktop marks an
    interrupted turn by it). Then the switch: on_live_line fed from the engine's raw callback, unchanged.
  - 3e. *Done (v1.09).* Checkpoints and undo. Mapped at v1.08 (step 5): the implementation is already one (git/git_core's
    git_checkpoint and git_restore, which the desktop's ckpt_create and ckpt_restore only wrap, and the server calls);
    what differs is what's built on it. So 3e is parity: (a) a turn's change summary ("1 file changed, +1 -2"), portable,
    so the server records it as the desktop does; (b) undoing and redoing a turn on the server (it can only rewind); (c)
    the same in c3 tui (it asks first).
  - 3f. Loops and races in the engine; then the TUI gets them (1e-i).
  - 3g. The board and batches in the engine; then the TUI gets the board (1e-ii).
  - 3h. The spec and memory in the engine.
  - 3i. The git workflow (worktrees, commits, pull requests) in the engine.
  - 3j. Plugins' commands over the engine; then the TUI gets them (1e-iii).

### Stage K: trust and verification

**4. A definition of done (M).** *Done (v0.92): desktop, server and TUI.* Per project: the checks that make a turn "done" (tests, lint, type check, build, a
screenshot). They run after each turn; the thread shows ✓ or ✗ with the failing output, and can hand failures back to the
agent automatically a set number of times before asking you.

**5. Explain this change (M).** *Done (v0.93): grounded in git, the turn's edits and the agent's words; desktop, server, TUI.* For every turn: a plain-language, per-file explanation of what changed and why, linked
to the diff, with the risky parts flagged first; "walk me through it" steps through a change hunk by hunk.

**6. Rewind to any message (M).** *Done (v0.94): desktop, server, TUI.* Right-click any message: put the files back as they were there, and fork the
conversation from that point. Threads that branch show as a small tree. Builds on checkpoints and replay.

**7. Sandboxed runs (L).** *Done (v0.95): each agent's own OS-level sandbox, configured from a project policy; none said plainly; strict refuses.* Run an agent with limits: only its project folder writable, no network unless allowed, a
restricted token and a job object on Windows; namespaces or a container on Linux. A per-project policy, shown plainly.

**8. Context inspector (M).** *Done (v0.96): what c3code can know, and plainly what it can't.* What's in the agent's context right now: AGENTS.md and memory, attached files, MCP tools,
the conversation, with a token count for each. Pin, drop or summarise parts; see which instructions are in effect.

### Stage L: flow and usability

**9. First run and help (M).** *Done (v0.97): the welcome, safe first tasks, F1 from the command registry.* A guided first run (find installed agents with the doctor, sign in, pick a project, a
sample task), helpful empty states everywhere, and contextual "what can I do here?" help with the keys to do it.

**10. Keymaps (M).** *Done (v0.98): one keys.json for the desktop and c3 tui; any command can have a key.* Every action rebindable through one keymap file shared by the desktop and the TUI, an on-screen
shortcut overlay, and optional Vim-style navigation.

**11. Accessibility (L).** *Done (v0.99): high contrast (system colours, WCAG AA), visible focus, the TUI's contrast theme. Not done: screen-reader support for the custom-drawn lists, which needs UI Automation providers.* Screen-reader names and roles for c3code's custom controls (UI Automation), high-contrast
and colour-blind-safe themes, keyboard focus everywhere, scalable fonts, less motion.

**12. A focus view (M).** *Done (v1.00): Everything that needs you, in one ordered list; quiet hours and a digest.* One screen for everything that needs you across all threads and projects (approvals,
questions, failed checks, reviews waiting), ordered by priority and age, with do-not-disturb hours and a digest.

**13. Outline for long threads (M).** *Done (v1.01).* An automatic outline of a long conversation (requests, decisions, results) to
jump through; tool noise folded away; search within the thread with highlights.

**14. Natural-language commands (M).** *Done (v1.02).* The palette understands requests like "switch to codex", "new worktree thread
for the login bug" or "show me what failed": rules first, a quick model only when the rules don't match.

### Stage M: working with others

**15. Shared threads (L).** Publish a thread to a c3code-server your team uses: teammates watch it live, comment, and
(if you allow) answer approvals or take it over. Needs features 2 and 3.

**16. Team packs (M).** A shareable bundle of AGENTS.md rules, recipes, plugins, routing and MCP servers, imported from
a git repository or a URL, versioned, and kept up to date.

**17. Handoff notes (S).** One action writes a handoff for a teammate (or yourself next week): what was done, the
decisions, open questions, the next steps, with links to the threads and commits.

### Stage N: bigger work, safely

**18. Agent teams across agents (L).** One goal split into tasks with dependencies, assigned to different agents (Claude
for the refactor, Codex for the tests...), each in its own worktree, with a live task graph and merges at the end.
Unifies batches, races and "after" dependencies.

**19. Goals (L).** A long-running objective (hours or days) iterating against the definition of done, with budget and
time caps, checkpoints, milestone reports, and resuming after a restart. Builds on loops.

**20. Local and private models (M).** Run with local models (Ollama, LM Studio, any OpenAI-compatible endpoint) through
the agents that support them; a per-project privacy policy ("never send this repository to a cloud model") that c3code
enforces when you pick an agent or model.

### Stage O: visibility (added at v1.04, by request; after stage N)

Seeing what agents did, step by step, in the tools teams already use (LangSmith, Langfuse...), self-hosted, or in
c3code itself. Researched at v1.04: Langfuse and LangSmith both take OpenTelemetry (OTLP over HTTP): Langfuse at
`<host>/api/public/otel` with Basic auth (public key : secret key), cloud and self-hosted alike; LangSmith at
`https://api.smith.langchain.com/otel` (self-hosted: `<host>/api/v1/otel`) with an `x-api-key` header and an optional
`Langsmith-Project` one. Any OTLP/HTTP collector (the OpenTelemetry Collector, Jaeger, Grafana...) takes the same. The
OpenTelemetry GenAI conventions give agents a vocabulary (`invoke_agent` with `execute_tool` children, `gen_ai.*`
attributes, token usage), but they are still marked Development, unreleased: c3code maps to them in one place, to follow
them as they settle.

**21. Traces from what c3code knows (M).** Each turn becomes an `invoke_agent` span (the agent, the model, tokens, cost,
how it ended), each tool step an `execute_tool` child (its name, status, duration), from the engine's events, so the
desktop and the server emit the same. Prompts, outputs and tool arguments are left out unless you turn them on (they can
hold code and secrets). Portable (`work/trace`), unit-tested against the conventions' shapes.

**22. Export to the tools you use (M).** One OTLP/HTTP exporter, batched, retried, queued on disk when offline, with a
dropdown of destinations: Langfuse (cloud, its regions, or self-hosted), LangSmith (cloud, EU, or self-hosted; a project),
any OpenTelemetry collector (a URL and headers), or off. Keys go in the system's keyring, as c3code's other secrets do.
"Send a test trace" says plainly whether it arrived. Per project or for everything.

**23. A built-in trace viewer (M).** For anyone who doesn't want another service: the same spans in c3code, a timeline of
each turn and its steps with durations, tokens, cost and failures, filtered by agent, project or day; on the desktop, in
c3 tui and on the remote page (the server serves them). Nothing leaves the machine.

**24. Running a tracing tool locally (S).** For a self-hosted tool on your own machine: what it takes (Langfuse's Docker
setup, for instance), a check that it's reachable, and the right preset filled in. c3code doesn't install it for you.

### Stage P: plain, precise language (added at v1.04, by request; after stage O)

A mode that holds what goes to the agents, and the prose they write back, to the core of ASD-STE100 Simplified Technical
English, the aerospace standard for text that a reader cannot misread. Researched at v1.04:

- The standard: Issue 9 (January 2025), now an international standard: 53 writing rules in 9 sections and a dictionary of
  about 900 approved words, each with one meaning. Its best-known rules: at most 20 words a sentence for instructions and
  25 for descriptions, one instruction a sentence, active voice, at most 6 sentences a paragraph, noun clusters of at most
  3 words, nothing left out (articles, verbs) to make text shorter.
- Licensing: free to obtain, not free to redistribute. c3code ships neither the dictionary nor the rules' text: it
  paraphrases the rules it uses, links to the official copy (asd-ste100.org), and can use a copy you point it to.
- What prompting can and can't do: models keep local rules (sentence length, one instruction a sentence, active voice);
  rules over a whole text ("one meaning per word, throughout") don't survive as instructions, and need checking.
- Too many rules backfire: in a 2026 study, every model tested failed to follow all of its instructions once there were
  80 of them. So the mode prompts with a short list of the highest-value rules (the "80%"), not all 53.
- Whether it helps reasoning: one preliminary study found more formal, concrete prompts went with fewer hallucinations;
  readability alone was inconclusive. There's no direct evidence for STE itself, so stage P measures it (27).

**25. The mode (M).** Off, light, standard (about 80% of STE) or strict, for a project or a thread. It applies to what
c3code sends the agents (your task, and its own messages: a definition of done's failures, a review request, a rewind's
context), as a short block of paraphrased rules, and to the prose the agents write back (plans, summaries, explanations,
commit messages), never to code. "Tighten this to STE" rewrites a request before it goes, for you to check, as
Sharpen does today.

**26. A checker (M).** Portable (`work/ste_check`), deterministic, no model: sentence length by kind (procedure or
description), more than one instruction in a sentence, passive voice, noun clusters, long paragraphs, vague words (a list
of c3code's own, not the STE dictionary), and, with a copy of the dictionary you provide, words outside it. It marks what
breaks a rule, and, in standard or strict, can hand the worst sentences back to the agent to rewrite, as the definition of
done hands back failures, at most a few times.

**27. Does it help? (S).** The same task with the mode on and off, side by side (races), compared on what c3code already
measures: the definition of done, the turns and cost it took, what the explanation flags, how the checker scores it. A
report you can trust or dismiss, not a claim.

## Plan of record

*Decided at v1.00 (option B), after the order drifted: from v0.91, stages K and L were built before stage J was finished,
which wasn't written down here. This section is now the order, and the rules below keep it so.*

Why this order: features 13, 14, 16, 17 and 20 don't need the shared engine; 1e (TUI parity) and 15 (shared threads)
do, and 18 (agent teams) and 19 (goals) build on loops and the board. So stage L finishes first (13, 14), then stage J is
closed as a milestone of its own (feature 3's remaining slices, each followed by the TUI parity it unlocks), and only then
stages M and N.

| Step | Release | Work | Needs |
|---|---|---|---|
| 1 | v1.00 | 12. Everything that needs you; quiet hours | - |
| 2 | v1.01 | 13. Outline for long threads | - |
| 3 | v1.02 | 14. Natural-language commands | - |
| 4a | v1.03 | 3d-1. A portable turn engine (start, send, lines into events, approvals, stop, a turn's end; Claude, Codex, ACP); c3code-server runs on it | - |
| 4b-1 | v1.04 | 3d-2a. The engine's events grow to what the desktop shows: tool steps with their id, kind, output or diff, and progress; the agent's thinking; its plan; its modes and options; and a way through for requests the engine doesn't own. The server and c3 tui show the plans and diffs too | 3d-1 |
| 4b-2 | v1.05 | 3d-2b. The desktop's Codex provider runs on the engine | 3d-2a |
| 4b-3 | v1.06 | 3d-2c. The desktop's ACP provider runs on the engine | 3d-2a |
| 4c-1 | v1.07 | 3d-3a. Each agent's command line built in one place (Claude, Codex, the ACP agents), from one set of options, for the desktop and the server (which gains the model, the effort and the project's MCP servers) | 3d-2a |
| 4c-2 | v1.08 | 3d-3b. The desktop's Claude provider runs on the engine | 3d-3a |
| 5 | v1.09 | 3e. Checkpoints and undo | 3d |
| 6a | v1.10 | 3f-1a. Loops' core, portable (the state machine, the five kinds' prompts, the limits, the check and the "did anything change?" fingerprint, saving them), the desktop's loops on it | 3d |
| 6b | v1.11 | 3f-1b. Loops on c3code-server (start, pause, resume, stop, the list), and c3 tui's Loops view (1e-i, loops) | 3f-1a |
| 6c-1 | v1.12 | 3f-2a. Races' core, portable (each attempt's change stats, the judge's prompt, reading its verdict, the winner's commit message), the desktop's races on it | 3f-1b |
| B1 | v1.13 | *Done.* Bugs from real use: the main window repainted only the new strip on a resize, leaving the top bar's and status bar's old pixels behind (now it repaints all of itself); the agent dropdown cut "OpenCode" short. Not reproduced on v1.12: tables shown raw; Codex not found after its new installer | - |
| 6c-2a | v1.14 | *Done.* 3f-2b-1. Worktrees, portable (create, merge back, remove: the git core), the desktop's on them, and worktree threads on c3code-server (built once at v1.12, lost to an environment reset before release: redone) | 3f-2a |
| 6c-2b | v1.15 | *Done.* 3f-2b-2. Races on c3code-server (attempts in worktrees, the judge, the winner picked and merged) and c3 tui's Races view (1e-i, races) | 3f-2b-1 |
| 7a | v1.16 | *Done.* 3g-1. The board's core, portable: the backlog (add, edit, remove, start; imported issues not twice), the cards and their columns (by project, the recent Done ones), and the task batch (which task starts next, when it's finished, saving it, coming back held after a restart); the desktop's board and batches on it | 3d |
| 7b | v1.17 | *Done.* 3g-2. The board and batches on c3code-server (the cards, the backlog, moving a card, a batch run N at a time) and c3 tui's Board view (1e-ii) | 3g-1 |
| 8 | v1.18 | *Done.* 3h. The spec and memory | 3d |
| 9 | v1.19 | *Done.* 3i. The git workflow (worktrees were 3f-2b-1: this is commits, pushes, pull requests; the review gate stays the desktop's for now: it asks with a dialog, and moves when stage N's web UI can ask) | 3d, 3e |
| 10 | v1.20 | *Done.* 3j. Plugins' commands, then 1e-iii in the TUI | 3d |
| - | - | *Stage J is closed here: features 1 and 3 done.* | |
| 11a | v1.21 | *Done.* 15a. The team server: people (each with their own token and name; who sent, commented or answered, on every entry), each thread's sharing (private, or the team can watch, comment, answer approvals, or take control: the server enforces it), comments (the owner can pass one to the agent); in c3 tui: share a thread, comment, see who said what | stage J |
| 11b | v1.22 | *Done.* 15b. A desktop thread published to the team server: mirrored live, teammates' comments and approval answers back to the desktop, take over (a teammate continues it on the server) | 15a |
| 12a | v1.23 | *Done.* 16a. Team packs on the desktop: a pack (a git repository or a folder: pack.json, and any of AGENTS.md, recipes.md, plugins/, routing.json, mcp.json) added after seeing what it brings; its recipes, plugins, routing and MCP servers in use; its rules in a project's AGENTS.md when you choose; checked for a newer version daily, updated and applied again (work/pack_core: portable) | - |
| 12b | v1.24 | *Done.* 16b. Team packs on c3code-server (its owner's: plugins, MCP servers, rules) and in c3 tui | 16a |
| 13 | v1.25 | *Done.* 17. Handoff notes: one action writes a handoff of a thread (what was done, decisions, open questions, next steps; links to the threads and commits) on the desktop, c3code-server and c3 tui (work/handoff_core: portable) | - |
| 14a | v1.26 | *Done.* 18a. Agent teams' core, portable (the plan: tasks with an agent each and what each waits for, from a planner agent or written by hand, checked for unknown steps and loops; which task starts next; a task's work landing on the team's branch, which the tasks after it start from; what a failure stops; the live graph; saving it, coming back held), and agent teams on the desktop (plan, review, run in worktrees, the graph window, the merge at the end) | 3f, 3g |
| 14b | v1.27 | *Done.* 18b. Agent teams on c3code-server and in c3 tui | 18a |
| 14c | v1.28 | *Done.* 18c. One scheduler: work/sched_core (portable) holds the rules of work that waits for other work (what may start, what room there is, what a failure stops, when it's all settled, what a queued message does when the thread it waits for ends); the agent team's tasks and the task batch's are its nodes, and "after" (the desktop's queued message) asks it. A race can be a team's step ("agent: claude, codex": each tries it in its own worktree, the judge picks, the winner lands), on the desktop and c3code-server, shown in c3 tui | 18a, 18b |
| 15a | v1.29 | *Done.* 19a. Goals' core, portable (the goal's journal from each turn's PROGRESS and MILESTONE lines, carried into every prompt so a fresh session knows where it stands; the definition of done as its check; a checkpoint each iteration (a commit on the goal's own branch) and going back to one; the milestone report; budget and time caps; saving it, and going on after a restart), a goal as a kind of loop (work/loop_core), and goals on the desktop (the Goal dialog, its own worktree, the report, Go back to a checkpoint) | 3f, 4 |
| 15b | v1.30 | *Done.* 19b. Goals on c3code-server and in c3 tui | 19a |
| 16a | v1.31 | *Done.* 20a. Local models' core, portable (the endpoints: Ollama, LM Studio, any OpenAI-compatible one; the models one offers; which agents can use one, and how each is pointed at it: Claude through its Anthropic-compatible endpoint, Codex as a provider of its own, Qwen Code and Goose through their settings; what's local (this machine, the private network, the hosts you name)), the privacy policy (.c3code/privacy.json: "local-only", and the local model to use), enforced where an agent starts (helpers too) and said where you pick one, and both on the desktop (Local models..., a thread on a local model) | 3d |
| 16b | v1.32 | *Done.* 20b. Local models and the privacy policy on c3code-server and in c3 tui | 20a |
| - | - | *Stage O, added at v1.04 by request: after stage N, so it builds on the finished engine.* | |
| 17 | v1.33 | *Done.* 21. Traces from what c3code knows: each turn an `invoke_agent` span (the agent, its provider, the model, tokens, cost, how it ended) with an `execute_tool` child per tool step (its name, id, kind, status, how long), built by the turn engine (work/trace, portable), so the desktop and c3code-server record the same, in the data folder's traces as OTLP/JSON; prompts, outputs and tool arguments only if you turn them on; the switches on the desktop, the server (the owner's) and in c3 tui | 3d |
| 18a | v1.34 | *Done.* 22a. Export's core, portable (the destinations: Langfuse's regions or your own, LangSmith's regions or your own and a project, any OpenTelemetry collector with its headers, or off; for everything or per project; the spans as OTLP protobuf, which every OTLP/HTTP receiver takes; batches read from the trace files where the last one sent ended, so what wasn't sent waits on disk; retries with backoff, and what isn't worth retrying said; the test trace and whether it arrived), and export on the desktop (its keys sealed as its other secrets are) | 21 |
| 18b | v1.35 | *Done.* 22b. Export on c3code-server (the owner's) and in c3 tui | 22a |
| 19a | v1.36 | *Done.* 23a. The trace viewer's core, portable (the recorded turns read from the trace files, newest first: each with its agent, model, project, thread, when, how long, tokens, cost, how it ended, and its steps; filtered by agent, project, day, or only what failed; the totals; a turn's timeline), and the viewer on the desktop (Traces: open the viewer) | 21 |
| 19b | v1.37 | *Done.* 23b. The viewer on c3code-server (it serves the turns, the owner's), on its remote page, and in c3 tui | 23a |
| 20 | v1.38 | *Done.* 24. Running a tracing tool locally: Langfuse (Docker Compose), Jaeger and Arize Phoenix (a Docker command each): what it takes and how to start it, a check that it's running, and the export preset filled in (Langfuse's keys asked); on the desktop, c3code-server (the owner's) and c3 tui. c3code doesn't install them | 22 |
| - | - | *Stage P, added at v1.04 by request: after stage O.* | |
| 21a | v1.39 | *Done.* 25a. The plain-language mode's core, portable (the levels: off, light, standard, strict; the rules, paraphrased, a short block for each level; when the block goes and when a one-line reminder does; a project's level in .c3code/language.json, a thread's own over it; the prompt that tightens a request), and the mode on the desktop: everything c3code sends a thread's agent (your task and c3code's own messages; not its hidden helpers, whose answers c3code reads), and "Tighten this to STE" | - |
| 21b | v1.40 | *Done.* 25b. The mode on c3code-server and in c3 tui | 25a |
| 22a | v1.41 | *Done.* 26a. The checker's core, portable (work/ste_check: code left out; sentences and paragraphs; sentence length by kind, more than one instruction, the passive, noun clusters, long paragraphs, vague words, contractions in strict, and words outside a dictionary you provide; a score; the worst sentences, and the message that hands them back), and on the desktop: check the last reply, a score after each turn, the worst sentences handed back (at most twice a request) when you turn that on, your dictionary | 25 |
| 22b | v1.42 | *Done.* 26b. The checker on c3code-server and in c3 tui | 26a |
| 23a | v1.43 | *Done.* 27a. Does it help? The trial's core, portable (two sides of one task, the mode off and on, compared: the definition of done, the turns and cost, what the explanation's risk rules flag in the change, the checker's score of the last reply, its length, the change's size; a report that says what differs and what doesn't, on this one task, and no more), and the trial on the desktop (two worktree threads on the same agent, the report in the thread you started it from when both have settled) | 25, 26 |
| 23b | v1.44 | *Done.* 27b. The trial on c3code-server and in c3 tui | 27a |
| | | *Round 4, closing what's open (written at v1.44, before its work; see "Round 4" below)* | |
| 24a | v1.45 | *Done.* 28a. The review gate's core, portable (work/review_gate: the reviewer's prompt from the diff, the new files and AGENTS.md; reading its verdict and findings, narration before it included; what's left for you to decide; the message that sends the findings to the agent), and the desktop's gate on it | - |
| 24b | v1.46 | *Done.* 28b. The gate on c3code-server (a project's switch, the owner's; the commit waits for the review; on changes asked for, or no verdict, it waits for you: commit anyway, send the findings to the agent, or neither, answered over the API and listed with what needs you) and in c3 tui | 28a |
| 25 | v1.47 | *Done.* 29. Nothing lost on a restart: on c3code-server, races, every kind of loop, plain trials and the review gate's question are saved and come back after a restart, held where they were running (as agent teams and batches already do; a goal still goes on by itself, as since v1.27), for you to go on with, from the API and c3 tui | - |
| 26a | v1.48 | *Done.* 30a. Screen readers, part one: the main window's custom-drawn lists (the thread list, the conversation, the palette) give names, roles, states and focus through Active Accessibility (IAccessible on WM_GETOBJECT), which Windows' UI Automation passes on to Narrator, NVDA and JAWS; announcements for what changes (a turn ended, an approval waits) | - |
| 26b | v1.49 | *Done.* 30b. Screen readers, part two: the other custom-drawn windows (the board, the loops board, the batch board, the inbox, the trace viewer, the review panel) on 30a's provider. *Widened at v1.48, before the work:* a survey found eight more owner-drawn lists (races, pull requests, processes, replay, the outline, the changes overview, automations, triage results), the slash-command popup and the spending chart; the lists cost a few lines each on the same provider, so they're in this step; the chart is read as a list of its bars. The terminal's grid is left out: a screen reader reads a terminal as a document, which needs a text provider, not a list (a known open item) | 30a |
| 27 | v1.50 | *Done.* 31. The TUI test's rewind check: run it until it fails or 100 runs pass; on a failure, the evidence trap's record finds the cause and it's fixed; on 100 passes, it's closed as not reproducible, the trap left armed | - |
| | | *Round 5, what the agents tell us, and screen readers finished (written at v1.50, before its work; see "Round 5" below)* | |
| 28 | v1.51 | *Done.* 32. When an agent fails, say why: a turn whose agent exits before its reply says how it ended (its exit code and the last lines it wrote to stderr), not only "the agent stopped"; Claude Code's sign-in expiry (`claude auth status`'s loginExpiresAt, since 2.1.318) warned of before it runs out, in the doctor and as something that needs you. On the desktop, c3code-server and c3 tui | - |
| 29 | v1.52 | *Done.* 33. The remote page goes on with what a restart held: its races and plain trials, listed, with "go on" (the API already has it since v1.47). *Widened at v1.51:* GET /api/held lists them (the API had no list of trials); the page shows the sign-in notice too | - |
| 30 | v1.53 | *Done.* 34. Screen readers, the terminal: a UI Automation provider for the terminal's grid with the text pattern (IRawElementProviderSimple and ITextProvider, in plain C, on WM_GETOBJECT's UiaRootObjectId), so a screen reader reads it as a document, line by line, with the caret | - |
| 31 | v1.54 | *Done.* 35. Screen readers, on Windows: the probes (Active Accessibility, and a UI Automation one for 34) run on Windows 10 or 11 against the real c3code.exe, not Wine; what differs is fixed | 34 |
| | | *Round 6, Claude asks you (written at v1.54, before its work; see "Round 6" below)* | |
| 32a | v1.55 | *Done.* 36a. Claude's approvals, the core and the desktop: Claude Code started with `--permission-prompt-tool stdio`, its `can_use_tool` requests read and answered (allow with the input, always with its suggested rules unless it says not to, deny with why) in providers/claude_stream and engine/turn; on the desktop, the approval bar and everything that needs you, as Codex's and the ACP agents' are; a request it withdraws (control_cancel_request) taken away | - |
| 32b | v1.56 | *Done.* 36b. Claude's approvals on c3code-server (as something that needs you; answered over the API and the remote page) and in c3 tui | 32a |
| 33 | v1.57 | *Done.* 37. Auto mode for Claude: the mode pickers offer it (a classifier reviews each action), and what the classifier sends you says so ("the classifier asks: ...") | 32b |
| 34a | v1.58 | *Done.* 38a. When an MCP server asks you, the core and the desktop: Claude Code's `elicitation` requests read (providers/claude_stream), the form built from the schema's top level and checked, the answer made (work/mcp_ask, portable), the engine's own question (engine/turn); on the desktop, a form (text, numbers, yes or no, a choice; what's required) or a link (shown and copied, never opened by c3code), answered accept, decline or cancel | 32b |
| 34b | v1.59 | *Done.* 38b. The same on c3code-server (as something that needs you; answered over the API and on the remote page) and in c3 tui | 34a |
| | | *Round 7, Claude's questions and plans (written at v1.59, before its work; see "Round 7" below)* | |
| 35a | v1.60 | *Done.* 39a. Claude's questions, the core and the desktop: a `can_use_tool` for AskUserQuestion read as a question, not an approval (1 to 4 questions, each 2 to 4 choices with what each means, one or several, or your own words), its form made by work/mcp_ask (several choices; your own answer) and its answer sent back as Claude Code takes it (allow, with the questions and `answers`); on the desktop, the question's window, which is the MCP server's, and both kinds of question listed in everything that needs you (38's open item) | - |
| 35b | v1.61 | *Done.* 39b. The same on c3code-server (`ask` in the thread, now with its kind; answered over POST /api/ask/answer and on the remote page) and in c3 tui | 35a |
| 36a | v1.62 | *Done.* 40a. Claude's plan, to approve, the core and the desktop: ExitPlanMode read as a plan (providers/claude_stream: its `plan`; the suggested mode from its `setMode`), an approval that is a plan (engine/turn), a deny that carries your words (`turn_answer_why`), and Claude Code's mode as it says it (`system` `status`'s `permissionMode`); on the desktop, the plan in the thread in full, Approve, Approve then the suggested mode, and Keep planning (what you've typed in the message box goes with it); the mode picker follows | 35b |
| 36b | v1.63 | *Done.* 40b. The same on c3code-server (the approval's `plan` and its suggested mode; POST /api/approve takes your words with a deny; the thread's mode), the remote page and c3 tui | 36a |
| 37 | v1.64 | *Done.* 41. The desktop's traces say how an agent ended (32's open item): a turn whose agent exits early is written as a trace, with the exit message as its error, as c3code-server's are (at v1.63: the fix stays in the thread, as the server's does) | - |
| | | *Round 8, what the agents say while they work (written at v1.64, before its work; see "Round 8" below)* | |
| 38a | v1.65 | *Done.* 42a. Limits and retries, the core and the desktop: Claude's `rate_limit_event` and `api_retry`, Codex's `account/rateLimits/updated` and `error` with `willRetry`, read by work/agent_limits (portable) and engine/turn; on the desktop, a warning said once, a limit reached as something that needs you with when it resets, retries on the thread's working line | 37 |
| 38b | v1.66 | *Done.* 42b. The same on c3code-server (limits in the API, as something that needs you), the remote page and c3 tui | 38a |
| 39a | v1.67 | *Done.* 43a. What was refused or switched, the core and the desktop: Claude's `permission_denied`, `model_refusal_fallback`, `informational` and `session_writes_lost`; Codex's `model/rerouted`, `warning` and `deprecationNotice`; in the thread, the trace and what needs you | 38b |
| 39b | v1.68 | *Done.* 43b. The same on c3code-server, the remote page and c3 tui | 39a |
| 40a | v1.69 | *Done.* 44a. Work that outlives the turn, the core and the desktop: Claude's `task_started`, `task_progress` and `task_notification` followed across turns; listed under the thread, their end said | 39b |
| 40b | v1.70 | *Done.* 44b. The same on c3code-server, the remote page and c3 tui | 40a |
| | | *Round 9, what the agents set up, and what they plan (written at v1.70, before its work; see "Round 9" below)* | |
| 41a | v1.71 | *Done.* 45a. MCP servers that didn't start, the core and the desktop: Claude Code's `init` (each server's status) and Codex's `mcpServer/startupStatus/updated`, read by work/mcp_status (portable); a failed one, or one that needs signing in, said once in the thread with what fixes it, and in everything that needs you | 40b |
| 41b | v1.72 | *Done.* 45b. The same on c3code-server, the remote page and c3 tui | 41a |
| 42a | v1.73 | *Done.* 46a. Codex's plan, the core and the desktop: `turn/plan/updated` as the engine's `plan` (the checklist), why it changed said | 41b |
| 42b | v1.74 | *Done.* 46b. The same on c3code-server, the remote page and c3 tui | 42a |
| 43a | v1.75 | *Done.* 47a. Hooks that failed or blocked, the core and the desktop: Claude Code with `--include-hook-events`; its `hook_response` and Codex's `hook/completed`, when one failed or blocked, said in the thread | 42b |
| 43b | v1.76 | *Done.* 47b. The same on c3code-server, the remote page and c3 tui | 43a |
| | | *Round 10, the agents' own commands, and what they recall (written at v1.76, before its work; see "Round 10" below)* | |
| 44a | v1.77 | *Done.* 48a. The agents' commands and skills, the core and the desktop: Claude Code's `initialize` reply and `commands_changed`, Codex's `skills/list` and `skills/changed`, read by work/agent_commands (portable); in the "/" menu with their descriptions; a local command's answer said | 43b |
| 44b | v1.78 | *Done.* 48b. The same on c3code-server, the remote page and c3 tui | 44a |
| 44c | v1.79 | *Done.* 51. Agents that are signed out, and agents installed with npm (a fix, from the owner's report; see "Fix at v1.79" below): the doctor and the daily sign-in check find an npm install; the doctor asks Codex whether it is signed in; an agent that is signed out says so, with how to sign in | 44b |
| 45a | v1.80 | *Done.* 49a and 50a, together (see the note below): a conversation that starts again (`conversation_reset` said, and the thread following it), what Claude Code recalled (`memory_recall` said) and sign-ins that finished (`elicitation_complete` closes the link question), the core and the desktop | 44b |
| 45b | v1.81 | *Done.* 49b and 50b, together: the same on c3code-server, the remote page and c3 tui | 45a |
| | | *Round 11, signing the agents in, and what their accounts say (written at v1.80, before its work; see "Round 11" below)* | |
| 46a | v1.82 | *Done.* 53a. Why Claude Code failed, and which account, the core and the desktop: its `error` codes, each with its fix; `credential_expires_at` for the sign-in warning; the account from `initialize` and Codex's `account/read`, said in the thread as its session starts, and in the doctor | 45b |
| 46b | v1.83 | *Done.* 53b. The same on c3code-server, the remote page and c3 tui | 46a |
| 47a | v1.84 | *Done.* 52a. Signing in from c3code, the core and the desktop: "Sign in" where c3code says an agent is signed out; Claude Code through `claude_authenticate` (its link opened), Codex through `account/login/start`, the ACP agents through `authenticate` or their sign-in command | 46b |
| 47b | v1.85 | *Done.* 52b. The same on c3code-server (Claude Code's link shown and its code pasted back; Codex's device code), the remote page and c3 tui | 47a |
| | | *Round 12, what the agents let c3code do for you mid-session (written at v1.85, before its work; see "Round 12" below)* | |
| 48a | v1.86 | *Done.* 56a. One background task stopped, the core and the desktop: `stop_task` from each task in the thread; `perTaskStopAffordance` declared | 47b |
| 48b | v1.87 | *Done.* 56b. The same on c3code-server, the remote page and c3 tui | 48a |
| 49a | v1.88 | *Done.* 55a. A model or an effort switched in place, the core and the desktop: `set_model` and `update_settings` in a running Claude session, refusals said with their fix | 48b |
| 49b | v1.89 | *Done.* 55b. The same on c3code-server and c3 tui | 49a |
| 50a | v1.90 | *Done.* 54a. MCP servers signed in, started again or turned off, the core and the desktop: Claude Code's `mcp_authenticate`, `mcp_reconnect`, `mcp_toggle`; Codex's `mcpServer/oauth/login`, `config/mcpServer/reload` | 49b |
| 50b | v1.91 | *Done.* 54b. The same on c3code-server (the link shown, not opened), the remote page and c3 tui | 50a |
| | | *Round 13, what c3code asks the agents for you (written at v1.91, before its work; see "Round 13" below)* | |
| 51a | v1.92 | *Done.* 57a. The mode switched in place, the core and the desktop: Claude Code's `set_permission_mode`; Codex's `approvalPolicy` and `sandboxPolicy` on its next turn; the mode picker no longer locked while a session runs | 50b |
| 51b | v1.93 | *Done.* 57b. The same on c3code-server, the remote page and c3 tui | 51a |
| 52a | v1.94 | *Done.* 60a. A background task's output, the core and the desktop: Claude Code's `get_task_output`, from the task under the thread | 51b |
| 52b | v1.95 | *Done.* 60b. The same on c3code-server, the remote page and c3 tui | 52a |
| 53a | v1.96 | *Done.* 59a. What's in the context, from Claude Code, the core and the desktop: `get_context_usage` (`summary`) in "What's in the context?" | 52b |
| 53b | v1.97 | *Done.* 59b. The same on c3code-server, the remote page and c3 tui | 53a |
| 54a | v1.98 | *Done.* 58a. How much of your plan is used, the core and the desktop: Claude Code's `get_usage` and Codex's `account/rateLimits/read`, asked when you look (Spending, the agent doctor) | 53b |
| 54b | v1.99 | *Done.* 58b. The same on c3code-server, the remote page and c3 tui | 54a |
| | | *Round 14, the agents' own words and steering a turn (written at v1.99, before its work; see "Round 14" below; done at v2.05)* | |
| 55a | v2.00 | *Done.* 63a. The agents' warnings about their own setup, the core and the desktop: Codex's `configWarning`, `windows/worldWritableWarning` and `guardianWarning`; Claude Code's `notification` messages | 54b |
| 55b | v2.01 | *Done.* 63b. The same on c3code-server, the remote page and c3 tui | 55a |
| 56a | v2.02 | *Done.* 62a. Which hooks run, the core and the desktop: Claude Code's `get_hooks_listing`, Codex's `hooks/list`, in a list from the command palette | 55b |
| 56b | v2.03 | *Done.* 62b. The same on c3code-server, the remote page and c3 tui | 56a |
| 57a | v2.04 | *Done.* 61a. A message while it works, the core and the desktop: Claude Code takes a user message mid-turn (`priority: "next"`); Codex's `turn/steer` | 56b |
| 57b | v2.05 | *Done.* 61b. The same on c3code-server, the remote page and c3 tui | 57a |
| | | *Round 15, the sandbox, what's allowed, and what's running (written at v2.05, before its work; see "Round 15" below; done at v2.10)* | |
| 58a | v2.06 | *Done.* 64a. Codex's sandbox on Windows, the core and the desktop: `windowsSandbox/readiness` when a Codex thread starts; set up from the thread, the palette and the agent doctor (`windowsSandbox/setupStart`, `windowsSandbox/setupCompleted`). The whole of 64 (64b dropped at v2.05, see 64 below) | 57b |
| 59a | v2.07 | *Done.* 65a. What the agent may do here, the core and the desktop: Claude Code's `list_permission_rules`, Codex's `config/read` (its approval policy and sandbox, and where each is set), in a list from the command palette | 58a |
| 59b | v2.08 | *Done.* 65b. The same on c3code-server, the remote page and c3 tui | 59a |
| 60a | v2.09 | *Done.* 66a. What's running now, the core and the desktop: a step's time while it runs (Claude Code's `tool_progress`), a Codex command's output as it comes (`item/commandExecution/outputDelta`), a hook while it runs (`hook_started`, `hook/started`) | 59b |
| 60b | v2.10 | *Done.* 66b. The same on c3code-server, the remote page and c3 tui | 60a |
| | | *Round 16, the agents' own models, and a rewind they remember (written at v2.10, before its work; see "Round 16" below; done at v2.14)* | |
| 61a | v2.11 | *Done.* 68a. Claude Code's own model list, the core and the desktop: the models its `initialize` answer lists (each with its name, what it's for, and its effort levels), in the thread's model and effort pickers | 60b |
| 61b | v2.12 | *Done.* 68b. The same on c3code-server, the remote page and c3 tui | 61a |
| 62a | v2.13 | *Done.* 67a. A rewind the agent remembers, the core and the desktop: Claude Code resumes the session up to there (`--resume`, `--fork-session`, `--resume-session-at`, `--resume-drops-turn`); Codex forks the thread and cuts it before that turn (`thread/fork`, `thread/revert`); as now, if it can't | 61b |
| 62b | v2.14 | *Done.* 67b. The same on c3code-server, the remote page and c3 tui | 62a |
| | | *Round 17, one setup for both agents, and their skills turned on or off (written at v2.14, before its work; see "Round 17" below; done at v2.18)* | |
| 63a | v2.15 | *Done.* 69a. Codex takes on Claude Code's setup, the core and the desktop: what Codex finds of Claude Code's (`externalAgentConfig/detect`), chosen, and brought over (`externalAgentConfig/import`, its progress and how it ended) | 62b |
| 63b | v2.16 | *Done.* 69b. The same on c3code-server, the remote page and c3 tui | 63a |
| 64a | v2.17 | *Done.* 70a. A Codex skill turned off or on, the core and the desktop: from the agent's own commands and skills (48), `skills/config/write` | 63b |
| 64b | v2.18 | *Done.* 70b. The same on c3code-server, the remote page and c3 tui | 64a |
| | | *Round 18, a rewind's files where there's no git (written at v2.18, before its work; done at v2.20; see "Round 18" below)* | |
| 65a | v2.19 | *Done.* 71a. A rewind's files without git, the core and the desktop: Claude Code's own file checkpoints (on as c3code starts it), `rewind_files` by the turn's prompt, dry run first | 64b |
| 65b | v2.20 | *Done.* 71b. The same on c3code-server and c3 tui (changed at v2.19: the remote page has no rewind, so there is nothing there to extend; a rewind on the page would be a feature of its own) | 65a |
| | | *Round 19, a declined request, and thinking as it goes (written at v2.20, before its work; done at v2.24; see "Round 19" below)* | |
| 66a | v2.21 | *Done.* 72a. A declined request, the core and the desktop: Claude Code's `model_refusal_no_fallback` said, with why, and the request back in the message box; a fallback's taken-back reply (`retracted_message_uuids`) marked as taken back | 65b |
| 66b | v2.22 | *Done.* 72b. The same on c3code-server, the remote page and c3 tui | 66a |
| 67a | v2.23 | *Done.* 73a. Thinking as it goes, the core and the desktop: Claude Code's `thinking_tokens` (about how much so far) and Codex's reasoning summary as it comes (`item/reasoning/summaryTextDelta`: its heading), in what's running now (66) | 66b |
| 67b | v2.24 | *Done.* 73b. The same on c3code-server, the remote page and c3 tui | 67a |
| | | *Round 20, what Codex says while it works (written at v2.24, before its work; done at v2.26; see "Round 20" below)* | |
| 68a | v2.25 | *Done.* 74a. What Codex says while it works, the core and the desktop: an MCP tool's progress (`item/mcpToolCall/progress`) and a reply held for a safety check (`model/safetyBuffering/updated`), in what's running now (66) | 67b |
| 68b | v2.26 | *Done.* 74b. The same on c3code-server, the remote page and c3 tui | 68a |
| | | *Round 21, Codex reviews the changes (written at v2.26, before its work; done at v2.28; see "Round 21" below)* | |
| 69a | v2.27 | *Done.* 75a. Codex reviews the changes, the core and the desktop: "Have Codex review the changes..." (`review/start`: what's not committed, against a branch, or one commit), its review shown in the thread as a review | 68b |
| 69b | v2.28 | *Done.* 75b. The same on c3code-server, the remote page and c3 tui | 69a |
| | | *Round 22, a turn's changes where there's no git (written at v2.28, before its work; done at v2.30; see "Round 22" below)* | |
| 70a | v2.29 | *Done.* 76a. A turn's changes without git, the core and the desktop: Codex's `turn/diff/updated` (its diff, counted), Claude Code's `rewind_files` dry run for the turn's own message (71), in the turn's change summary | 69b |
| 70b | v2.30 | *Done.* 76b. The same on c3code-server, the remote page and c3 tui | 70a |
| | | *Round 23, Codex's own goal (written at v2.30, before its work; done at v2.32; see "Round 23" below)* | |
| 71a | v2.31 | *Done.* 77a. Codex's own goal, the core and the desktop: "Give Codex a goal..." (`thread/goal/set`: the objective, a token budget if you give one), how it stands (`thread/goal/updated`: active, paused, blocked, out of budget or usage, complete; tokens and time used), paused, resumed or cleared | 70b |
| 71b | v2.32 | *Done.* 77b. The same on c3code-server, the remote page and c3 tui | 71a |
| | | *Round 24, a project's MCP servers for Codex, whole and off the command line (written at v2.32, before its work; done at v2.33; see "Round 24" below)* | |
| 72 | v2.33 | *Done.* 78. A project's MCP servers for Codex, whole: sent in thread/start's `config` (over stdin), not as `-c` on its command line: each server's `env`, and servers reached by URL with their headers, now reach Codex; nothing of them is on the command line. The engine's, so the desktop and c3code-server at once | 71b |
| | | *Round 25, when an MCP server asks, under Codex (written after v2.33, before its work; see "Round 25" below)* | |
| 73a | v2.34 | *Done.* 79a. When an MCP server asks, under Codex, the core and the desktop: Codex's ask before it runs an MCP tool (`mcpServer/elicitation/request` with `codex_approval_kind` `mcp_tool_call`) is an approval (allow; allow for this thread, `persist` `session`; decline), and a server's own question (a form, or a link) is the question that waits, as Claude Code's are (38); `serverRequest/resolved` takes either back | 72 |
| 73b | v2.35 | *Done.* 79b. The same on c3code-server, the remote page and c3 tui | 73a |
| | | *Round 26, Codex's Plan mode (written after v2.35, before its work; see "Round 26" below)* | |
| 74a | v2.36 | *Done.* 80a. Codex's Plan mode, the core and the desktop: a Codex thread's Plan mode (`collaborationMode` `plan`, with a read-only sandbox for its turns); Codex's own questions (`item/tool/requestUserInput`) as the question that waits, as Claude's are (39); its plan (the `plan` item) as Codex's plan, then "Implement this plan?" (yes: Default mode and "Implement the plan."; no: stay in Plan mode) | 73b |
| 74b | v2.37 | *Done.* 80b. The same on c3code-server, the remote page and c3 tui | 74a |
| 75 | v2.38 | *Done.* 81. Codex's web searches and the images it views, as steps everywhere: the core reads `webSearch` (a search, a page opened, text found in a page, said by its action) and `imageView` (the image's path), so c3code-server, the remote page and c3 tui show them; the desktop says them the same way, the image's path a link that opens it | 74b |
| | | *Round 28, what Claude Code's steps say (written after v2.38, before its work; see "Round 28" below)* | |
| 76 | v2.39 | *Done.* 82. Claude Code's steps said by what they do, everywhere: work/tool_detail (portable) gives each step's detail from the tool's own fields where the common ones (a file, a command, a pattern, an address, a query, a description) say nothing; the core, the desktop, export and search use it | 75 |
| | | *Round 29, a rule Claude Code keeps, forgotten (written after v2.39, before its work; see "Round 29" below)* | |
| 77a | v2.40 | *Done.* 83a. A rule Claude Code keeps, forgotten, the core and the desktop: work/settings_edit (portable) takes one rule out of the settings file it's kept in, the rest of the file as it was; "Forget a rule Claude Code keeps..." in the palette lists the rules it keeps in a file, one chosen is taken out, and Claude Code's list asked again says it's gone | 76 |
| 77b | v2.41 | *Done.* 83b. The same on c3code-server, the remote page and c3 tui | 77a |
| | | *Round 30, why Claude Code didn't start, from Claude Code (written after v2.41, before its work; see "Round 30" below)* | |
| 78 | v2.42 | *Done.* 84. Why Claude Code didn't start, or a turn failed, in its own words, everywhere: work/agent_health reads an error result's `errors` and `startup_failure_reason` and gives the fix for the reasons c3code's users meet; c3code asks Claude Code for those results; the desktop, c3code-server (so the remote page and c3 tui) say them, and a thread's session is forgotten only when Claude Code no longer has the conversation (c3code-server forgot it never, so such a thread failed on every message) | 77b |
| 79 | v2.43 | *Done.* 85a. How full Claude Code's context is, by its own measure, on the desktop: after each turn c3code asks Claude Code (`get_context_usage`, answered without a call to the model) for its window and where it compacts; the meter and the "getting full" offer go by those | 78 |
| 80 | v2.44 | *Done.* 85b. The same, in c3code-server, the remote page and c3 tui, which show no fullness today | 79 |
| 81 | v2.45 | *Done.* 86a. Where Claude Code compacts, chosen for a thread: the engine and the desktop | 80 |
| 82 | v2.46 | *Done.* 86b. The same, in c3code-server, the remote page and c3 tui | 81 |
| 83 | v2.47 | *Done.* 87a. A question on the side, to Claude Code while it works: the engine and the desktop | 82 |
| 84 | v2.48 | *Done.* 87b. The same, in c3code-server, the remote page and c3 tui | 83 |
| 85 | v2.49 | *Done.* 88a. A message sent while Claude Code works, taken back while it waits: the engine and the desktop | 84 |
| 86 | v2.50 | *Done.* 88b. The same, in c3code-server, the remote page and c3 tui | 85 |
| 87 | v2.51 | *Done.* 89a. Fast, chosen for a thread: the engine and the desktop | 86 |
| 88 | v2.52 | *Done.* 89b. The same, in c3code-server, the remote page and c3 tui | 87 |
| 89 | v2.53 | *Done.* 90a. Another model when Claude's fails: the engine and the desktop | 88 |
| 90 | v2.54 | *Done.* 90b. The same, in c3code-server, the remote page and c3 tui | 89 |
| 91 | v2.55 | *Done.* 91a. What Claude Code did to the repository, followed: the engine and the desktop | 90 |
| 92 | v2.56 | *Done.* 91b. The same, in c3code-server, the remote page and c3 tui | 91 |
| 93 | v2.57 | *Done.* 92. A hook's output as it runs: the engine, so the desktop, c3code-server, the remote page and c3 tui at once | 92 |
| 94 | v2.58 | *Done.* 93. Codex's subagents, when you turn them on: kept apart from the thread, listed, said, stoppable: the core, so the desktop, c3code-server, the remote page and c3 tui at once | 44, 81 |
| 95 | v2.59 | *Done.* 94. A question on the side, to Codex too: the core, so the desktop, c3code-server, the remote page and c3 tui at once | 83, 94 |
| 96 | v2.60 | *Done.* 95. Sent to the background: what Claude Code runs in the foreground, sent there as its Ctrl+B does: the engine, so the desktop, c3code-server, the remote page and c3 tui at once | 44, 56 |
| 97 | v2.61 | *Done.* 96. Claude Code's status: its own /status, asked of the running session and shown in the thread: the engine, so the desktop, c3code-server, the remote page and c3 tui at once | 53, 95 |
| 98 | v2.62 | *Done.* 97. Claude Code moved to another folder: its own /cd, the running session and the thread with it: the engine, so the desktop, c3code-server, the remote page and c3 tui at once | 96 |
| 99 | v2.63 | *Done.* 98. Codex's commands that outlive the turn: listed with the thread's background tasks, stopped, their end said: the core, so the desktop, c3code-server, the remote page and c3 tui at once | 44, 56, 93 |
| 100 | v2.64 | *Done.* 99. What an organization allows Codex: said plainly when Codex works otherwise than the mode asked, and what a mode switched in place asks that isn't allowed not sent: the core, so the desktop, c3code-server, the remote page and c3 tui at once | 57, 98 |
| 101 | v2.65 | *Done.* 100. Codex in a thread's other repositories: writable in Auto mode as its folder is, kept when the mode is switched in place, and their skills offered: the core and the desktop | 57, 78 |
| 102 | v2.66 | *Done.* 101. A thread's other repositories in c3code-server, the remote page and c3 tui: attached and removed there, given to Claude Code and Codex as the desktop gives them, named to the other agents | 100 |
| 103 | v2.67 | *Done.* 102. Codex thinking on a model that gives its reasoning as text (a local model): said as it thinks, as a summary's thinking is: the engine, so the desktop, c3code-server, the remote page and c3 tui at once | 66, 73 |
| 104 | v2.68 | *Done.* 103. The agent's reasoning in c3code-server, the remote page and c3 tui: kept in the thread, shown or hidden as the desktop's "Show reasoning" is: the engine and the server, so the remote page and c3 tui | 102 |
| 105 | v2.69 | *Done.* 104. Your saved prompts on c3code-server, the remote page and c3 tui: the server's own prompts.md, offered first after "/" with their placeholders filled for the thread, as the desktop's are | 48 |
| 106 | v2.70 | *Done.* 105. CI checks on c3code-server, the remote page and c3 tui: a branch's pull request's checks asked for and said in the thread, and the failing ones' logs handed to the agent, as the desktop does | 104 |
| 107 | v2.71 | *Done.* 106. What Auto mode couldn't check: Claude Code's steps that didn't run because its safety check couldn't judge them, said plainly at the turn's end, not as a failed turn: the engine, so the desktop, c3code-server, the remote page and c3 tui at once | 43, 84 |
| 108 | v2.72 | *Done.* 107. Other people's pull requests on c3code-server, the remote page and c3 tui: listed, a pull request's description and review comments read, and a thread on its branch to check it out, review it or address its review comments, as the desktop does | 105 |
| 109 | v2.73 | *Done.* 108. A thread's spending limit on c3code-server, the remote page and c3 tui: set there, a warning at 80%, nothing more sent at the limit until it's raised, as the desktop does | 107 |
| 110 | v2.74 | *Done.* 109. "Ask the agent to fix this" on c3code-server, the remote page and c3 tui: a step that failed handed back to the agent, its error quoted, as the desktop does | 108 |
| 111 | v2.75 | *Done.* 110. Cost and cache for a thread on c3code-server, the remote page and c3 tui: every turn's tokens, cache use and cost, the turns that cost most, and why, as the desktop says them | 108 |
| 112 | v2.76 | *Done.* 111. What to do next after a turn on c3code-server, the remote page and c3 tui: failing CI, changes nobody tested, a risky change, a worktree ready to commit, the spec's next item, as the desktop suggests them | 105 |
| 113 | v2.77 | *Done.* 112. Sharpen what you typed on c3code-server, the remote page and c3 tui: a rough request rewritten by a helper as a clear brief (the goal, acceptance criteria, likely files), back in the message box to check, your own words a step away; and the plain-language tightening on the remote page too | 111 |
| 114 | v2.78 | *Done.* 113. A project's test command on c3code-server, the remote page and c3 tui: set there (a guess from the project's files to start), run after a turn that changed files where the repository has no definition of done, its result said in the thread, as the desktop does | 112 |
| 115 | v2.79 | *Done.* 114. Scheduled automations on c3code-server, the remote page and c3 tui: the server's own automations.md, in the desktop's format, run on their schedule on the machine that stays on; a quiet result set aside, the rest marked as needing you; listed, run now, turned off or on | 113 |
| 116 | v2.80 | *Done.* 115. Phone notifications from c3code-server: when a thread needs you, finishes or fails, or an automation has something to say, a push through ntfy or a Telegram bot, as the desktop sends them; set from the remote page and c3 tui, with a test | 114 |
| 117 | v2.81 | *Done.* 116. Linear on c3code-server, the remote page and c3 tui: connected with a personal key, your open issues listed, a thread started from one (In Progress), and its pull request attached (In Review) when it's opened from there, as the desktop keeps an issue up to date | 115 |
| 118 | v2.82 | *Done.* 117. Quiet hours for c3code-server's pushes: set from the remote page and c3 tui; what happens in them held and sent as one digest when they end, a thread that needs you still sent if you say so, as the desktop does | 115 |
| 119 | v2.83 | *Done.* 118. Project notes on c3code-server, the remote page and c3 tui: a helper reads a thread's last exchange and the repository's AGENTS.md and proposes at most three new rules; one kept goes under "## Notes" in the project's main context file, as the desktop's "Suggest project notes" and "Remember this" | 117 |
| 120 | v2.84 | *Done.* 119. Linear on c3code-server's board: your issues (or a team's) imported as backlog cards, each once; a card started is a thread on its issue (In Progress); a card moved to Done marks the issue Done with a summary, as the desktop's board does | 116 |
| 121 | v2.85 | *Done.* 120. A thread saved as a prompt on c3code-server, the remote page and c3 tui: your messages in it as the steps, under {{task}}, as the desktop saves one as a recipe; then offered after "/" with the rest of your saved prompts | 104 |
| 122 | v2.86 | *Done.* 121. Bookmarks in a thread on c3code-server, the remote page and c3 tui: a message marked, the marks listed by their first line, one chosen shown, as the desktop's Ctrl+B | 120 |
| 123 | v2.87 | *Done.* 122. Linear and the spec on c3code-server, the remote page and c3 tui: the spec's open items sent to a Linear team (each once), an issue's sub-issues added to the spec, and a thread's issue marked Done with a summary from the thread, as the desktop does | 119 |
| 124 | v2.88 | *Done.* 123. "While you were away" on c3code-server, the remote page and c3 tui: since you last looked, what needs you, what finished (turns, changes, spending) and what went wrong, by thread, as the desktop's digest | 122 |
| 125 | v2.89 | *Done.* 124. Search inside conversations on c3code-server, the remote page and c3 tui: every thread whose conversation says it, how often, a snippet around the first time, and the thread opened there, as the desktop's sidebar search | 123 |
| 126 | v2.90 | *Done.* 125. The changes across projects on c3code-server, the remote page and c3 tui: every project folder with work not committed, its latest thread, branch, files and lines, the spec and the last CI result, as the desktop's changes overview | 124 |
| 127 | v2.91 | *Done.* 126. A thread exported to Markdown from c3code-server, the remote page and c3 tui: the whole conversation, with its title, agent, folder and when, each message headed by who and when, as the desktop's export | 125 |
| 128 | v2.92 | *Done.* 127. A message that waits for another thread on c3code-server, the remote page and c3 tui: sent when that thread's turn ends well, kept waiting when it fails, given back when that thread goes, as the desktop's pipeline | 126 |
| 129 | v2.93 | *Done.* 128. Your last message sent again with another model, for that turn only, on c3code-server, the remote page and c3 tui, as the desktop's "Resend with" | 127 |
| 130 | v2.94 | *Done.* 129. The agent doctor on c3code-server, the remote page and c3 tui: each agent installed or not, its version, whether it answers (a real handshake, no tokens) and whether you're signed in; git, gh and the data folder, as the desktop's doctor | 128 |
| 131 | v2.95 | *Done.* 130. Spending on the remote page: the last 30 days as stacked bars by agent, each agent's total, by project, and the desktop's CSV from c3code-server; c3 tui saves the same CSV | 129 |
| 132 | v2.96 | *Done.* 131. Another agent reviews a thread's last turn on c3code-server, the remote page and c3 tui: a review thread beside it, read-only, with the task and the diff; its feedback sent back to fix, as the desktop's cross-agent review | 130 |
| 133 | v2.97 | *Done.* 132. The project's AGENTS.md on c3code-server, the remote page and c3 tui: read and edited, with how long it is, CLAUDE.md importing it, CLAUDE.md's content moved into it, or drafted by an agent, as the desktop's project context | 131 |
| 134 | v2.98 | *Done.* 133. Your past messages, a new thread like this one, and "walk me through your changes" on c3code-server, the remote page and c3 tui, as the desktop's Ctrl+R, Ctrl+Shift+N and walk-through | 132 |
| 135 | v2.99 | *Done.* 134. Model routing on c3code-server, the remote page and c3 tui: a quick and a deep model per agent, used where the desktop uses them (a cross-agent review, the UPER loop's stages), said in the thread | 133 |
| 136 | v3.00 | *Done.* 135. Project settings on c3code-server, the remote page and c3 tui, part 1: what a new worktree needs (setup commands, files to copy), commands after each turn, and the command a commit must pass, as the desktop's project settings | 134 |
| 137 | v3.01 | *Done.* 136. Project settings on c3code-server, the remote page and c3 tui, part 2: a webhook told when a turn ends, and a daily budget for the project's agents (a heads-up, nothing stopped), as the desktop's project settings | 135 |
| 138 | v3.02 | *Done.* 137. A thread as a web page on c3code-server, the remote page and c3 tui: the desktop's one self-contained HTML file (code coloured, no scripts, light and dark, only the folder's name) | 136 |
| 139 | v3.03 | *Done.* 138. Replay the last turn on c3code-server, the remote page and c3 tui: its steps one at a time (what the agent read, edited, wrote and ran, with the diff or the output), played through, and "Undo this turn" | 137 |
| 140 | v3.04 | *Done.* 139. Background processes on c3code-server, the remote page and c3 tui: a dev server, a watcher or a long build started in a thread's folder, its output kept and shown, stopped or started again, and its output sent to the agent with your next message | 138 |
| 141 | v3.05 | *Done.* 140. GitHub and Linear on c3code-server, the remote page and c3 tui: a repository's open GitHub issues copied into a Linear team, each once and linked back; a Linear issue copied to GitHub, linked both ways | 139 |
| 142 | v3.06 | *Done.* 141. Ralph and triage loops on c3code-server, the remote page and c3 tui: Ralph (the same prompt, a fresh session each time), and ticket triage (pasted tickets or the repository's GitHub issues, in batches; the results most urgent first, as Markdown, into the board's backlog) | 140 |
| 143 | v3.07 | *Done.* 142. A triage's tickets fixed and labelled on c3code-server, the remote page and c3 tui: the chosen tickets as a task batch, each in its own worktree; type and priority labels on their GitHub issues | 141 |
| 144 | v3.08 | *Done.* 143. Reviewing the changes on the remote page: the thread's changed files, each one's diff (coloured), what changed explained, a file put back, and a commit (with push and a pull request), as c3 tui and the desktop review them | 142 |
| 145 | v3.09 | *Done.* 144. Loops on the remote page: a thread's loops (their kind, state, iteration, why they stopped), paused, resumed, stopped, a goal's report, and a loop started (custom, Understand → Plan → Execute → Reflect, QA, the spec, a goal), as c3 tui's Loops | 143 |
| 146 | v3.10 | *Done.* 145. The board and task batches on the remote page: the backlog, queued, working, needs-you, review and done columns, one project or all; a card added, edited, removed and moved (a backlog card started in its own worktree); a task batch started, stopped and resumed, with its counts | 145 |
| 147 | v3.11 | *Done.* 146. Races on the remote page: agents raced on a task from a thread, each in its own worktree; every race with its attempts (agent, state, files and lines, time, cost); the judge asked, its pick and why; one kept (merged), the others discarded or left | 146 |
| 148 | v3.12 | *Done.* 147. Sharing and comments on the remote page: a thread shared (only you, watch, comment, answer approvals, everything but sharing), a comment written (in the thread, not to the agent) and passed to the agent; the server's people listed, added (their link shown once) and removed | 147 |
| 149 | v3.13 | *Done.* 148. Handoffs on the remote page: one written from a thread (for whom; the agent writes its four parts, read-only), the handoffs you may read, each read as Markdown, its thread opened, one taken out by its author or the owner | 148 |
| 150 | v3.14 | *Done.* 149. Rewind, undo and redo on the remote page: back to before one of your requests (what happens to the files said first, Claude Code's own checkpoints offered), a new thread from there with that request back in the message box; the last turn's files undone, and the undo undone | 149 |
| 151 | v3.15 | *Done.* 150. The spec, project memory and worktrees on the remote page: SPEC.md's progress, made, its next item sent; the project's past threads searched, what one found given to the agent; a worktree merged or discarded | 150 |
| 152 | v3.16 | *Done.* 151. Plugins on the remote page: the server's plugins and their commands, a broken one with why; a command run in a thread, its trust asked first (what it runs, where), its output in the thread; the plugins loaded again | 151 |
| 153 | v3.17 | *Done.* 152. Agent teams on the remote page: a goal planned by the planner (or your own plan), the plan read and changed, the team started; its tasks with their agents, states and threads, the graph; stopped, resumed, finished, discarded | 152 |
| 154 | v3.18 | *Done.* 153. Trace settings on the remote page: turns recorded or not, with their prompts and replies or not; where traces go (Langfuse, LangSmith, a collector; for everything or one project; the key sealed or from the environment), a test trace; a tracing tool on the server's machine checked and used | 153 |
| 155 | v3.19 | *Done.* 154. Local models on the remote page: the server's endpoints (Ollama, LM Studio, OpenAI-compatible), running or not, their models; one added or removed; a thread put on one of their models, or back on the agent's own | 154 |
| 156 | v3.20 | *Done.* 155. Team packs on the remote page: the server's packs (what each brings, how many projects use its rules); one fetched, what it brings read, added or not; newer versions looked for; one removed; a pack's rules taken into a thread's project | 155 |
| 157 | v3.21 | *Done.* 156. Plain language on the remote page: where a thread's mode stands (its own level, or its project's) and set for it or its project; the last reply checked (the score, each marked sentence and why); a trial started (the mode off and on, the same task) and its report; the owner's: the worst sentences handed back or not, a dictionary | 156 |
| 158 | v3.22 | *Done.* 157. The outline and taking over a desktop's thread on the remote page: a thread's outline (each request, what came of it); a desktop's published thread continued on the server, in a project folder there, with the agent picked, and opened | 157 |
| 159 | v3.23 | *Done.* 158. A goal's checkpoints and the agents' limits on the remote page: a stopped or paused goal's checkpoints listed (the turn, the checks, what it was), one gone back to (asked twice: what came after is dropped); every usage limit an agent has warned of or reached on the home page, the sign-in checked again | 158 |
| 160 | v3.24 | *Done.* 159. c3 tui catches up (1): a worktree merged into its project or discarded; the server's people listed, one removed; a handoff removed; a local model endpoint added or removed | 159 |
| 161 | v3.25 | *Done.* 160. c3 tui catches up (2): a goal gone back to one of its checkpoints; the usage limits agents have warned of, with Claude Code's sign-in checked again; a backlog card edited | 160 |
| 162 | v3.26 | *Done.* 161. Codex without -c: a project's sandbox policy and a local model given to Codex in thread/start (its sandbox, its config), not as -c overrides, which Codex 0.175 deprecates | 161 |
| 163 | v3.27 | *Done.* 162. The parsers fuzzed: every text parser (the plain-language checker, the spec, triage, recipes, project notes, a race's verdict, Markdown, the code colouring) and the agents' stream parsers run on random and broken input under the sanitizers, in make test | 162 |
| 164 | v3.28 | *Done.* 163. Another account's conversation: Claude Code 2.1.341 stops before going on with a conversation started under another account or API key; c3code says so, and sending again goes on with it under this one (--allow-account-switch), on the desktop and c3code-server | 163 |
| 165 | v3.29 | *Done.* 164. The server's requests fuzzed: the HTTP request parser (what anyone reaching the port sends before a token is checked) under the sanitizers in make fuzz, and every API call given bodies and queries of every wrong shape in the server check, the server answering after each | 162 |
| 166 | v3.30 | *Done.* 165. An agent that can't be run: Claude Code 2.1.346 exits with status 126 when npm 12 skipped its install script (and a shell says 126 for a file it can't run); c3code says what that means and what fixes it, on the desktop and c3code-server | 32 |

Release numbers are a guide: a step that turns out bigger can take two releases; the order doesn't change because of it.
(At v2.42, before 84's work: it was 84a, the core and the desktop at v2.42, and 84b, c3code-server, its page and c3 tui at v2.43. Writing 84a showed the server's part is a few lines in the engine, which already reads the result, and that the remote page and c3 tui show the entries it adds with no code of their own, so 84 ships whole at v2.42, tested in all four places.) (At v1.60, mapping step 36: as 32, 34 and 35 were, the core and the desktop first (36a), c3code-server, its page and c3 tui next (36b); step 37 moves on by one.) (At v1.57, mapping step 34: a form needs a portable model of its fields and their checks, the engine's question, and a form in each front end; as feature 36 was, the core and the desktop first (34a), c3code-server, its page and c3 tui next (34b).) (At v1.42, mapping step 23: as before, the core and the desktop first (23a), c3code-server and c3 tui next (23b).) (At v1.40, mapping step 22: the same again, the core and the desktop first (22a), c3code-server and c3 tui next (22b); step 23 moves on by one.) (At v1.38, mapping step 21: as for stage O's features, the portable core and the desktop first (21a), c3code-server and c3 tui next (21b); the later steps' releases move on by one.) (At v1.35, mapping step 19: the viewer is three front ends over one reading of the trace files (the desktop's window, the remote page the server serves, c3 tui), so as before the portable core and the desktop first (19a), the server, its page and c3 tui next (19b); the later steps' releases move on by one.) (At v1.33, mapping step 18: an exporter has two halves that each need their own front end work, the destinations and the sending (portable), and where you set them (the desktop's keys sealed for your account; the server's, its owner's): the core and the desktop first (18a), the server and c3 tui next (18b); OTLP protobuf rather than JSON, since JSON is optional in OTLP/HTTP and not every receiver takes it; the later steps' releases move on by one.) (At v1.30, mapping step 16: each agent is pointed at a local model its own way (environment, its own provider settings), and the policy is only worth anything if it holds wherever an agent starts, helpers included; the core and the desktop first (16a), the server and c3 tui next (16b); the later steps' releases move on by one.) (At v1.28, mapping step 15: a goal is a long loop (loops have iterations, a check, caps, pausing and saving), so it's built as a kind of loop with what a loop lacks: the journal that carries it across fresh sessions, checkpoints, the milestone report, the definition of done as its check, and going on by itself after a restart. The core and the desktop first (15a), the server and c3 tui next (15b); the later steps' releases move on by one.) (At v1.27, mapping 14c: the batch and the team's tasks are kept apart where they differ (a batch needs no git, lands nothing); what they share, and what "after" asks, is the scheduler's rules, so those move into one portable module both run on, and the race joins the team as a step rather than the team being rebuilt on the race.) (At v1.25, mapping step 14 showed agent teams need a scheduler with dependencies, a branch the tasks land on in order (a task after another starts from its work), a planner, and a graph, on top of the worktrees and races that exist; and that unifying the batch, "after" and races means moving working features onto it: as before, the core and the desktop first (14a), then the server and c3 tui (14b), then the existing three on the one scheduler (14c), so nothing working is moved before the new core has been used; the later steps' releases move on by two.) (At v1.22, mapping step 12 showed a pack touches five places on the desktop (recipes, plugins, routing, MCP servers, a project's AGENTS.md) and the server has its own plugins and MCP servers: as before, the desktop and the portable core first (12a), then the server and c3 tui (12b); the later steps' releases move on by one.) (At v1.20, mapping step 11 showed c3code-server has one access token and no people: shared threads need people, sharing and comments on the server first (11a), then the desktop publishing to it (11b); the later steps' releases move on by one.) (At v1.15, mapping step 7 showed the board is mostly the desktop's own UI over a backlog, the columns' rules (portable already) and a batch scheduler (the desktop's own): as loops were, it became 7a (the core, the desktop on it) and 7b (the server, the TUI's Board view); the later steps' releases move on by one.) (At v1.15: the release column of the steps not yet done had not been moved on after the splits; set from the changelog: step 5 was v1.09, steps 7-23 are v1.16-v1.32.) (At v1.12: bugs from real use go first (B1); mapping 6c-2 showed worktrees are the desktop's own code and the git core has none, so worktrees first (6c-2a), then races on them (6c-2b); the later steps' releases move on by two.) (At v1.11, mapping step 6c showed races' core is small and portable but the server has no worktrees or merging yet: 6c
became 6c-1 and 6c-2; the later steps' releases move on by one.) (At v1.09, mapping step 6 showed loops (630 lines, the desktop's own) and races (353) are each bigger than the earlier
slices: step 6 became 6a-6c, and the later steps' releases move on by two.) (Step 4 was split into 4a-4c at v1.02, before it started, for the reason given under 3d; the later steps' releases move on
by two. At v1.06, mapping 4c showed two pieces of work of different kinds (the command lines, which differ most between
the desktop and the server, and the Claude provider itself), so 4c became 4c-1 and 4c-2; the later steps' releases move
on by one more. At v1.03, mapping the desktop's providers before 4b showed they show far more than the engine's events carry
(tool steps by id with output and diffs, thinking, plans, the agent's modes and options, other features' requests), so
4b became 4b-1 (the engine's events grow first, which the server and the TUI gain too), 4b-2 (Codex) and 4b-3 (ACP); the
later steps' releases move on by two more.)

## Status

Updated with every release. *Partly done* always says exactly what's left.

| Feature | Status |
|---|---|
| 1. The TUI | Done (v1.20): 1a-1d; 1e-i (loops v1.11, races v1.15), 1e-ii (the Board view v1.17), 1e-iii (plugins' commands v1.20). Every desktop workflow is in c3 tui, over c3code-server (the review gate, the last, at v1.46: feature 28). The TUI test's rewind check, which failed intermittently before v1.11 (the output stopped mid-frame), was closed at v1.50 as not reproducible (feature 31: 100 runs passed); the evidence trap stays armed |
| 2. Live events | Done (v0.87) |
| 3. One engine | Done (v1.20): 3a-3d (v1.03-v1.08), 3e (v1.09), 3f-1 (v1.10-v1.11: loops), 3f-2a (v1.12: races' core) 3f-2b-1 (v1.14: worktrees portable, the desktop's on them, worktree threads on c3code-server) and 3f-2b-2 (v1.15: races on c3code-server, c3 tui's Races view) done: 3f is done. 3g-1 (v1.16: the board's core, portable; the desktop's board and batches on it) done. 3g-2 (v1.17: the board and batches on c3code-server, c3 tui's Board view) done: 3g is done. 3h (v1.18: the spec and memory on c3code-server and in c3 tui) done. 3i (v1.19: committing, pushing, pull requests in the git core; on c3code-server and in c3 tui) done. 3j (v1.20: plugins in work/plugins_core; on c3code-server and in c3 tui) done. On the server, a plugin's "composer" output goes into the thread (there's no message box there), and its menu items are commands. Races on the server live while it runs (as loops do) |
| 4. Definition of done | Done (v0.92) |
| 5. Explain this change | Done (v0.93) |
| 6. Rewind | Done (v0.94) |
| 7. Sandboxed runs | Done (v0.95) |
| 8. Context inspector | Done (v0.96) |
| 9. First run and help | Done (v0.97) |
| 10. Keymaps | Done (v0.98) |
| 11. Accessibility | Done (v0.99), except screen-reader support for the custom-drawn lists: round 4's feature 30 (the main window's at v1.48) |
| 12. Everything that needs you | Done (v1.00) |
| 13. Outline for long threads | Done (v1.01): the outline on the desktop, the server and c3 tui. Search with highlights already existed (Ctrl+F); tool steps were already one line each |
| 14. Natural-language commands | Done (v1.02): the rules (work/intent) on the desktop and in c3 tui; the quick-model fallback on the desktop, only when you ask, and only a pick among the commands, for you to run. c3 tui uses the rules alone |
| 15. Shared threads | Done (v1.22): 15a (v1.21: the team server: people, each thread's sharing, comments, who did what; in c3 tui) and 15b (v1.22: a desktop thread shared with the team: a live copy on the team server, the team's comments, messages, stop and approval answers back to the desktop, take over; in c3 tui). A desktop's copy shows its conversation as the desktop last sent it (every 2 seconds, when it changed), then what the team did since. |
| 16. Team packs | Done (v1.24): 16a (v1.23: on the desktop) and 16b (v1.24: on c3code-server, its owner's: plugins, MCP servers, rules in a project; in c3 tui). A pack's routing fills the agents you hadn't set when it's applied; removing the pack leaves it (it's yours then). The server has no recipes or routing of its own: a pack's are the desktop's. |
| 17. Handoff notes | Done (v1.25): on the desktop (saved in the data folder, on the clipboard, sent to the team server for a shared thread), on c3code-server (who may read one: its author, who it's for, who can see its thread) and in c3 tui. The four parts are the helper agent's; c3code adds the links. |
| 18. Agent teams across agents | Done (v1.26-v1.28): on the desktop, c3code-server (the owner's) and c3 tui; one scheduler (work/sched_core) for teams, batches and "after"; a race as a team's step. |
| 19. Goals | Done (v1.29-v1.30): a goal as a kind of loop (work/goal_core), on the desktop, c3code-server (saved, going on after a restart) and c3 tui. |
| 20. Local and private models | Done (v1.31-v1.32): local model endpoints and the project's privacy policy (work/local_models), on the desktop, c3code-server and c3 tui. |
| 21. Traces from what c3code knows | Done (v1.33): work/trace (portable), built by engine/turn for every agent; on the desktop, c3code-server and c3 tui. Each turn's span is written when it ends; a turn still running when c3code closes isn't recorded. |
| 22. Export to the tools you use | Done (v1.34-v1.35): work/trace_export (portable), on the desktop (keys sealed for your Windows account), c3code-server (the owner's; keys in the system's keyring, or named as an environment variable the server starts with, on a machine without one) and c3 tui. |
| 23. A built-in trace viewer | Done (v1.36-v1.37): work/trace_view (portable); the desktop's viewer; c3code-server serves the turns (the owner's), its remote page has a Traces view (the desktop's own remote page doesn't serve them: the button stays hidden there); c3 tui's Traces view. |
| 24. Running a tracing tool locally | Done (v1.38): work/trace_local (portable): Langfuse, Jaeger, Arize Phoenix; on the desktop, c3code-server and c3 tui. Stage O is done. |
| 25. Plain, precise language: the mode | Done (v1.39-v1.40): work/plain_lang (portable); on the desktop, c3code-server and c3 tui. A thread's own level, a project's in .c3code/language.json; the rules once, then a reminder; c3code's helpers left out; Tighten. |
| 26. A checker | Done (v1.41-v1.42): work/ste_check (portable, no model); on the desktop, c3code-server and c3 tui: the last reply's marks, a score after each turn in the mode, the worst sentences handed back (off unless turned on; at most twice a request), your dictionary. |
| 27. Does it help? (measured) | Done (v1.43-v1.44): work/plain_trial (portable); the trial on the desktop, c3code-server and c3 tui. Stage P is done. |
| 28. The review gate everywhere | Done (v1.45-v1.46): work/review_gate (portable); the desktop's gate on it; on c3code-server (a project's switch, the owner's, in <data>/review_gate.json; the flow's commits and the review panel's both reviewed first; what's left to decide waits as something that needs you), on its remote page and in c3 tui. A review under way when the server stops is lost, and the commit with it (feature 29 is about what a restart keeps) |
| 29. Nothing lost on a restart | Done (v1.47): on c3code-server, the custom, UPER, QA and spec loops (paused where they were, the same number), races (their attempts "interrupted", a judge's reading "ask again"; POST /api/races/resume), plain trials (held; POST /api/plain/trial/resume, go on or the report now) and the review gate's question (still waiting; a review under way is lost, and said so) come back after a restart; each says so in its thread; in c3 tui, the Races view's g and the trial's report command. The remote page doesn't offer the races' or trials' going on (it has neither view) |
| 30. Screen readers | Done (v1.48-v1.49): ui/accessible.c, one IAccessible in plain C. The main window: the thread list (an outline), the tabs and the palette; the conversation, the message box and the pickers named; an announcer (a polite live region) for the status bar, ended turns and threads that need you. The other windows: the board (its buttons, then cards that say their column; the arrows move the focus), the trace viewer (totals, turns, the chosen one's timeline), the spending chart (as a list), the slash-command popup, and twelve owner-drawn lists answered from the list box itself with what each row shows (loops, batch tasks, the inbox, changed files, races, pull requests, processes, replay, the outline, the changes overview, automations, triage). Read back from another process in the tests (tests/acc_probe.c; t90, t91, t02). Not done: the terminal's grid (a screen reader reads a terminal as a document: that needs a text provider); not yet tried with Narrator, NVDA or JAWS on Windows (Wine's oleacc only) |
| 31. The rewind check, settled | Done (v1.50): 100 runs of the TUI test in a row, all 78 checks each time; not reproducible, so closed; the evidence trap stays armed (on a failure, the test keeps the raw bytes, where each process waits, and what was written and received). Round 4 is done. |
| 32. When an agent fails, say why | Done (v1.51): work/agent_health (portable): how a process ended (its exit code; the error line from its stderr, not the stack; stderr that isn't UTF-8 read as Latin-1) and what fixes it (signing in, a full disk, credit or limits, a busy service, not installed); `claude auth status`'s loginExpiresAt, said from a week before it ends. The desktop: every agent's stderr kept (Claude Code's too), the message and the fix in the thread; the sign-in at start, once a day and in the doctor, first in everything that needs you (Enter copies `claude auth login`), said to a screen reader. c3code-server: the same in the thread and the turn's trace; the sign-in at start and once a day, in /api/agent_health (POST: check now), /api/me's notice and its own output. c3 tui: the thread shows it; the notice on start and from Alt+N when no thread needs you. Not done: the desktop's traces don't carry the exit message (the desktop's turn doesn't end through engine/turn's turn_closed); the remote page's notice came with 33 (v1.52) |
| 33. The remote page goes on | Done (v1.52): GET /api/held on c3code-server (races with attempts a restart cut off, for its owner; held plain trials, in threads you can send in); the remote page lists them above the threads, with Go on (and a trial's The report now), and shows the agent's sign-in notice. The desktop's own remote page has neither (its API doesn't serve them): the box stays empty there. c3 tui keeps its own (the Races view's g, the trial's report command) |
| 34. Screen readers, the terminal | Done (v1.53): ui/uia_text.c, a UI Automation provider in plain C (IRawElementProviderSimple, ITextProvider, ITextRangeProvider; uiautomationcore.dll loaded when first asked for), and ui/uia_vt.c, the terminal's screen as its text: the history, then the screen; the caret as the selection; by character, word and line; where a line is; finding text; text-changed and caret events as output arrives. The grid is a document named Terminal (its title, when a program sets one). The simple mode's output and command line are named. Tested: from another process (tests/uia_probe.c: the element, its name and type) and, since Wine's UI Automation client doesn't give the text pattern across processes (E_NOTIMPL), in-process over the same code (tests/uia_text_test.c; t93). The text pattern across processes: read on Windows at v1.54 (35) |
| 35. Screen readers, on Windows | Done (v1.54): tests/sr_check.c run on Windows 11 (build 26300), beside its owner's own c3code (C3CODE_DATA_DIR: a data folder of its own; the probes, that c3code only). What Windows gives a screen reader matched Wine's, and more: the terminal's text pattern read across processes (the caret's line, the line before, by word); the main window's UI Automation tree (thread list as tree items, tabs, every control named). One difference, fixed: through UI Automation the conversation was "RichEdit Control" (a rich edit's own provider ignores the Active Accessibility name); now EM_SETUIANAME and an annotation of UI Automation's Name. The results: tests/windows/2026-11-25. The check itself runs in the suite under Wine (t94). Not done: Narrator, NVDA and JAWS themselves (their speech can't be read back). Round 5 is done. |
| 36. Claude asks you: approvals | Done (v1.55-v1.56): Claude Code started with `--permission-prompt-tool stdio` (the desktop and c3code-server alike); its `can_use_tool` requests read (providers/claude_stream: what it wants, a command as itself; why, ANSI taken out; its suggested rules) and answered (allow with its input, always with its rules, deny with why), withdrawn ones taken away (engine/turn). The desktop: the approval bar (Always hidden when Claude offers no rule), everything that needs you, the announcer. c3code-server: an approval like any agent's (always offered only with a rule; why it asks, as `why`; a withdrawn one said and gone), so the remote page has it too; c3 tui: Yes and No only, when there's no rule. Also fixed at v1.55: an agent c3code stops as it quits was reported as one that failed (v1.51). Known, open: Claude's AskUserQuestion comes as a `can_use_tool` too, and is shown as an approval with no way to answer its questions |
| 37. Auto mode for Claude | Done (v1.57): the desktop's mode picker offers auto (the fifth, so saved threads keep theirs), and default now says it asks you; c3code-server takes `"mode":"auto"` (as it took any mode); a request auto mode's classifier sends you says so, with its reason (engine/turn, so every front end; `why` on the server). c3 tui has no mode picker of its own (as before) |
| 38. When an MCP server asks you | Done (v1.58-v1.59): work/mcp_ask (portable): the form from the schema's top level (text with its length, numbers and whole numbers with their range, yes or no, a choice from enum or oneOf with its labels; defaults; what's required; in the server's order), checked, its answer's content typed; providers/claude_stream reads `elicitation` (a form or a link); engine/turn's question, answered accept, decline or cancel, withdrawn ones taken away. The desktop: a window per thread that asks (Tab, Enter sends, Esc cancels); a wrong value said there and to a screen reader; a link shown and copied, never opened. c3code-server: the question as something that needs you (`ask` in the thread: its fields read), answered over POST /api/ask/answer (checked again there; a choice by its label too); its remote page, a form that keeps what you type while it refreshes; c3 tui, the question, then its form field by field (a choice by its number, yes or no by y and n). Not done: on the desktop the question isn't in everything that needs you (its window is in front). Round 6 is done. |
| 39. Claude's questions | Done (v1.60-v1.61): work/mcp_ask reads several of a list (an array of choices: items' enum, or anyOf with titles; how many) and a choice that takes your own words, and shows what each choice means; Claude's AskUserQuestion made into that form (each question a choice, of one or several, that takes your own words) and its answer as Claude Code takes it (allow: the questions and `answers`, several joined with ", "); engine/turn's question has its kind (an MCP server's or Claude's); declined or dismissed, a deny that says so. The desktop: the question's window (several: a list where Space chooses, and a box for your own words; read to a screen reader as a list of choices); everything that needs you lists questions, Claude's and an MCP server's (38's open item), and Enter or Ctrl+J brings the window back, the keyboard where it was; the sidebar says "answer"; c3code's shortcuts work in the window. c3code-server (v1.61): the question's kind in `ask` ("claude" or "mcp"), each field's `other` and several's type "choices" (with min and max); POST /api/ask/answer takes several as a list and your own words, checked there; said as Claude's in the thread. The remote page: a choice that takes your own words as a box to type in or choose from, several as boxes to tick and one for your own words; each field with its question. c3 tui: said as Claude's; several by their numbers with commas between, your own words after them. |
| 40. Claude's plan, to approve | Done (v1.62-v1.63): providers/claude_stream reads ExitPlanMode as a plan (its `plan`, which Claude Code adds to the input; the mode its `setMode` suggests) and `system` `status`'s `permissionMode`; engine/turn's approval knows it's a plan, and `turn_answer_why` sends a deny with your words. The desktop: the plan in the thread in full ("Claude's plan, for you to approve"); the approval bar's Approve, Approve then the suggested mode (as Claude Code's own suggestion), and Keep planning (what's in the message box goes with it, and the box is emptied); the mode picker, and the saved mode, follow Claude Code's; everything that needs you says it's a plan. c3code-server (v1.63, 40b): the plan in the thread as its own entry (`plan_review`), the approval's `plan` and `plan_mode`, POST /api/approve's `message` with Keep planning, the thread's mode as Claude Code says it (in /api/threads too); the remote page's plan box (Approve, Approve then the suggested mode, Keep planning with what you'd change, kept as the page refreshes); c3 tui's plan with the same answers, Keep planning sending what's in the message box |
| 41. The desktop's traces say how an agent ended | Done (v1.64): engine/turn's `turn_trace_closed` writes a turn's trace that is still open, failed, with how it ended, without touching the turn; the desktop calls it when the agent's process ends (core/agent_process), with the exit message it says in the thread, or "the agent stopped" |
| 42. Limits and retries, said | Done (v1.65-v1.66): work/agent_limits (portable) reads Claude Code's `rate_limit_event` and `api_retry` and Codex's `account/rateLimits/updated` and `error` with `willRetry` (the limit, as words; how much is used; when it resets; whether it stopped you; the retry as one line), and says when to say a limit (once per limit, state and window); engine/turn passes them on (`limit`, `retry`). The desktop: a warning in the thread once, a limit reached in the thread as an error and first in everything that needs you until it resets, the status bar (and so a screen reader) told; a retry on the working line, a screen reader told when it starts; a Codex error it retries isn't shown as an error. c3code-server (v1.66, 42b): said in the thread as on the desktop; GET /api/me's `limit` (one reached, not yet reset) and GET /api/agent_health's `limits`; the thread's `retrying` (in /api/thread, /api/threads and its events); the remote page (a limit reached above the threads; the retry above the conversation, and in the list); c3 tui (the retry in the message box's title; Alt+N says a limit reached); `al_keep` and `al_reached` shared by the desktop and the server |
| 43. What was refused or switched, said | Done (v1.67-v1.68): work/agent_say (portable) words Claude Code's `permission_denied` (by who refused: auto mode, a rule, the mode, a hook, a safety check...), `model_refusal_fallback`, `informational` and `session_writes_lost`, and Codex's `model/rerouted`, `warning` and `deprecationNotice`; engine/turn passes them on (`said`), and marks a refused step failed in the trace; work/focus has a session that can't be resumed. The desktop: each said in the thread (refused and lost as errors), a session lost in everything that needs you. c3code-server (v1.68, 43b): said in the thread as on the desktop; a session lost as `lost` in /api/thread, /api/threads and its events; the remote page lists it as needing you; c3 tui's list says "can't resume", and Alt+N goes to it |
| 44. Work that outlives the turn | Done (v1.69-v1.70): work/agent_tasks (portable) reads Claude Code's `task_started`, `task_progress`, `task_updated`, `task_notification` and `background_tasks_changed` as a list per thread (ambient ones left out; ended ones go at the next turn, running ones stay); work/focus has a background task that failed. The desktop: Claude's task messages reach features/subagents (EV_TASK), which lists background tasks under the thread in the sidebar while they run (to screen readers too), says each one's end in the thread (its summary and output file; between turns, a screen reader is told), and a failed one in everything that needs you until your next message. v1.70 (44b): engine/turn keeps the tasks (`tasks`: CS_TASK through work/agent_tasks; ended ones go at the next message) and passes each change on; c3code-server: the thread's `tasks` and `task_failed`, the list's `background` count, each end said in the thread; the remote page (the tasks above the conversation, the count in the list, a failed one as needing you); c3 tui (the count in the message box's title, "task failed" in the list, Alt+N) |
| 45. MCP servers that didn't start | Done (v1.71-v1.72): work/mcp_status (portable) reads Claude Code's `init` (each server: connected, failed, needs-auth, pending, disabled) and Codex's `mcpServer/startupStatus/updated` (with `reauthenticationRequired`), and words one that failed (its error) or needs signing in (`claude mcp login <name>`, `codex mcp login <name>`); engine/turn says each once a session (`mcp`), and one that's fine again; work/focus has a thread whose MCP server didn't start. The desktop: said in the thread as an error, and in everything that needs you until a new session starts or it's fine again. c3code-server (v1.72, 45b): said in the thread as on the desktop; `mcp_trouble` in /api/thread, /api/threads and its events, until a new session starts or it's fine again; the remote page lists the thread as needing you; c3 tui's list says "MCP failed", and Alt+N goes to it |
| 46. Codex's plan | Done (v1.73-v1.74): providers/codex_rpc reads `turn/plan/updated` (each step done, now or to do; why it changed); engine/turn keeps the latest and passes it on as the turn ends (the engine's `plan`, and why as a notice). The desktop: the checklist other agents' plans use, and why it changed. c3code-server, the remote page and c3 tui (v1.74, 46b): the server already put the engine's `plan` in the thread as a checklist, so Codex's now shows there once as the turn ends, with why it changed, and in the page and c3 tui with the conversation; tested on each |
| 47. Hooks that failed or blocked | Done (v1.75-v1.76): engine/agent_cmd starts Claude Code with `--include-hook-events`; work/agent_say words its `hook_response` (outcome error: blocked, exit code 2, or failed) and Codex's `hook/completed` (failed or blocked), not a success; they come through engine/turn's `said`. The desktop: said in the thread as an error. c3code-server (v1.76, 47b): said in the thread as an error, as on the desktop; the remote page and c3 tui show it with the conversation; tested on each |
| 48. The agents' own commands and skills, in the "/" menu | Done (v1.77-v1.78): work/agent_commands (portable) reads Claude Code's commands (the `initialize` reply, `commands_changed`, `init`'s names; the terminal's own left out) and Codex's skills (`skills/list`, the ones that are on); engine/turn sends the `initialize` handshake, asks Codex for its skills when a thread starts and again on `skills/changed`, keeps the list (`cmds`, `commands`), and sends a skill named as "$name" with the turn; work/agent_say has a local command's answer. The desktop: the "/" menu lists them after your saved prompts (to screen readers too), choosing one puts it in the message box; a local command's answer in the thread ("What the command said"). c3code-server (v1.78, 48b): GET /api/commands?id=N (each name, description, argument hint, and "/" or "$"); a local command's answer in the thread ("What the command said"); a skill named in a message sent as one; the remote page offers them as you type "/"; c3 tui lists them in the palette (Ctrl+K), and one chosen goes in the message box |
| 49. A conversation that starts again | Done (v1.80-v1.81): work/agent_say says `conversation_reset` (with why); engine/turn and the Claude engine follow its new conversation id, so the next start resumes it; Enter sends a command the "/" menu doesn't list. Said in the thread on the desktop (v1.80), c3code-server, the remote page and c3 tui (v1.81) |
| 50. What Claude Code recalled, and sign-ins that finished | Done (v1.80-v1.81): work/agent_say says `memory_recall` (which memories, and whose) and `elicitation_complete`; engine/turn answers the open link question for you and closes it. Said on the desktop (v1.80), c3code-server, the remote page and c3 tui (v1.81) |
| 51. Agents that are signed out, and agents installed with npm (a fix) | Done (v1.79): core/agent_process finds npm installs (npm's native claude.exe; any agent's .cmd, run through cmd.exe), for the doctor and the sign-in check as for the launch; the doctor asks Codex `account/read` (signed in, with which account, or signed out); work/agent_health reads the words of a signed-out agent, and engine/turn says it once a turn with how to sign in, on the desktop, c3code-server, the remote page and c3 tui |
| 52. Signing in from c3code | Done (v1.84-v1.85): work/agent_signin (portable) holds the conversation (Claude Code: `claude_authenticate`, then `claude_oauth_wait_for_completion`; Codex: `initialize`, `account/login/start`, `account/login/completed`, `account/read`); features/agent_signin_ui starts the agent on its own, opens the page, keeps the agent until it ends (ten minutes at most) and says how it went, with the account; the ACP agents' own sign-in command in a console window. Offered in the command palette, in what needs you (Enter signs in), after a signed-out error in a thread and in the doctor. c3code-server (v1.85): `/api/signin` (the owner's) starts it remotely (Claude Code's manual link, its code pasted back with `claude_oauth_callback`; Codex's device code) and says where it's at; the remote page and c3 tui show the link and the code, and take Claude Code's |
| 53. Why Claude Code failed, and which account | Done (v1.82-v1.83): providers/claude_stream reads an assistant message's `error` code (CS_AGENT_ERROR; Claude Code's own words for it not a reply) and a result's `credential_expires_at`; work/agent_health says each code with its fix and names the account (Claude Code's from `initialize`, Codex's from `account/read`); engine/turn says them once a turn, and tells the front end when the sign-in ends or that it's signed out; the desktop says the account as a session starts, feeds the sign-in warning from every turn, and the doctor names Claude Code's account; c3code-server says the account and the codes in the thread, and its sign-in warning (/api/agent_health, /api/me, the remote page, c3 tui) reads the date from every turn (v1.83) |
| 54. MCP servers signed in, started again or turned off, from c3code | Done (v1.90, v1.91): providers/claude_stream writes `mcp_authenticate`, `mcp_reconnect`, `mcp_toggle` and `mcp_status`; providers/codex_rpc reads `mcpServer/oauthLogin/completed`; engine/turn's `turn_mcp_fix` asks (Codex: `mcpServer/oauth/login`, `config/mcpServer/reload`), and `turn_tick` asks `mcp_status` every few seconds until a server signing in is connected (ten minutes at most), each step said through the sink; the desktop remembers the servers in trouble, says how to fix each where it says it, and offers the three in the command palette (features/mcp_fix_ui). 54b (v1.91): c3code-server keeps each thread's servers in trouble (its JSON "mcp": name, state, a sign-in's link) and fixes one through /api/mcp_fix (signin, restart, off, callback); a sign-in's link is shown, not opened, and the address the browser ended on, pasted back, goes to Claude Code as `mcp_oauth_callback_url`; the remote page has each server's fixes, its link and a box for that address; c3 tui has "Fix an MCP server..." in its palette. Round 12 is done. |
| 55. A model or an effort switched in place | Done (v1.88-v1.89): providers/claude_stream writes `set_model`, `apply_flag_settings` (`effortLevel`) and `get_settings`, and passes each control answer on; work/agent_health says a refused model's `error_code` with its fix; engine/turn's `turn_set_model` sends them to the running session (during a turn, when it ends) and says how it went, checking the effort by what `get_settings` says it applied; the desktop's Ctrl+M switches a running Claude session in place and, refused, goes back to what the session uses. Back to the default effort, Ultra Code (a mode too) and local models still relaunch. c3code-server's `/api/thread/model` switches a running Claude session in place, the answer said in the thread (a refused one: back to the model it had); c3 tui's "Use another model on this thread..." (v1.89). The server has no effort per thread, so only the model there |
| 56. One background task stopped | Done (v1.86-v1.87): providers/claude_stream writes `stop_task` and declares `perTaskStopAffordance` in `initialize`; work/agent_tasks marks a task stopping until its `task_notification`; engine/turn's `turn_stop_task`; the desktop's task row under the thread stops it on a click (its default action, Stop). Checked against Claude Code 2.1.332: `stop_task` answers `success` with an empty reply, even for a task it doesn't know, so the task's own end is what says it stopped. c3code-server's `/api/stop_task`, and "stopping" in a thread's tasks; the remote page's Stop beside each task; c3 tui's "Stop a background task..." (v1.87) |
| 57. The mode switched in place | Done (v1.92-v1.93): providers/claude_stream writes `set_permission_mode`; providers/codex_rpc puts `approvalPolicy` and `sandboxPolicy` on the next `turn/start`; engine/turn's `turn_set_mode` asks (Claude: when the turn ends; its answer said through the sink, and the `status` that follows kept as the session's mode) and `turn_session_mode` says what it started in; the desktop's mode picker isn't locked while a session runs (`mode_changed`), and a refusal puts it back. 57b (v1.93): c3code-server's POST /api/thread/mode switches a thread's mode (in place in a running session, else from its next message) and the thread says its mode and those to switch to ("modes"); the remote page has a Mode picker; c3 tui has "Switch this thread's mode..." in its palette. |
| 58. How much of your plan is used | Done (v1.98-v1.99): work/plan_usage (portable) holds the conversation (Claude Code: `initialize`, then `get_usage` with `skip_behaviors`; Codex: `initialize`, then `account/rateLimits/read`) and words the answers: each window (five hours, the week, per model), how much is used and when it resets; Claude Code's extra usage; Codex's credits; an API key, no plan limits. On the desktop, features/plan_usage_ui asks each agent in a short process of its own (as signing in does, so it works with no session running; no tokens), and the Usage window (where c3code's Spending is on the desktop) shows "Your plans" once they answer; the agent doctor says each under the agent. 58b (v1.99): c3code-server's GET /api/plans (the owner's) asks both agents, each in a short process of its own (a minute at most between asks), and says each once it answers ("asking" until then); the remote page has "Your plans" on its home view; c3 tui's spending view ends with them. Round 13 is done. |
| 59. What's in the context, from Claude Code | Done (v1.96-v1.97): providers/claude_stream writes `get_context_usage` (`summary`); engine/turn's `turn_context` asks, and the answer goes to the sink; work/context_report's `context_claude_markdown` words it (in use of the window, on which model; each part; what loads only when used; what's kept free for compacting; the room left; the memory files; the MCP tools by server); on the desktop, "What's in the agent's context?" says Claude Code's own count when its session runs, else c3code's estimate as before, and when Claude Code can't say, the estimate with why. 59b (v1.97): c3code-server's /api/context, for a Claude thread whose session runs, asks Claude Code and answers "asking" with c3code's estimate meanwhile; asked again within ten seconds, Claude Code's own count ("own"), or the estimate with why it couldn't say; the remote page has "What's in the context?" under the thread; c3 tui's "What's in the context?" waits a moment for Claude Code's own count. |
| 60. A background task's output | Done (v1.94-v1.95): providers/claude_stream writes `get_task_output`; engine/turn's `turn_task_output` asks and its answer goes to the sink (the output, its size, whether it's only the end; or why not); on the desktop, "Show the output of X" in the command palette (features/task_output_ui), for the first background task running in the thread, opens a window with it, asked again every three seconds while the task runs and once more when it ends. 60b (v1.95): c3code-server's POST /api/task_output asks, and the thread's "task_output" has the answer (the task, its output or why not, its size, whether it's only the end); the remote page has Output beside each task's Stop, its output shown under the thread and asked again every three seconds while it runs; c3 tui has "Show a background task's output..." in its palette, its last lines in a box, asked again as it runs. |
| 61. A message while it works | Done (v2.04, 61a; v2.05, 61b): providers/claude_stream writes a user message with `priority: "next"`; engine/turn's `turn_steer` sends it into Claude Code's running turn, or Codex's `turn/steer` (its thread, its turn's id, one at a time), and a refusal goes to the sink (`steer_failed`); on the desktop, Enter while a Claude or Codex thread works sends it in, said ("Sent while it works: it takes it at its next step"); if Codex says its turn had just ended, it's queued and goes as the next message; ACP agents, and a message with images or a command's output, queue as before. Also: a Codex error answer to "Which hooks run here?" is said (62a missed it). 61b: c3code-server's POST /api/send sends it into the running turn (`while_working`), and says it, or that it goes as the next message; the remote page's message box and c3 tui's say Enter sends it in while the agent works |
| 62. Which hooks run | Done (v2.02-v2.03): providers/claude_stream writes `get_hooks_listing`; engine/turn's `turn_hooks` asks it, or Codex's `hooks/list` for the thread, and passes the answer to the sink; work/hooks_list (portable) words each list (each hook's event, matcher, what it runs and where it's set, how long it may take; those off; Codex's not trusted yet, or changed since; the files it couldn't read, its warnings); on the desktop, "Which hooks run here?" in the command palette (features/hooks_view) says it in the thread. 62b (v2.03): c3code-server's GET /api/hooks asks the thread's agent ("asking"), and asked again a moment later says its list (work/hooks_list); the remote page has "Which hooks run here?" under the thread; c3 tui has it in its palette, in the document view. |
| 63. The agents' warnings about their own setup | Done (v2.00-v2.01): providers/codex_rpc passes on `configWarning`, `windows/worldWritableWarning` and `guardianWarning`, and providers/claude_stream Claude Code's `notification`; work/agent_say words them (the settings file and its line, and Codex's advice; the folders its sandbox can't protect; its safety checks' warning; Claude Code's text, `high` and `immediate` as warnings); the desktop says each in the thread, without the agent's name twice, and announces warnings for a screen reader. 63b (v2.01): c3code-server says them in the thread from the same core (work/agent_say), without the agent's name twice; the remote page and c3 tui show them in the conversation, as the thread's other entries. Nothing on the server, the page or c3 tui needed changing beyond that: this release adds their checks. |
| 64. Codex's sandbox on Windows | Done (v2.06, 64a, the whole of it: 64b was dropped at v2.05, see Round 15): work/win_sandbox (portable) words readiness and setup; engine/turn asks `windowsSandbox/readiness` as a Codex thread opens when the front end says it runs on Windows (`TurnOpts.win_sandbox`), `turn_sandbox_setup` sends `windowsSandbox/setupStart`, and `windowsSandbox/setupCompleted` (passed on by providers/codex_rpc) goes to the sink (`sandbox`); on the desktop, the thread says it once if it isn't set up, two palette commands set it up (as an administrator, as you), and the agent doctor asks it too |
| 65. What the agent may do here | Done (v2.07, 65a; v2.08, 65b): work/perm_rules (portable) writes Claude Code's `list_permission_rules` answer (its rules by allow, ask and deny, each with its reading and where it's set; the extra folders; the settings files it skipped) and Codex's `config/read` answer (the thread's own approval and sandbox from c3code's mode first, then what its settings say, and the file each is set in) as Markdown; providers/claude_stream writes the request; engine/turn's `turn_permissions` asks either agent and its answer goes to the sink (`permissions`); on the desktop, "What may the agent do here?" in the palette. Also: "Which hooks run here?" showed its list under the heading "Context" (62a); it's "Hooks here". 65b: c3code-server's GET /api/permissions asks, then says the answer (for Codex, the thread's approval and sandbox as engine/turn opens it); the remote page's and c3 tui's "What may the agent do here?" |
| 66. What's running now | Done (v2.09, 66a; v2.10, 66b): work/running_now (portable) keeps the step that runs (since when; Claude Code's `tool_progress` counts it), a Codex command's last line of output (`item/commandExecution/outputDelta`) and a hook that runs (`hook_started`, `hook/started`, until `hook_response`, `hook/completed`), and says it as of a moment; providers/claude_stream and providers/codex_rpc pass those on; engine/turn keeps it (`Turn.rn`) and gives it to the sink (`running`) as it changes; on the desktop, the status line says it after the turn's time, and the status line is a status bar for a screen reader (`C3Status`). 66b: c3code-server says it in a thread's JSON and its events (`running`), each second a step's time goes on; the remote page under the thread; c3 tui in the message box's title |
| 67. A rewind the agent remembers | Done (v2.13, 67a; v2.14, 67b): engine/turn gives each Claude message c3code sends its own `uuid` and keeps Claude Code's last entry so far, and says each turn's own ids to the sink (`turn_ids`: Claude Code's session, its last entry before the turn and the turn's prompt; Codex's thread and turn), which the desktop keeps in the thread's log; work/rewind finds them for a turn; a rewind with them forks up to there (engine/agent_cmd: `--resume-session-at`, `--resume-drops-turn`; engine/turn: Codex's `thread/revert` on the fork, before anything is sent), and the sink says if it took (`rewind_result`); if not, the thread starts afresh with the conversation so far and the message goes again, said. 67b: c3code-server keeps each turn's ids as entries out of sight (`turn_ids`), keeps the fork's fields with the thread, starts the agent forked up to there, and starts afresh from its main loop if the agent refuses; its rewind says which, on the page and in c3 tui |
| 68. Claude Code's own model list | Done (v2.11, 68a; v2.12, 68b): work/claude_models (portable) reads Claude Code's initialize answer's `models` (each one's id, name, what it's for, and the effort levels it takes); engine/turn passes them to the sink (`claude_models`); on the desktop they're kept in index.json, the model picker lists them (the built-in list until a session has said), the effort picker lists only the levels the model takes, and a thread's model is shown by its name. The tests read the model menu through `C3_TEST_MENU_DUMP` (Wine gives another process no menu's items). 68b: c3code-server keeps the list (claude_models.json in its data folder) and a Claude thread's JSON lists its models (`models`); the remote page's Model picker; c3 tui's "Use another model on this thread..." lists them (or the model's id, as before) |
| 69. Codex takes on Claude Code's setup | Done (v2.15, 69a; v2.16, 69b): work/ext_import (portable) words what Codex finds (`externalAgentConfig/detect`: each item's kind, what it is, where, its details; all chosen but past conversations), builds the import's params from the chosen ones, and words how it went (`externalAgentConfig/import/progress` and `/completed`); engine/turn's `turn_ext_detect` and `turn_ext_import` ask, and the answers go to the sink (`ext_import`); on the desktop, "Set Codex up like Claude Code..." in the palette, a list to choose from (a screen reader reads it: `acc_list`), and how it went in the thread. 69b: c3code-server's GET /api/setup_from_claude asks, then says the items; POST brings the chosen ones over; the remote page's checklist; c3 tui's palette (all but past conversations, everything, or only one) |
| 70. A Codex skill turned off or on | Done (v2.17, 70a; v2.18, 70b): work/agent_commands keeps a Codex skill that's off, marked (not matched for the "/" menu); engine/turn's `turn_skill_set` sends `skills/config/write` (by its path), says what took effect to the sink (`skill_set`) and asks for the list again; on the desktop, "Turn a Codex skill off or on..." in the palette, a menu with a check by the ones that are on. 70b: c3code-server's GET /api/commands?all=1 lists the skills on and off, POST /api/skill turns one off or on, said in the thread; the remote page's list with a button each; c3 tui's palette |
| 71. A rewind's files without git | Done (v2.19, 71a; v2.20, 71b): c3code starts Claude Code with `CLAUDE_CODE_ENABLE_SDK_FILE_CHECKPOINTING=1`; providers/claude_stream writes `rewind_files` (by the turn's own prompt id, kept since 67a; dry run or not); engine/turn's `turn_rewind_files` sends it and its answer goes to the sink (`rewind_files`); work/rewind's `rewind_files_words` says it; on the desktop a rewind with no checkpoint of c3code's asks first (starting the session, resumed, if it isn't running), the question lists the files, and the new thread says which went back. 71b: c3code-server starts Claude Code the same way; GET /api/rewind_files says which files would go back (c3code's checkpoint, or Claude Code asked, a dry run, its answer shortly after), and POST /api/rewind with `"files": true` puts them back, said in the new thread; c3 tui's rewind question says it. The remote page has no rewind (see 65b). |
| 72. A declined request | Done (v2.21, 72a; v2.22, 72b): work/agent_say says Claude Code's `model_refusal_no_fallback` (`AS_DECLINED`, the request's uuid in id; one that wasn't yours, a warning); providers/claude_stream passes it on and gives each reply its message's uuid; engine/turn keeps the replies' uuids and, when a fallback takes some back (`retracted_message_uuids`), says so in the switch's words; on the desktop it's said as an error and the request is back in the message box (or the thread's draft, if it isn't the one in front). 72b: c3code-server says it as an error and keeps the request (`declined` in the thread's JSON and the list's, until the next message); the remote page and c3 tui put it in the message box if it's empty. |
| 73. Thinking as it goes | Done (v2.23, 73a; v2.24, 73b): work/running_now keeps that the model thinks (Claude Code's `thinking_tokens`: about how many so far; Codex's `item/reasoning/summaryTextDelta` and `summaryPartAdded`: its summary's heading once it has one) and says it first after a hook; providers/claude_stream and providers/codex_rpc pass those on; engine/turn ends it at a reply, a step, the reasoning done or the turn's end; on the desktop the status line says it. 73b: c3code-server, the remote page and c3 tui say what's running now from the same words (66b), so the thinking comes with it; checked there. |
| 74. What Codex says while it works | Done (v2.25, 74a; v2.26, 74b): work/running_now says an MCP tool's progress as the step's last words (`item/mcpToolCall/progress`) and a reply held for a safety check (`rn_held`, after a hook); providers/codex_rpc passes `item/mcpToolCall/progress` and `model/safetyBuffering/updated` on; engine/turn holds it while `showBufferingUi` is true, until the reply, a step or the turn's end, and says a faster model once (a note); on the desktop the status line says it. 74b: c3code-server, the remote page and c3 tui say what's running now from the same words (66b), and the note goes in the thread as other notes do; checked there. |
| 75. Codex reviews the changes | Done (v2.27, 75a; v2.28, 75b): providers/codex_rpc writes `review/start` (what's not committed, against a branch, one commit, or custom; inline) and reads `exitedReviewMode`'s review; engine/turn's `turn_review` sends it as the thread's turn (its start answered as a turn's: refused, said why), what's running now says "Codex is reviewing ..." when nothing else is, and the review comes as its reply under a heading; on the desktop "Have Codex review the changes..." (the default branch is origin's, the last commit `git log -1`). 75b: c3code-server's GET /api/review (its choices) and POST /api/review (one started, as the thread's turn); the remote page's and c3 tui's "Have Codex review the changes...". |
| 76. A turn's changes without git | Done (v2.29, 76a; v2.30, 76b): work/turn_changes (portable) counts a unified diff (by its hunks' lengths, so a removed "-- x" line isn't a file) and reads a RewindFilesResult, and says it as git's change summary; providers/codex_rpc passes `turn/diff/updated` on, providers/claude_stream writes the turn's dry run (`c3-rwf-chg`); engine/turn, with `TurnOpts.agent_changes` (no repository), says Codex's last diff of the turn as it ends and asks Claude Code for its turn's message as it ends, to the sink (`changes`); on the desktop it's the change summary (not a link). 76b: c3code-server starts the agent with `agent_changes` where the folder isn't a repository and says the summary as its change entry, with the files; the remote page and c3 tui show it from the thread, as git's. |
| 77. Codex's own goal | Done (v2.31, 77a; v2.32, 77b): work/codex_goal (portable) reads a ThreadGoal and says it (its use so far while it's active; its status when it changes); providers/codex_rpc passes `thread/goal/updated`, `thread/goal/cleared` and `turn/started` on; engine/turn's `turn_goal_set`, `turn_goal_status` and `turn_goal_clear` (origin "user"), the goal kept (`Turn.goal`) and to the sink (`goal`, `goal_failed`), and a turn Codex starts by itself made the thread's (`agent_turn`); on the desktop "Give Codex a goal..." (from the message box, with a budget), Pause, Resume and Clear. 77b: c3code-server's POST /api/codex_goal (given, paused, resumed, cleared) and `codex_goal` in the thread's JSON, its status said in the thread; the remote page's "Codex's goal..." panel; c3 tui's "Give Codex a goal..." and "Pause, resume or clear Codex's goal...". |
| 78. A project's MCP servers for Codex, whole | Done (v2.33): engine/agent_cmd's `codex_mcp_config` writes the project's MCP servers as Codex's config (`command`, `args`, `env`, `cwd`; or `url`, its `headers` as `http_headers`); engine/turn sends it in thread/start's, thread/resume's and thread/fork's `config` (providers/codex_rpc); `agent_cmd_codex` no longer puts them on Codex's command line (its `-c mcp_servers...` overrides are gone); the desktop gives them to the engine (providers/codex_engine), as c3code-server already did. |
| 79. When an MCP server asks, under Codex | Done (v2.34, 79a; v2.35, 79b). 79a: providers/codex_rpc reads `mcpServer/elicitation/request` (an MCP tool's run, `codex_approval_kind` `mcp_tool_call`: an approval, its arguments as Codex shows them; else a question: a form or a link) and `serverRequest/resolved`, and writes their answers (`persist` `session` for "always"); engine/turn makes them its `TurnApproval` (`mcp`) and `TurnAsk` (`codex`), and clears them when Codex takes them back; on the desktop the approval bar (Allow, "Allow for this thread", Deny; the project's command rules don't apply) and the question window, as Claude Code's. 79b: c3code-server says it as an MCP tool's run ("Waiting for approval to run an MCP tool"), and its approval JSON carries `mcp` and `always_label` ("Allow for this thread"; `always` only when Codex offers the thread); "Codex no longer needs that approval." when Codex takes it back; the remote page asks "Allow this MCP tool?" with that label; c3 tui's window is "Wants to run an MCP tool" with Yes, For this thread, No. Codex's questions needed nothing new there (the question that waits, as 38b's). Checked with the fake Codex: in the server's checks (the page too) and c3 tui's. |
| 80. Codex's Plan mode | Done (v2.36-v2.37). 80a: a Codex thread's Plan mode (mode 4, read-only sandbox, `collaborationMode` plan on its turns, Default once on the turn after); Codex's own questions as the form Claude's are, answered by their ids; its plan as Codex's plan to approve: Implement goes back to the mode before Plan and sends "Implement the plan.", Keep planning sends what's in the message box. Checked against Codex 0.172.0 and t138. 80b: the same on c3code-server (mode "plan", the mode before it kept across restarts, `codex_plan` in the approval, question kind "codex"), the remote page and c3 tui. |
| 81. Codex's web searches and the images it views | Done (v2.38). |
| 82. Claude Code's steps said by what they do | Done (v2.39): work/tool_detail (portable). |
| 83. A rule Claude Code keeps, forgotten | Done (v2.40-v2.41). 83a: work/settings_edit (portable) takes a rule out of its settings file, the rest as it was, and says what happened; on the desktop, "Forget a rule Claude Code keeps..." in the palette. 83b: GET /api/permissions lists the rules kept in a file; POST /api/permissions/forget (the thread's owner only: it changes a settings file on the server's computer); the remote page's Forget buttons; c3 tui's "Forget a rule Claude Code keeps...". |
| 84. Why Claude Code didn't start, from Claude Code | Done (v2.42), whole (it was 84a and 84b: see the plan of record). work/agent_health reads an error result's words and reason and gives the fix; c3code asks Claude Code for those results; the desktop, c3code-server, the remote page and c3 tui say them; a session is forgotten only when the conversation is gone. |
| 85. How full, by Claude Code's own measure | Done (v2.43, v2.44): the engine asks after each Claude Code turn; the desktop's meter, offer and insights go by its window and where it compacts (85a); c3code-server keeps them for each thread and says them, and the remote page and c3 tui show them (85b). |
| 86. Where Claude Code compacts, chosen for a thread | Done (v2.45, v2.46): the choice kept with the thread, given in the one --settings, off and on in the running session, a window as it resumes; on the desktop in Ctrl+K (86a); c3code-server keeps it and gives it in the thread's JSON, POST /api/thread/compact sets it, the remote page and c3 tui offer it (86b). |
| 87. A question on the side | Done (v2.47, v2.48): the engine and the desktop; c3code-server, the remote page and c3 tui. |
| 88. A message sent while it works, taken back while it waits | Done (v2.49, v2.50): the engine and the desktop; c3code-server, the remote page and c3 tui. |
| 89. Fast, chosen for a thread | Done (v2.51, v2.52): the engine and the desktop; c3code-server, the remote page and c3 tui. |
| 90. Another model when Claude's fails | Done (v2.53, v2.54): the engine and the desktop; c3code-server, the remote page and c3 tui. |
| 91. What Claude Code did to the repository, followed | Done (v2.55, v2.56): the engine and the desktop; c3code-server, the remote page and c3 tui. |
| 92. A hook's output as it runs | Done (v2.57): the engine, so the desktop, c3code-server, the remote page and c3 tui at once. |
| 93. Codex's subagents, when you turn them on | Done (v2.58): the core, so the desktop, c3code-server, the remote page and c3 tui at once. |
| 94. A question on the side, to Codex too | Done (v2.59): the core, so the desktop, c3code-server, the remote page and c3 tui at once. |
| 95. Sent to the background | Done (v2.60): the engine, so the desktop, c3code-server, the remote page and c3 tui at once. |
| 96. Claude Code's status | Done (v2.61): the engine, so the desktop, c3code-server, the remote page and c3 tui at once. |
| 97. Claude Code moved to another folder | Done (v2.62): the engine, so the desktop, c3code-server, the remote page and c3 tui at once. |
| 98. Codex's commands that outlive the turn | Done (v2.63): the core, so the desktop, c3code-server, the remote page and c3 tui at once. |
| 99. What an organization allows Codex | Done (v2.64): the core, so the desktop, c3code-server, the remote page and c3 tui at once. |
| 100. Codex in a thread's other repositories | Done (v2.65): the core and the desktop. |
| 101. A thread's other repositories, beyond the desktop | Done (v2.66): c3code-server, the remote page and c3 tui. |
| 102. Codex thinking on a local model, said as it thinks | Done (v2.67): the engine, so the desktop, c3code-server, the remote page and c3 tui at once. |
| 103. The agent's reasoning, beyond the desktop | Done (v2.68): the engine and c3code-server, so the remote page and c3 tui. |
| 104. Saved prompts, beyond the desktop | Done (v2.69): c3code-server, so the remote page and c3 tui. |
| 105. CI checks, beyond the desktop | Done (v2.70): work/ci_checks (portable), c3code-server, so the remote page and c3 tui. |
| 106. What Auto mode couldn't check | Done (v2.71): the engine, so the desktop, c3code-server, the remote page and c3 tui at once. |
| 107. Other people's pull requests, beyond the desktop | Done (v2.72): work/pull_reqs (portable), c3code-server, so the remote page and c3 tui. |
| 108. A thread's spending limit, beyond the desktop | Done (v2.73): work/thread_budget (portable), c3code-server, so the remote page and c3 tui. |
| 109. Ask the agent to fix this, beyond the desktop | Done (v2.74): c3code-server, so the remote page and c3 tui. |
| 110. Cost and cache, beyond the desktop | Done (v2.75): the engine, work/insights_calc (portable) and c3code-server, so the remote page and c3 tui. |
| 111. What to do next, beyond the desktop | Done (v2.76): work/next_steps (portable) and c3code-server, so the remote page and c3 tui. |
| 112. Sharpen what you typed, beyond the desktop | Done (v2.77): work/sharpen_brief (portable) and c3code-server, so the remote page and c3 tui. |
| 113. A project's test command, beyond the desktop | Done (v2.78): work/done_checks (portable) and c3code-server, so the remote page and c3 tui. |
| 114. Scheduled automations, beyond the desktop | Done (v2.79): work/automations_core (portable) and c3code-server, so the remote page and c3 tui. |
| 115. Phone notifications, beyond the desktop | Done (v2.80): work/push_req (portable) and c3code-server, so the remote page and c3 tui. |
| 116. Linear, beyond the desktop | Done (v2.81): work/linear_api (portable) and c3code-server, so the remote page and c3 tui. |
| 117. Quiet hours, beyond the desktop | Done (v2.82): work/focus and work/push_req (portable) and c3code-server, so the remote page and c3 tui. |
| 118. Project notes, beyond the desktop | Done (v2.83): work/project_notes (portable) and c3code-server, so the remote page and c3 tui. |
| 119. Linear's board, beyond the desktop | Done (v2.84): c3code-server, so the remote page and c3 tui. |
| 120. A thread saved as a prompt, beyond the desktop | Done (v2.85): work/saved_prompts (portable) and c3code-server, so the remote page and c3 tui. |
| 121. Bookmarks, beyond the desktop | Done (v2.86): c3code-server, so the remote page and c3 tui. |
| 122. Linear and the spec, beyond the desktop | Done (v2.87): work/linear_api (portable) and c3code-server, so the remote page and c3 tui. |
| 123. While you were away, beyond the desktop | Done (v2.88): work/away_digest (portable) and c3code-server, so the remote page and c3 tui. |
| 124. Search inside conversations, beyond the desktop | Done (v2.89): work/convo_search (portable) and c3code-server, so the remote page and c3 tui. |
| 125. The changes across projects, beyond the desktop | Done (v2.90): git/git_core (portable) and c3code-server, so the remote page and c3 tui. |
| 126. A thread exported to Markdown, beyond the desktop | Done (v2.91): c3code-server, so the remote page and c3 tui. |
| 127. A message that waits for another thread, beyond the desktop | Done (v2.92): c3code-server (work/sched_core's rule), so the remote page and c3 tui. |
| 128. Resend with another model, beyond the desktop | Done (v2.93): c3code-server, so the remote page and c3 tui. |
| 129. The agent doctor, beyond the desktop | Done (v2.94): work/agent_doctor (portable) and c3code-server, so the remote page and c3 tui. |
| 130. Spending on the remote page | Done (v2.95): c3code-server's `/api/spending` (its rows), the remote page and c3 tui. |
| 131. Cross-agent review, beyond the desktop | Done (v2.96): work/cross_review (portable) and c3code-server, so the remote page and c3 tui. |
| 132. Project context (AGENTS.md), beyond the desktop | Done (v2.97): work/project_notes (portable) and c3code-server, so the remote page and c3 tui. |
| 133. Past messages, a thread like this one, a walk-through, beyond the desktop | Done (v2.98): work/explain (portable) and c3code-server, so the remote page and c3 tui. |
| 134. Model routing, beyond the desktop | Done (v2.99): c3code-server, so the remote page and c3 tui. |
| 135. Project settings, beyond the desktop (part 1) | Done (v3.00): c3code-server, so the remote page and c3 tui. Part 2 (the webhook, the daily budget) next. |
| 136. Project settings, beyond the desktop (part 2) | Done (v3.01): c3code-server, so the remote page and c3 tui. |
| 137. A thread as a web page, beyond the desktop | Done (v3.02): work/share_page (portable) and c3code-server, so the remote page and c3 tui. |
| 138. Replay the last turn, beyond the desktop | Done (v3.03): c3code-server, so the remote page and c3 tui. |
| 139. Background processes, beyond the desktop | Done (v3.04): c3code-server, so the remote page and c3 tui. |
| 140. GitHub and Linear, beyond the desktop | Done (v3.05): c3code-server, so the remote page and c3 tui. |
| 141. Ralph and triage loops, beyond the desktop | Done (v3.06): c3code-server, so the remote page and c3 tui. A triage's fix batch and GitHub labels after. |
| 142. A triage's fix batch and GitHub labels, beyond the desktop | Done (v3.07): c3code-server, so the remote page and c3 tui. |
| 143. Reviewing the changes on the remote page | Done (v3.08): the remote page; c3code-server and c3 tui have it. |
| 144. Loops on the remote page | Done (v3.09): the remote page; c3code-server and c3 tui have them. |
| 145. The board and task batches on the remote page | Done (v3.10): the remote page; c3code-server and c3 tui have them. |
| 146. Races on the remote page | Done (v3.11): the remote page; c3code-server and c3 tui have them. |
| 147. Sharing and comments on the remote page | Done (v3.12): the remote page; c3code-server and c3 tui have them. |
| 148. Handoffs on the remote page | Done (v3.13): the remote page; c3code-server and c3 tui have them. |
| 149. Rewind, undo and redo on the remote page | Done (v3.14): the remote page; c3code-server and c3 tui have them. |
| 150. The spec, project memory and worktrees on the remote page | Done (v3.15): the remote page; c3code-server and c3 tui have them. |
| 151. Plugins on the remote page | Done (v3.16): the remote page; c3code-server and c3 tui have them. |
| 152. Agent teams on the remote page | Done (v3.17): the remote page; c3code-server and c3 tui have them. |
| 153. Trace settings on the remote page | Done (v3.18): the remote page; c3code-server and c3 tui have them. |
| 154. Local models on the remote page | Done (v3.19): the remote page; c3code-server and c3 tui have them. |
| 155. Team packs on the remote page | Done (v3.20): the remote page; c3code-server and c3 tui have them. |
| 156. Plain language on the remote page | Done (v3.21): the remote page; c3code-server and c3 tui have it. |
| 157. The outline and taking over a desktop's thread on the remote page | Done (v3.22): the remote page; c3code-server and c3 tui have them. |
| 158. A goal's checkpoints and the agents' limits on the remote page | Done (v3.23): the remote page; the server lists a goal's checkpoints. |
| 159. c3 tui catches up (1) | Done (v3.24): c3 tui; c3code-server and the remote page have them. |
| 160. c3 tui catches up (2) | Done (v3.25): c3 tui; c3code-server and the remote page have them. |
| 161. Codex without -c | Done (v3.26): the desktop, c3code-server (so the remote page and c3 tui). |
| 162. The parsers fuzzed | Done (v3.27): the portable modules (all of c3code's clients); make test. |
| 163. Another account's conversation | Done (v3.28): the desktop, c3code-server (so the remote page and c3 tui). |
| 164. The server's requests fuzzed | Done (v3.29): the portable core (core/http, which the desktop's remote threads share); c3code-server's checks. |
| 165. An agent that can't be run | Done (v3.30): the portable core (work/agent_health, which the desktop and c3code-server share). |
| 166. Structured findings | Done (v3.33): 166a, the portable core; 166b, the desktop; 166c, c3code-server, the remote page, c3 tui. |
| 167 | v3.31 | *Done.* 166a. A review's findings, the core: work/review_findings, its unit tests and make fuzz | 166 |
| 168 | v3.32 | *Done.* 166b. Findings on the desktop: a list by severity in Review changes, filtered, each on its line in the diff; the cross-agent review and the review gate produce them | 167 |
| 169 | v3.33 | *Done.* 166c. Findings on c3code-server, the remote page and c3 tui; feature 166 is done | 168 |

**The plan of record is complete (v1.44):** every step of it is done, stages J to P. What's known and open, carried over: the review gate asks with a desktop dialog (it isn't on c3code-server or in c3 tui); on the server, races, loops other than goals, and plain trials live while it runs (goals and agent teams are kept); the TUI test's rewind check failed intermittently before v1.11 and hasn't since (its evidence trap stays armed). *Since: the review gate everywhere at v1.46 (28), what a restart keeps at v1.47 (29), screen readers at v1.48-v1.49 (30), the rewind check closed at v1.50 (31): round 4 is complete. What was still open (the terminal's grid for screen readers; trying them on Windows) is round 5's 34 and 35, written at v1.50, below.* The next round's plan starts here, written down before its work does (rule 1 below). *Written at v1.44: round 4, below.*

## Round 4: closing what's open (written at v1.44, before its work)

Round 3's plan is done; what it left open is small, known, and each piece is a promise c3code doesn't yet keep in every
front end. So round 4 adds no new kinds of work: it makes the existing ones whole, before a round 5 is researched.

**28. The review gate everywhere (M).** The gate (a second agent reviews the diff before a commit) is the one desktop
workflow c3 tui lacks, because it asks with a dialog. Its logic moves to a portable module (the prompt, the verdict, the
findings), and the question becomes something that waits for you, as approvals do, which the server can hold and any
front end can answer. The desktop first (on the new core, unchanged to you), then the server and c3 tui.

**29. Nothing lost on a restart (M).** On c3code-server, goals and agent teams survive a restart; races, the other loops
and plain trials don't. They're saved as they change, and come back held: a loop paused where it was, a race with its
attempts' worktrees and what was judged, a trial still waiting to report. Nothing restarts an agent by itself.
*Added at v1.46, before the work:* the review gate's question too (v1.46 left a commit waiting for you to be lost in a
restart: the same loss). It comes back still waiting; a review that was under way is lost, and said so (the commit didn't
happen: commit again). What's interrupted says so: an attempt "interrupted", a judge that was reading "ask again", a
trial "held"; each has its way to go on (a loop: resume; a race: go on, the interrupted attempts told to carry on; a
trial: go on, or the report as things stand), in the API and in c3 tui.

**30. Screen readers (L).** Round 3's accessibility feature stopped short of screen readers for the lists c3code draws
itself. Active Accessibility (IAccessible, answered on WM_GETOBJECT) rather than a native UI Automation provider: it's a
COM interface plain C can implement in one place, Windows' UI Automation proxies it to every current screen reader, and
Wine's oleacc implements the client side, so the regression tests can read back what a screen reader would. The main
window first (30a), then the other custom-drawn windows on the same provider (30b).

**31. The rewind check, settled (S).** The TUI test's rewind check failed intermittently before v1.11 and not since.
It's run until it fails or 100 runs pass: a failure is diagnosed from the evidence trap and fixed; 100 passes close it as
not reproducible, with the trap left in place.

Why this order: 28 is the only gap in what a front end can do, so it goes first; 29 is about not losing work; 30 is the
largest, and nothing else waits for it; 31 is a matter of runs, last.

## Round 5: what the agents tell us, and screen readers finished (written at v1.50, before its work)

Research in November 2026. Trust is still falling as use rises: in Stack Overflow's 2026 survey, 46% of developers don't
trust AI output (31% in 2024), and favourable views are down to 60%. The agents c3code drives keep changing underneath it:
Claude Code's `claude -p` now exits 1 with its error printed when it fails to start, or when its writes are lost (they
used to exit 0 with nothing), and since 2.1.318 it says when a claude.ai sign-in will end (`claude auth status`'s
`loginExpiresAt`; `credential_expires_at` in `-p`'s JSON result). An unattended loop or goal that stops with "the agent
stopped" and no reason is exactly the output that costs trust. And round 4 left two things open in feature 30. So round 5
is small, and adds no new kinds of work.

**32. When an agent fails, say why (M).** Today a turn whose agent process ends early says "the agent stopped". It
should say how: the exit code and the last lines the agent wrote to stderr (capped, as the trace's content is), in the
thread, the trace and what needs you. And the sign-in: c3code asks `claude auth status` (once a day, and in the doctor),
and from a week before `loginExpiresAt` it's something that needs you (*corrected at v1.50, before the work:* Claude Code says a sign-in can end up to three days before that time, so three days' warning could come too late) ("sign in again: `claude auth login`"; for a
server or a schedule, `claude setup-token`). On the desktop, c3code-server (its owner's) and c3 tui, from one portable
reading of both (work/agent_health).

**33. The remote page goes on (S).** Feature 29 brought races and plain trials back held after a restart, and said the
remote page can't go on with them: it has neither view. It gets both, as lists, with "go on" (and the trial's "the report
now"), over the API that exists. *Widened at v1.51, before the work:* the API has no list of trials (only one by its number), so
c3code-server gains GET /api/held: what a restart held that you can go on with (the races, for its owner; the trials, in
threads you can send in), which c3 tui can use too; and the page shows the agent's sign-in notice from /api/me (32 left it
out of the page).

**34. Screen readers, the terminal (M).** A screen reader reads a terminal as a document, which Active Accessibility
can't describe: it needs UI Automation's text pattern. The terminal's window answers WM_GETOBJECT's UiaRootObjectId with
a provider in plain C (IRawElementProviderSimple, ITextProvider, ITextRangeProvider over the grid's rows: document range,
lines, words, the caret as the selection), and raises a text-changed event when output arrives. Wine 9 has
uiautomationcore, so the tests read it back from another process, as for 30; if Wine's client can't read the text
pattern, the test says so and 35 is where it's checked.

**35. Screen readers, on Windows (S).** Everything in 30 and 34 has only been read back through Wine. The probes run on
Windows 10 or 11 against the release's c3code.exe (on a Windows machine linked to the session, with its owner's
permission); a UI Automation probe joins tests/acc_probe.c, since Narrator reads through UI Automation. What differs from
Wine is fixed and written down here. *Widened at v1.53, before the work:* the
Windows machine linked to the session has its owner's own c3code data, so c3code gains C3CODE_DATA_DIR (a data folder
of its own for a run: the check's, nothing of theirs read or changed), and a small driver (tests/sr_check.c) starts it
there, opens the terminal and runs the probes: Active Accessibility (acc_probe), and UI Automation, as Narrator reads it,
for the main window's tree and the terminal's text pattern (uia_probe). Narrator, NVDA and JAWS themselves aren't run:
their speech can't be read back; what they're given is.

Why this order: 32 is about the trust c3code exists for, and the agents' changes are already shipped; 33 closes a gap
round 4 named; 34 then 35, since 35 checks 34 too.

## Round 6: Claude asks you (written at v1.54, before its work)

Research in November 2026, and a gap it found in c3code. Since Claude Code 2.1.302, `claude -p` with no way to ask
someone (no `--permission-prompt-tool`) denies whatever needs approval, without a word to anyone. c3code starts Claude
Code exactly so: a Claude thread in the default mode can't edit a file or run a command it isn't allowed already, and
neither the thread nor you hear why. Codex and the ACP agents ask c3code and you answer; Claude doesn't, because c3code
never asked to be asked. Claude Code's protocol for it is the Agent SDK's: started with `--permission-prompt-tool
stdio`, it sends a `control_request` (`can_use_tool`: the tool, its input, why it asks, the rules it suggests for
"always") and waits for c3code's `control_response` (allow, with the input, as Claude Code 2.1 requires; or deny, with
why). The same channel carries an MCP server's questions (`elicitation`: a form, or a link to open), which today go
unanswered. And auto mode, where a classifier reviews each action, is now Claude Code's starting mode in a terminal;
c3code's mode picker doesn't offer it.

**36. Claude asks you: approvals (L).** Claude's requests answered as the other agents' are, everywhere: the core
(providers/claude_stream reads `can_use_tool` and `control_cancel_request`, and writes the answers; engine/turn makes
them the approvals every front end already has), then the desktop (36a); c3code-server and c3 tui (36b). Always means
Claude Code's own suggested rules (`permission_suggestions`, sent back as `updatedPermissions`), unless the request says
not to offer it (`suppress_always_allow_rule`).

**37. Auto mode for Claude (S).** The mode pickers offer `auto`; a request the classifier sends you says it's the
classifier's (`decision_reason_type`), with its reason.

**38. When an MCP server asks you (M).** `elicitation` requests: a form, built from the schema's top level (text,
numbers, yes or no, a choice from a list; what's required), or a link, shown for you to open yourself; answered accept
(with what you filled in), decline or cancel. On the desktop, c3code-server and c3 tui.

Why this order: 36 is a gap in what c3code already promises (approvals for every agent), and the others come through
the same channel it opens.

## Round 7: Claude's questions and plans (written at v1.59, before its work)

Research in November 2026 (Claude Code's Agent SDK guide "Handle approvals and user input", its permissions guide and
its hooks reference), and what round 6 left open. Round 6 gave Claude a way to ask c3code; two of the things it asks
through it are still shown as plain approvals that can't be answered properly.

- **Claude's own questions.** When Claude needs you to choose (most often in plan mode), it calls AskUserQuestion,
  which reaches c3code as a `can_use_tool` like any approval: 1 to 4 questions, each with a short header (12
  characters at most), 2 to 4 choices with a label and what it means, and whether several may be chosen. The answer is
  an allow whose `updatedInput` carries the questions back and `answers`: each question's text to the chosen label
  (several joined with ", "), or your own words in place of a label. No mode or rule answers it for you: `dontAsk`
  denies it. Today c3code shows "AskUserQuestion" as an approval with nothing to choose from, and Yes sends no answer.
- **Claude's plan.** In plan mode, Claude ends its planning with ExitPlanMode, whose input is the plan. c3code shows
  "ExitPlanMode" and no plan: you approve what you can't see. A deny carries a message Claude reads, which is how
  "keep planning, and change this" is said.
- **Open from earlier rounds.** On the desktop, an MCP server's question isn't in everything that needs you (38); the
  desktop's traces don't say how an agent ended (32).

Considered, not in this round: Claude Code's PreToolUse `defer` (a `-p` run ends with the question pending, `stop_reason`
`tool_deferred`, and is resumed with `--resume` once it's answered) would let a question outlive c3code or the server
restarting; it needs a hook c3code installs into Claude Code's settings, so it waits for its own round. AskUserQuestion's
option previews (HTML or markdown mockups) aren't asked for: c3code is text.

**39. Claude's questions (M).** The question read as one (providers/claude_stream: a `can_use_tool` for AskUserQuestion
becomes a question, not an approval), its form from work/mcp_ask (which gains choosing several, and a choice that takes
your own words), the engine's question (engine/turn: a question now has its kind, an MCP server's or Claude's, and
answers each as its asker takes it). The front ends already draw the MCP server's form; they draw these the same way.
The desktop first, with both kinds listed in everything that needs you (39a); c3code-server, its page and c3 tui next
(39b).

**40. Claude's plan, to approve (M).** ExitPlanMode shown as the plan: in the thread, and in the approval, in full.
Approve (with Claude Code's suggested mode, when it sends one), or Keep planning with what you'd change, sent as the
deny's message. The thread's mode follows Claude Code's status (`permissionMode`) once the plan is approved. *To check at
the start of the work:* the suggestions ExitPlanMode's request carries, and the status message after it, against
Claude Code itself; the fake is changed to match. *Checked at v1.60, before the work, in Claude Code 2.1.332's own
build:* ExitPlanMode's declared input no longer holds the plan (only a deprecated `allowedPrompts`), but before asking,
Claude Code adds `plan` (its text) and `planFilePath` (where it's saved) to the input it sends; approving a plan comes
with a suggestion of the form `{"type":"setMode","mode":...,"destination":"session"}`, the mode to work in after it. So
c3code reads the plan from `plan`, and offers the suggested mode as Approve's second form ("Approve, then accept
edits"), the way Always is offered for other approvals.

**41. The desktop's traces say how an agent ended (S).** As c3code-server's do since v1.51. *Checked at v1.63, before the work:* the
desktop says how an agent ended in the thread (its exit code, its error, and what fixes it) but never closes the turn
in the engine, so a turn whose agent exits early is never written as a trace at all, not only without its reason. So
41 closes the turn's trace when the process ends with the turn still open, and as c3code-server's does, the span's
error is the exit message ("Claude stopped (exit code 1): ..."), or "the agent stopped" when there's no error to say;
the fix stays in the thread (the span's status message is one short line). The plan row's "and its fix" is corrected
to match.

Why this order: 39 and 40 are things c3code shows today that can't be answered, 39 first since 40's plan often follows
its questions; 41 is small and closes 32.

## Round 8: what the agents say while they work (written at v1.64, before its work)

Research in November 2026, against the agents themselves: the Agent SDK's own types (`@anthropic-ai/claude-agent-sdk`
0.3.332, for Claude Code 2.1.332) and Codex's protocol as its binary writes it (`codex app-server generate-json-schema`,
Codex 0.172.0). Claude Code's stream now carries about 40 kinds of message; c3code reads ten and drops the rest
without a word. Codex's app-server sends 87 kinds of notification; c3code reads eight. Most of what's dropped is
bookkeeping, but some of it is the agent telling you something you'd want to know, and c3code keeps it from you:

- **Limits.** Claude Code sends `rate_limit_event` (`rate_limit_info`: `allowed`, `allowed_warning` or `rejected`;
  which limit: five_hour, seven_day...; how much is used; when it resets; whether extra usage is on). Codex sends
  `account/rateLimits/updated` (a primary and a secondary window, each with `usedPercent`, its length and `resetsAt`;
  credits). Today a turn stopped by a limit just ends, and nothing warns you before.
- **Retries.** Claude Code sends `system` `api_retry` (attempt, of how many, the wait, the error) while it retries
  an API error; Codex sends `error` with `willRetry`. Today the thread sits silent, sometimes for minutes.
- **What was refused or switched.** Claude Code sends `system` `permission_denied` when auto mode's classifier or a
  rule refuses an action (the tool, why, and the message Claude gets); `model_refusal_fallback` when it changes model
  after a refusal; `informational` (info, notice, suggestion or warning); and `session_writes_lost` when a full disk
  means the session can't be resumed. Codex sends `model/rerouted`, `warning` and `deprecationNotice`. Today none of it
  shows; in auto mode, an action refused is invisible unless Claude mentions it.
- **Work that outlives the turn.** Claude Code runs subagents and long commands in the background; it says when one
  starts (`task_started`), how it goes (`task_progress`), and how it ended (`task_notification`: completed, failed or
  stopped, with a summary and its output file), often after the turn that started it is over. c3code's subagents list
  (features/subagents) follows only the Agent tool calls of the turn in progress, and forgets them when the next one
  starts.

Considered, not in this round: Claude Code's `prompt_suggestion` (a next prompt it suggests) and Codex's thread
goals; c3code has its own next steps and goals. `tool_progress` and `hook_started` are for a progress line c3code
already has in its own terms.

**42. Limits and retries, said (M).** One portable reading of both agents' limits (work/agent_limits: which limit, how
much is used, when it resets, whether it stopped you), and of their retries. A warning (Claude's `allowed_warning`,
or Codex at 80% used or more) is said once per limit and window; a limit reached is something that needs you, with
when it resets; while an agent retries, the thread's working line says so ("Retrying, 2 of 10, in 8s: the API is
overloaded"). The desktop first (42a); c3code-server (the thread's and the agent's limits in the API), its page and
c3 tui next (42b).

**43. What was refused or switched, said (M).** An action auto mode or a rule refused, in the thread as a step that was
refused, with why (and in the trace as a failed tool step); a change of model, Claude's or Codex's, with why; the
agents' warnings and notices as notices; a session that can't be resumed (its writes lost), as something that needs
you. The desktop first (43a); c3code-server, its page and c3 tui next (43b).

**44. Work that outlives the turn (M).** Claude's background tasks, followed from `task_started` to
`task_notification` across turns: listed under the thread while they run, their end said in the thread (with the
summary, and the output file to open), and something that needs you if one failed. *To check at the start of the
work:* which of these messages `claude -p` with stream-json input sends between turns, against Claude Code itself; the
fake is changed to match. The desktop first (44a); c3code-server, its page and c3 tui next (44b). *Checked at v1.68, before the work, in
Claude Code 2.1.332's own build:* a headless run writes its queued SDK events (`task_started`, `task_progress`,
`task_notification`, `background_tasks_changed`) to its output as soon as they're queued, from a listener on the queue,
not at the end of a turn, so they do arrive between turns. `task_notification` carries the end (completed, failed or
stopped), a summary, the output file and what it used; `background_tasks_changed` the tasks still running (each with its
kind and description); `ambient` ones are Claude Code's own housekeeping, and c3code leaves them out. The fake sends
them the same way.

Why this order: 42 first, since a limit stops work outright and today nothing says so; 43 is what auto mode, now the
default for most plans, does without asking; 44 is the largest and needs checking against Claude Code first.

## Round 9: what the agents set up, and what they plan (written at v1.70, before its work)

Research in November 2026, against the same builds as round 8 (the Agent SDK's types for Claude Code 2.1.332; the schema
Codex 0.172.0 writes; Claude Code's own binary for its flags). What round 8 left out, and what it showed is still
silent:

- **MCP servers that didn't start.** c3code sets up MCP servers for both agents (features/mcp, core/mcp_config). Claude
  Code's `system` `init` message lists them, each `connected`, `failed`, `needs-auth`, `pending` or `disabled`; Codex
  sends `mcpServer/startupStatus/updated` (`starting`, `ready`, `failed` or `cancelled`, with the error, and
  `reauthenticationRequired` when it needs signing in again). Today a server that failed is simply missing: its tools
  aren't there, and nothing says why. Claude Code signs a server in with `claude mcp login <name>` (since 2.1.185).
- **Codex's plan.** Codex sends its plan as it goes (`turn/plan/updated`: each step `pending`, `inProgress` or
  `completed`, and why it changed). The ACP agents' plans are shown as a checklist on every front end (the engine's
  `plan`); Codex's isn't read at all.
- **Hooks that failed or blocked.** Claude Code runs hooks (yours, a plugin's, a project's); with
  `--include-hook-events` it says how each ended (`hook_response`: success, error or cancelled, its exit code and
  output). Codex says the same (`hook/completed`: completed, failed, blocked or stopped, with its output). A hook that
  blocks a step or fails today leaves the agent behaving oddly, with no word why.

Considered, not in this round: Codex's automatic approval review (`item/autoApprovalReview/*`), which its own schema
marks unstable and "expected to change soon"; it waits until the shape settles.

**45. MCP servers that didn't start (M).** Read from both agents (work/mcp_status, portable): a server that failed,
or needs signing in, said in the thread once per session (its error, and what fixes it: `claude mcp login <name>`, or
signing in again for Codex), and something that needs you while it lasts. The desktop first (45a); c3code-server, its
page and c3 tui next (45b).

**46. Codex's plan (S).** `turn/plan/updated` becomes the engine's `plan` (the checklist the ACP agents' plans already
use: done, now, to do), with why it changed in the thread. The desktop first (46a); c3code-server, its page and c3 tui
next (46b).

**47. Hooks that failed or blocked (S).** Claude Code started with `--include-hook-events`; its `hook_response` and
Codex's `hook/completed`, when one failed or blocked (not each success), said in the thread with which hook, on what
event, and its output, cut short. The desktop first (47a); c3code-server, its page and c3 tui next (47b).

Why this order: 45 is the one that most often leaves you puzzled (an agent that "can't" do what it could yesterday);
46 is small and makes Codex's long turns readable; 47 is rarer, but the hardest to work out alone.

## Round 10: the agents' own commands, and what they recall (written at v1.76, before its work)

Research in November 2026, against the same builds as rounds 8 and 9 (neither agent has a newer release: Claude Code
2.1.332, its Agent SDK 0.3.332, Codex 0.172.0). What c3code still leaves out:

- **The agents' own commands and skills.** c3code's "/" menu lists only its own saved prompts (features/saved_prompts).
  Claude Code's `init` names its slash commands (`slash_commands`: built-in ones, your skills, plugins' commands);
  the reply to the `initialize` control request gives each with its description and argument hint (`commands`:
  SlashCommand), and `commands_changed` sends the list again when it changes mid-session (skills found as it works in
  a subfolder). `terminal_slash_commands` names the ones bound to a terminal, which other front ends should hide. Codex
  lists its skills (`skills/list`: each with its name, description, path, scope, and whether it's on), says when they
  change (`skills/changed`), and takes one as input (`{"type":"skill","name","path"}`). Today none of these is offered.
- **What a local command says.** When you send Claude Code a command it answers itself (`/usage`, `/cost`, `/context`),
  its answer comes as `local_command_output`, and c3code drops it: the command seems to do nothing.
- **A conversation that starts again.** Claude Code sends `conversation_reset` (with the new conversation's id) after
  `/clear`, after a plan approved with a fresh context, and for a fresh session. c3code doesn't read it, so the thread
  doesn't say the agent's context was cleared, and what's resumed next may not be what Claude Code is on. *To check at
  the start of the work:* which session id Claude Code goes on with after a reset, against Claude Code itself.
- **What Claude Code recalled.** With memory on, Claude Code says which memories it brought into a turn
  (`memory_recall`: each file and its scope: personal, team or organization). Today that's invisible.
- **A sign-in that finished.** An MCP server's link question (feature 38) waits for you to choose "I've done it";
  Claude Code says when the server confirms it (`elicitation_complete`), and c3code could close the question itself.

Considered, not in this round: `tool_progress` (c3code's working line already counts the seconds), `thinking_tokens`
(an estimate, not news), `prompt_suggestion` (as at round 8), and running the desktop tests side by side (the owner
chose, at v1.76, to keep them in turn and skip them for server-only releases instead).

**48. The agents' own commands and skills, in the "/" menu (M).** Claude Code's commands (from the `initialize` reply,
then `commands_changed`; the terminal-only ones left out) and Codex's skills (`skills/list`, then `skills/changed`),
read by work/agent_commands (portable), listed in the "/" menu after your saved prompts, each with its description;
choosing one puts it in the message box (Claude: `/name `, its argument hint shown; Codex: sent as the skill). A local
command's answer (`local_command_output`) said in the thread. The desktop first (48a); c3code-server (the thread's
commands in the API), its page and c3 tui next (48b).

**49. A conversation that starts again (S).** `conversation_reset`, said in the thread ("Claude's context was cleared:
it starts again from here", with why), and the thread follows what Claude Code goes on with, so the next resume is
right. The desktop first (49a); c3code-server, its page and c3 tui next (49b).

**50. What Claude Code recalled, and sign-ins that finished (S).** `memory_recall`, said in the thread (which memories,
and whose); `elicitation_complete` closes the MCP server's link question by itself, and says so. The desktop first
(50a); c3code-server, its page and c3 tui next (50b).

*Changed at v1.78, before either shipped:* 49 and 50 ship together, as v1.79 (49a, 50a) and v1.80 (49b, 50b), and
v1.81-v1.82 aren't used (moved on by one at v1.79, for the fix below: v1.80 and v1.81). Why: both are small and change the same files (work/agent_say, Claude Code's stream reader,
the turn engine, the fake), and they were written one after the other, so a release of one alone would carry half of
the other. *Checked at v1.78, in Claude Code 2.1.332's own build, for 49:* a headless run sends `conversation_reset`;
its new conversation id is the session's new id (the message's `uuid` is the same), and what `--resume` needs next.

*Fix at v1.79 (written 26 November 2026, before its work): feature 51, from the owner's report that c3code didn't
connect to Claude, Codex or Grok.* c3code's own logs on that computer showed all three were signed out:
- Claude Code: "OAuth session expired and could not be refreshed".
- Codex: `token_expired`, "please log out and sign in again".
- Grok: "Authentication required".

Signing in again fixes that, but c3code made it hard to see:
- Claude Code (and OpenCode) were npm installs (`%APPDATA%\npm`, a `.cmd` shim). Starting one works (through
  `cmd.exe`), but `agent_exe_path` looks only for a `.exe`. So the doctor said "Not found", the daily sign-in check
  (`claude auth status`, roadmap 32) never ran, and nothing warned that Claude Code was signed out.
- The doctor's Codex handshake stops at `initialize`, which answers even when Codex is signed out.
- A turn that fails because the agent is signed out isn't said as "signed out: sign in". For Claude Code that is an
  assistant message with `error: "authentication_failed"`; for Codex, a 401 or `token_expired`.

What changes:
- `agent_exe_path` finds npm installs: npm's own native `claude.exe` for Claude Code, otherwise the `.cmd` shim, run
  through `cmd.exe`. It refreshes PATH first, as the launch does.
- The doctor asks Codex `account/read` (with `refreshToken`, which costs no tokens) and says signed in (which account)
  or signed out.
- Claude Code's `authentication_failed`, and Codex's own `error` notifications, are said as an error with how to sign
  in. engine/turn does this, so c3code-server and c3 tui say it too.

It ships before 49 and 50 because it stops c3code working at all for anyone whose agent signed out.

Why this order: 48 is the largest and most asked for (skills are how most people now extend the agents); 49 is a
correctness fix that 40 (plans) made likelier; 50 is small.

How the testing goes (the rule changed at v1.76): each "a" release changes the desktop app, so it runs the desktop
suite. A "b" release that changes only c3code-server and c3 tui ships on their checks. One that changes the remote
page runs the desktop suite too, because the desktop app serves the same page (features/remote).

## Round 11: signing the agents in, and what their accounts say (written at v1.80, before its work)

Research on 26 November 2026, after the owner's report that fix 51 answered. The builds are the same as round 10's:
neither agent has a newer release (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex 0.172.0). The owner's own computer
showed two more things. First, the agents' sign-ins end, and today the only fix is a terminal. Second, people run older
agents: that computer had Codex 0.164.0. What c3code still leaves out:

- **Signing in, from c3code.** Fix 51 says an agent is signed out and names the terminal command. Both agents can be
  signed in through the protocols c3code already speaks:
  - Claude Code's control requests: `claude_authenticate` (`loginWithClaudeAi`) answers with a `manualUrl` and an
    `automaticUrl`; `claude_oauth_callback` takes the code a person pastes back (`authorizationCode`, `state`);
    `claude_oauth_wait_for_completion` answers when it's done. *Checked at v1.80, against Claude Code 2.1.332 itself,
    signed out in an empty home folder, at no cost in tokens:* `claude_authenticate` answers with both links, and
    `initialize`'s reply carries the account (`account`: email, organization, plan, provider).
  - Codex's app-server: `account/login/start` takes `chatgpt` (it answers with an `authUrl` to open) or
    `chatgptDeviceCode` (a `verificationUrl` and a `userCode`, for a computer without a browser: c3code-server).
    `account/login/completed` says how it went, `account/updated` says when the account changes, and `account/logout`
    signs out.
  - The ACP agents (Grok and the rest): ACP's `authenticate`, with the methods each agent names in `initialize`, as the
    doctor already uses for Cursor. *To check at the start of the work:* which methods Grok 1.0.62 names. Where an
    agent can sign in only in a terminal, c3code's own terminal runs its sign-in command.
- **Why Claude Code failed, from its own words for it.** Its assistant message carries `error` as a code:
  `authentication_failed`, `billing_error`, `account_on_hold`, `verification_required`, `oauth_org_not_allowed`,
  `model_not_found`, `cloud_credential_error`, `rate_limit`, `overloaded`. Fix 51 reads the words, which can change;
  the code doesn't. Each code has its own fix to say (a billing page, a model that isn't there, the cloud provider's
  sign-in).
- **When Claude Code's sign-in ends, from every turn.** Each `result` carries `credential_expires_at` (the end of the
  sign-in's refresh chain). Today c3code runs `claude auth status` once a day, and that check missed the owner's npm
  install until fix 51. Reading the date from each turn keeps the warning current for any install, c3code-server's
  included.
- **Which account.** Claude Code's `initialize` reply names the account, and Codex's `account/read` names it too (fix
  51's doctor already asks Codex). The thread could show which account an agent uses, which matters when someone has a
  work account and a personal one.

Considered, not in this round:
- A check of each agent's version against the one c3code was built with. Codex 0.164.0's app-server, generated from
  its own binary, has every method and notification c3code uses: it lacks only `account/securitySetup/read`, three
  `modelProvider/*` requests, `thread/search/partial` and `thread/section/changed`, and c3code uses none of them. So
  the gap does no harm today; the doctor already shows each version.
- Codex's `account/rateLimits/read` and `account/usage/read`: feature 42 already says limits as they arrive.

**53. Why Claude Code failed, and which account (S).** Claude Code's `error` codes read (providers/claude_stream),
each said with its fix (work/agent_health, portable, beside fix 51's reading of the words, which stays for the agents
that send only words). `credential_expires_at` read from each `result` and fed to the sign-in warning (roadmap 32), so
it no longer depends on `claude auth status`. The account from `initialize` (Claude) and `account/read` (Codex), kept
with the thread, and shown in its header and in the doctor. The desktop first (53a); c3code-server, its page and c3 tui
next (53b).

**52. Signing in from c3code (M).** Where c3code says an agent is signed out (fix 51, the doctor, the sign-in warning,
what needs you), it offers "Sign in". Claude Code: `claude_authenticate`, then its `automaticUrl` opened in the browser
(the agent runs on this computer, so its own callback works), then `claude_oauth_wait_for_completion`. Codex:
`account/login/start` with `chatgpt`, its `authUrl` opened, then `account/login/completed`. The ACP agents: ACP's
`authenticate`, or their sign-in command in c3code's terminal. The desktop first (52a). c3code-server next (52b): its
agents run on the server, where no browser opens, so Claude Code's `manualUrl` is shown and the code is pasted back
(`claude_oauth_callback`), and Codex uses `chatgptDeviceCode` (its link and code shown); the remote page and c3 tui offer
both.

*Changed at v1.82, before its work:* the account is said in the thread when its session starts (a line beside "session
started"), not in a header: a desktop thread has no header line to hold it, and c3code-server and c3 tui show the
thread's lines too.

*Changed at v1.84, before its work (52a):* checked against the agents themselves (Claude Code 2.1.332, Codex 0.164.0,
signed out, at no cost): `claude_authenticate` answers with both links, and `claude_oauth_wait_for_completion` answers
when the sign-in ends, either way (an error says why); Codex's `account/login/start` answers with an `authUrl` whose
callback is on 127.0.0.1:1455, then `account/login/completed`. Both agents' callbacks are on this computer, so the
process c3code starts for the sign-in stays open until it ends (ten minutes at most). For the ACP agents, c3code opens a
console window running the agent's own sign-in command (`grok`, `opencode auth login`...) rather than ACP's
`authenticate`: Grok can't be fetched into this workspace to check which methods it names, and its own sign-in is a
browser opened from a terminal. "Sign in" is offered in the command palette (one per agent), in what needs you (Enter
signs in, where it copied `claude auth login`), after a signed-out error in a thread, and in the doctor.

Why this order: 53 is small, and 52 builds on it. 52's "Sign in" goes where 53 says the cause, and the account 53 shows
is how a person sees that signing in worked.

How the testing goes: as in round 10 (rule 5, changed at v1.76). The fakes answer the sign-in requests as the agents
do; no test signs in for real.

## Round 12: what the agents let c3code do for you mid-session (written at v1.85, before its work)

Research on 27 November 2026. The builds are the same as rounds 10 and 11 (Claude Code 2.1.332, its Agent SDK
0.3.332, Codex 0.172.0; neither has a newer release). Round 11 made c3code sign the agents themselves in. Their protocols
also take requests that c3code only describes today, leaving you to do them elsewhere:

- **One background task stopped.** c3code lists Claude Code's background tasks (feature 44), but the only way to stop
  one is Stop, which ends the turn and every task with it. Claude Code takes `stop_task` (its id) for one task. A client
  that offers that declares `perTaskStopAffordance` in `initialize`; Stop then spares the background tasks, and they're
  stopped one at a time.
- **A model, or an effort, switched without starting again.** Choosing a model or an effort for a Claude thread
  restarts its process and resumes the session (`MODEL_RESTART`). Claude Code takes `set_model` mid-session and says
  why when it refuses, as a code (`not_found`, `restricted_by_org`, `unavailable_for_account`, `credits_required`,
  `auth_failed`...). It takes the effort through `update_settings` (`effortLevel`; `invalid_effort_level` when it
  isn't one). Codex already takes a model per turn.
- **An MCP server signed in, started again or turned off, from c3code.** Feature 45 says a server needs signing in
  or didn't start, and how to fix it, in words.
  - Claude Code takes `mcp_authenticate` (it answers with the server's sign-in link), `mcp_reconnect`, `mcp_toggle`
    (on or off for this session) and `mcp_clear_auth`. Its refusals carry codes (`mcp_policy_blocked`,
    `mcp_client_registration_unavailable`).
  - Codex takes `mcpServer/oauth/login` (it answers with an `authorizationUrl`; `mcpServer/oauthLogin/completed` says
    how it went) and `config/mcpServer/reload`.

Considered, not in this round:
- `get_context_usage` (Claude Code's own breakdown of its context: system prompt, tools, MCP tools, memory files,
  messages). c3code's "What's in the context?" estimates the same from what it saw. The bar's window already comes from
  each result's `modelUsage`, so only the breakdown would change. Kept for a later round.
- `rewind_files` (c3code's own checkpoints already undo a turn), `generate_session_title` and `rename_session` (c3code
  names threads itself), and the Chrome and Remote Control requests (other front ends').

**56. One background task stopped (S).** A "Stop" beside each of Claude Code's background tasks in the thread (feature
44's list) sends `stop_task`; c3code declares `perTaskStopAffordance`, so Stop ends the turn and spares the tasks. The
desktop first (56a); c3code-server, its page and c3 tui next (56b). *To check at the start of the work:* what
`stop_task` answers, and what a stopped task's `task_updated` says.

*Checked at v1.86, against Claude Code 2.1.332 (no turn, so no tokens):* `set_model` answers `success` with the model,
or `error` with `error_code: not_found` for one that doesn't exist. `update_settings` wants a `source` (a settings file
it writes, so it outlasts the session): not used. `apply_flag_settings` with `effortLevel` is for this session only; it
answers `success` even for an effort it doesn't know, and `get_settings` says what it applied (`applied.effort`), so
that answer is the check. Whether `set_model` is taken during a turn couldn't be checked without a turn, so c3code
waits for the turn to end.

**55. A model or an effort switched in place (S).** For a Claude thread with a running session, a new model goes by
`set_model` and a new effort by `update_settings`, with no restart; a refusal is said with its fix (work/agent_health,
beside 53's codes), and the model stays as it was. A thread with no running session starts with the new one, as today.
The desktop first (55a); c3code-server and c3 tui next (55b). *To check:* whether `set_model` is taken during a turn.

*Checked at v1.88, in Claude Code 2.1.332's own code (no server to sign in to here):* `mcp_authenticate` (`serverName`)
answers with `authUrl`, `requiresUserAction`, `callbackExpected` and `state`, and `redirectScheme` "localhost" with a
`callbackPort`. The callback is on the computer where Claude Code runs, as with its own sign-in, so on the desktop
the agent stays open while you sign in. `mcp_oauth_callback_url` (`serverName`, `callbackUrl`) takes the address the
browser was sent back to: that's how c3code-server finishes one (54b). A connector of claude.ai answers with
`callbackExpected: false` (its sign-in is on claude.ai). A refusal by policy carries `mcp_policy_blocked`.

**54. MCP servers signed in, started again, or turned off, from c3code (M).** Where c3code says an MCP server needs
signing in or didn't start (feature 45), it offers to fix it there and then:
- Claude Code: "Sign in" through `mcp_authenticate` (its link opened; the server's own status says when it's done),
  "Start again" through `mcp_reconnect`, "Turn off for this session" through `mcp_toggle`.
- Codex: `mcpServer/oauth/login` then `mcpServer/oauthLogin/completed`; `config/mcpServer/reload`.
The desktop first (54a); c3code-server next (54b), where the link is shown, not opened. *To check:* the fields of
`mcp_authenticate`'s answer, and whether its callback is on this computer.

Why this order: 56 and 55 are small and stand alone. 54 is the largest; it builds on 45's statuses and 52's way of
opening a link and waiting.

How the testing goes: as in rounds 10 and 11. The fakes answer each request as the agents do, checked against the
agents first.

## Round 13: what c3code asks the agents for you (written at v1.91, before its work)

Research on 27 November 2026. The builds are the same as round 12 (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex
0.172.0). Round 12 made c3code do, mid-session, what the agents only let you do elsewhere. Some things c3code still
can't do while a session runs, or only guesses at, and the agents answer them directly:

- **The mode, switched while a session runs.** The desktop's mode picker is locked while an agent runs (only ACP's
  isn't), so a new mode waits for the next session. Claude Code takes `set_permission_mode` mid-session; Codex takes
  `approvalPolicy` and `sandboxPolicy` on each `turn/start`.
- **A background task's output.** c3code lists Claude Code's background tasks (44) and stops one (56), but what a task
  wrote is only seen when it ends. `get_task_output` gives the last 8 KiB of a shell or Monitor task's output, running
  or ended, with no turn.
- **What's in the context, from Claude Code.** "What's in the context?" estimates the breakdown from what c3code saw.
  `get_context_usage` gives Claude Code's own: each category (system prompt, tools, MCP tools, memory files, skills,
  messages, free space, the compaction buffer) and its tokens, the window and how full it is. This is the request
  round 12 kept for later.
- **How much of your plan is used.** c3code says a limit when the agent reports one (42). Before that, you can't see how
  close you are. Claude Code's `get_usage` (`skip_behaviors`) answers with the plan's windows (five hours, seven days,
  per model; how much is used and when each resets), or `rate_limits_available: false` for an API key. Codex's
  `account/rateLimits/read` answers with the same snapshot `account/rateLimits/updated` sends (42 reads it).

*Checked at v1.91, against Claude Code 2.1.332 (no turn, so no tokens; not signed in):* `set_permission_mode` answers
`success` with the mode, then a `status` message with `permissionMode`; a mode it doesn't know is `error` with
`error_code: invalid_mode` and the list. `get_context_usage` with `detail: "summary"` answers with `categories` (each
with `id`, `name`, `tokens`, `kind`), `totalTokens`, `maxTokens` and `percentage`, without the token-count calls.
`get_usage` answers with the session's totals and, signed out, `rate_limits_available: false`. `get_task_output` for a
task it doesn't have is an `error` that says so. Codex 0.164.0 (the one you run) and 0.172.0 both take `approvalPolicy` and
`sandboxPolicy` on `turn/start` ("for this turn and subsequent turns"); there the sandbox is the policy itself
(`{"type": "readOnly"}`, `workspaceWrite`, `dangerFullAccess`), not `thread/start`'s name for it.

Considered, not in this round: `list_models` (c3code's model menu has the agents' names and a custom id; a list from the
agent would change little), `file_suggestions` (c3code's own @ completion reads the folder), `rewind_files`,
`rename_session`, `reload_plugins` and `reload_skills` (each a part of what c3code already does itself).

**57. The mode switched in place (S).** The mode picker isn't locked while a session runs. For a Claude thread, a new
mode goes by `set_permission_mode`; a refusal is said, and the picker goes back. For a Codex thread, the next
`turn/start` carries the new `approvalPolicy` and `sandboxPolicy`. Between turns only, as 55. The desktop first (57a);
c3code-server, its page and c3 tui next (57b). *To check:* that Claude Code's `status` message follows (c3code's
`cle_mode` already follows a mode Claude Code changes itself).

**60. A background task's output (S).** Beside Stop (56), each of Claude Code's background tasks under the thread
offers "Show its output": `get_task_output`, the last 8 KiB, shown in a window that asks again every few seconds while
the task runs. The desktop first (60a); c3code-server, its page and c3 tui next (60b). *To check:* the answer for a
running task.

**59. What's in the context, from Claude Code (S).** For a Claude thread with a running session, "What's in the
context?" asks `get_context_usage` (`summary`) and shows Claude Code's categories and the window, said as its own;
otherwise, and for Codex, c3code's estimate as today, said as an estimate. The desktop first (59a); c3code-server, its
page and c3 tui next (59b).

**58. How much of your plan is used (M).** Spending (Ctrl+S) and the agent doctor say, for each agent, how much of each
plan window is used and when it resets, asked when you look: Claude Code's `get_usage` in the thread's session, or a
short process of its own as the sign-in uses (52); Codex's `account/rateLimits/read`. An API key says it has no plan
limits. The desktop first (58a); c3code-server, its page and c3 tui next (58b). *To check:* the answer when signed in,
which needs an account: the fakes follow the schema (sdk.d.ts, GetAccountRateLimitsResponse) until then.

Why this order: 57 and 60 are small and build on what rounds 11 and 12 made. 59 changes one window. 58 is the largest:
two agents, and a process of its own when no session runs.

How the testing goes: as in rounds 10 to 12. The fakes answer each request as the agents do, checked against the
agents first.

## Round 14: the agents' own words, and steering a turn (written at v1.99, before its work; done at v2.05)

Research on 28 November 2026. The builds are the same as round 13 (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex
0.172.0; Codex 0.164.0, the one you run, has the same requests used here, from its own generated schema). What's left
in their protocols that c3code doesn't use, and that you would notice:

- **A message while it works.** While an agent works, a message you send waits for the turn to end ("Queued: ...").
  Both agents take one mid-turn: Claude Code reads a user message written while it works, with `priority` (`now`,
  `next` or `later`; `next` is taken at its next step); Codex has `turn/steer` (`threadId`, `expectedTurnId`,
  `input`), which fails if that turn isn't the one running.
- **Which hooks run.** Feature 47 says a hook that failed or blocked. Which hooks there are, and where they come from,
  can only be seen in each agent's settings files. Claude Code's `get_hooks_listing` lists them (each event, its
  matcher, the command, where it's set); Codex has `hooks/list` (for a thread or folders).
- **The agents' warnings about their own setup.** Codex sends `configWarning` (a config file it couldn't read: its
  summary, the file and where in it), `windows/worldWritableWarning` (on Windows: folders anyone can write to, which its
  sandbox can't protect) and `guardianWarning`; Claude Code sends `notification` messages (its own notices: text and a
  priority). c3code shows none of them.

Considered, not in this round: Codex's `review/start` (c3code's review gate already reviews, with either agent),
`thread/goal/*` (c3code's goals work with every agent), `fuzzyFileSearch` and Claude Code's `file_suggestions`
(c3code's own @ completion), `list_permission_rules` (kept for a later round, with a way to change them),
`model_refusal_no_fallback` (said already as an error by 43's words for a refusal).

**63. The agents' warnings about their own setup (S).** Said in the thread as they come, as 43's are: Codex's
`configWarning` with its file and line, `windows/worldWritableWarning` with the folders and what it means,
`guardianWarning`; Claude Code's `notification` (its text; `high` and `immediate` ones as warnings). The desktop first
(63a); c3code-server, its page and c3 tui next (63b). (Changed at v2.00, before the work: these aren't put in what
needs you, as first written. What needs you is for what you must act on, and a notice may not be; a warning is said in
the thread, as 43's are, and announced for a screen reader.)

**62. Which hooks run (S).** "Which hooks run here?" in the command palette: for a Claude thread with its session
running, `get_hooks_listing`; for Codex, `hooks/list` for the thread; each hook with its event, matcher, command and
where it's set. The desktop first (62a); c3code-server, its page and c3 tui next (62b). *To check:* the rest of each
answer's fields.

**61. A message while it works (M).** While a Claude or Codex thread works, Enter sends the message into the running
turn instead of queueing it: Claude Code with `priority: "next"`, Codex with `turn/steer` (its turn's id); it's said
("Sent while it works: it takes it at its next step"). If Codex refuses (its turn just ended), the message goes as the
next turn, as before. ACP agents queue, as before. The desktop first (61a); c3code-server, its page and c3 tui next
(61b). *To check:* how Claude Code answers a message mid-turn (it can't be checked without a turn, so the fake follows
the SDK's types: the message is taken, and the turn goes on).

Why this order: 63 and 62 are small, and only say things. 61 changes what Enter does while an agent works.

How the testing goes: as in rounds 10 to 13.

## Round 15: the sandbox, what's allowed, and what's running (written at v2.05, before its work; done at v2.10)

Research on 29 November 2026. The builds are the same as rounds 13 and 14 (Claude Code 2.1.332, its Agent SDK 0.3.332,
Codex 0.172.0, the newest on npm today; Codex 0.164.0, the one you run, has the same requests used here, from its own
generated schema). Each agent's requests and messages were listed against c3code's sources; of those c3code doesn't
use, these are the ones you would notice:

- **Codex's sandbox on Windows.** Codex's sandbox on Windows needs setting up once (and again after some updates).
  c3code runs on Windows, but you can't see whether it's set up, and setting it up needs Codex's own terminal UI.
  `windowsSandbox/readiness` says `ready`, `notConfigured` or `updateRequired`; `windowsSandbox/setupStart` (`mode`:
  `unelevated`, or `elevated`, which asks Windows for an administrator; `cwd`) starts it, and
  `windowsSandbox/setupCompleted` says how it went (`success`, `error`).
- **What the agent may do here.** c3code shows the mode (57), but not the rules under it. Claude Code's
  `list_permission_rules` gives the session's rules (allow, ask or deny; the rule and a plain-language reading; where
  each is set; whether it's saved, for this session, or managed), the extra folders it may use and any settings file it
  skipped (`errors`). Codex's `config/read` (with `cwd`) gives its `approval_policy`, `sandbox_mode` and
  `sandbox_workspace_write` (writable folders, network) and, in `origins`, the file each comes from.
- **What's running now.** While a step runs, c3code shows that it started; a long one looks stuck. Claude Code sends
  `tool_progress` (the tool and its seconds so far) and `hook_started`; Codex sends
  `item/commandExecution/outputDelta` (a command's output as it comes) and `hook/started`. c3code reads none of them.

Considered, not in this round: changing permission rules (Claude Code changes them only in an answer to an approval,
which c3code already sends with "always allow", or through `update_settings`, which merges keys and can't remove a rule
safely; kept for later), Codex's guardian reviews (`item/autoApprovalReview/*`, `thread/approveGuardianDeniedAction`;
marked unstable in its schema, "expected to change soon"), `cancel_async_message` (taking back a message sent while it
works: Claude Code takes it at its next step, so there's rarely time), `session_state_changed` (c3code knows when a
turn runs and when it needs you), and the requests for other front ends (`thread/realtime/*`, `fs/*`, `plugin/share/*`,
Remote Control).

**64. Codex's sandbox on Windows (S).** When a Codex thread starts on Windows, c3code asks `windowsSandbox/readiness`.
If it isn't `ready`, the thread says so once, with what the sandbox is for (it keeps Codex's commands to the folders
and network its mode allows) and how to set it up: two commands in the palette, "Set up Codex's sandbox as an
administrator" (Windows asks; the stronger one, Codex's own docs say) and "Set up Codex's sandbox as you" (the weaker
one, for when an administrator's setup is blocked), each sending `windowsSandbox/setupStart` and saying the result from
`windowsSandbox/setupCompleted`. (Written so at v2.05, before the work: Codex's docs don't say what its commands do
while the sandbox isn't set up, so c3code doesn't say either; and they call the administrator's setup the preferred
one, so it isn't offered as an equal choice.) The agent doctor checks it too. Not on other systems. On the desktop only (64a). (Changed at v2.05, before the work:
64b, the same on c3code-server, its page and c3 tui, is dropped, and the later steps' releases move up by one.
c3code-server is built only for Linux and macOS, and c3 tui works through it, so the Codex they run never has a
Windows sandbox to set up; the desktop's own remote page shows what the thread says, the sandbox's words with it.) *To check:* what `readiness` answers off Windows (the fake follows the
schema; c3code asks only on Windows).

**65. What the agent may do here (S).** "What may the agent do here?" in the command palette asks the thread's agent
and says the answer as a list, as 62's does: for Claude Code, its rules by allow, ask and deny (the rule, its reading,
where it's set), the extra folders, and the settings files it skipped and why; for Codex, its approval policy and
sandbox in words, its writable folders and network, and the file each is set in. Read-only. (Written so at v2.05,
before the work: c3code opens each Codex thread with its own mode's approval policy and sandbox, which win over
Codex's settings files, so the answer says the thread's first, from c3code's mode, and then what Codex's settings
say, with where; network and writable folders come only from its settings.) The desktop first (65a);
c3code-server, its page and c3 tui next (65b). *To check:* the rest of `origins`' fields.

**66. What's running now (M).** A step that runs says so as it goes: after a few seconds, how long so far (Claude
Code's `tool_progress`, each step's own); a Codex command's last lines of output as they come (kept short; the whole
output when it ends, as now); a hook while it runs ("Running the PreToolUse hook: lint"), gone when it ends, unless it
failed or blocked (47). For a screen reader, a step's time isn't announced (it would talk over everything); its end is,
as now. (Written so at v2.07, before the work: on the desktop it's said in the status line under the conversation,
after "Claude is working… 42s", which already counts the turn's time each second; said in the thread instead, it
would add a line each second. A step's whole output is in the thread when it ends, as now. The status line, drawn
on the window, has no accessible object; 66a gives it one, a status bar named with what it says, so a screen reader's
"read the status bar" finds it, and so it can be tested.) The desktop first (66a); c3code-server, its page and c3 tui next (66b). *To check:* how often Claude Code sends
`tool_progress` (the fake sends one each second).

Why this order: 64 is Windows' own and small; 65 is a list, as 62 was; 66 changes how a running step is drawn.

How the testing goes: as in rounds 10 to 14.

Seen at v2.08: the desktop test t78 (an agent team) failed once in the whole suite, in a release that doesn't change
it, and passed twice when run again on its own; it had passed in the five suites before. Watched: if it fails again,
it's looked into before that release ships. It failed again at v2.25, the same way (its last two checks: the team's merge, after its
tasks), so it was looked into: the test waited a fixed 25 seconds for two tasks to run one after the other and the
merge through Wine's git, which a busy machine can outlast. It now waits until the team says how it ended (up to two
minutes).

Seen at v2.19 and v2.20: the unit checks of the traces' export failed twice, at different lines, and passed when run
again. Looked into: they start their fake collector on ports 38873 and 38874, which the desktop tests t44 and t56 use for
their own fake servers, so a unit run during a desktop suite could reach the wrong one. Not c3code's fault; from v2.21
the unit checks use 38893 and 38894, which nothing else uses.
Seen again at v2.23, at the local traces' check (port 38876, used by nothing else), twice in a row just after a desktop
suite ended, then not: the checks waited a fixed 0.7 s for their fake server to start, which a busy machine can
outlast. From v2.23 they wait until it answers (up to 8 s).

Seen at v2.20: c3 tui's sharing check failed once, in the same run as a rewind check that failed on its own wording (fixed
then, with the dialog's height); it passed in the next run. Watched: if it fails again, it's looked into before that
release ships.

Found at v2.15's first desktop suite (29 November 2026): the staged trees of v2.15 to v2.18 held v2.11's binaries
(c3code.exe and c3code-server); their sources were right, but they hadn't been built again after staging, so that
suite, and those releases' earlier server and c3 tui checks, ran the wrong program (t126 and t127 failed on it). Their
trees were built again from clean and every check run again before any of them shipped. The scripts that run the
checks now refuse a tree whose binaries don't say its own version.

Seen at v2.16: the desktop test t102 (background work) failed once, at its first check, in a release that doesn't
change the desktop, and passed when run again on its own. Watched: if it fails again, it's looked into before that
release ships.

Seen at v2.33: the desktop test t133 (Codex reviews the changes) failed once, at "asked what to review": the menu's
list wasn't written yet when the test read it, a fixed 2 seconds after the command (the command asks git two things
before it shows the menu). Round 24 didn't touch that command. The test now waits for the list (up to 10 seconds)
instead of a fixed time. Watched like the others.

## Round 16: the agents' own models, and a rewind they remember (written at v2.10, before its work; done at v2.14)

Research on 29 November 2026. The builds are the same as round 15 (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex
0.172.0, the newest on npm today; Codex 0.164.0, the one you run, has the same requests used here, from its own
generated schema). What's left that you would notice:

- **A rewind the agent remembers.** A rewind (v0.94) puts the files back and opens a "Rewound:" thread, but the agent
  starts a fresh session carrying a compact account of the conversation, because then no agent could resume part-way
  through one. Both can now. Claude Code resumes a session up to a message (`--resume` with `--resume-session-at`, any
  entry's `uuid`), as a new session (`--fork-session`), and checks that what it drops is only that turn
  (`--resume-drops-turn`, the turn's prompt `uuid`; a refusal says "Resume rejected by --resume-drops-turn:", and the
  SDK says to fall back, not retry). Codex forks a thread (`thread/fork`, which c3code uses) and cuts a thread's history
  before a turn (`thread/revert`, `beforeTurnId`; history only, not files, which c3code's checkpoints put back).
- **Claude Code's own model list.** c3code's Claude models are a list written into c3code (Opus, Sonnet, Haiku and
  their 1M versions); a new model needs a new c3code. Claude Code's `initialize` answer, which c3code already asks for
  (for its commands, 48), lists its models: each one's id, name, what it's for, and the effort levels it takes. Codex's
  come from its `model/list`, as now.

Considered, not in this round: `rename_session` and Codex's `thread/name/set` (c3code names its threads; the agents'
own lists aren't where you'd look), `get_session_cost` (c3code counts each turn's cost), `reload_plugins` and
`reload_skills` (c3code's plugins are its own), Codex's `thread/shellCommand` (c3code's "!command" already runs in the
folder and hands its output to the agent), `account/usage/read` (round 13's plans say what's left), and the requests
still kept for later (changing permission rules; Codex's guardian reviews).

**68. Claude Code's own model list (S).** When a Claude session starts, its `initialize` answer's `models` are kept
(in index.json, as Codex's are) and the thread's model picker lists them, each with its name and what it's for; the
effort picker lists only the levels that model takes. Until a session has said, the list c3code has now. The desktop
first (68a); c3code-server, its page and c3 tui next (68b), which today ask for the model's id. *To check:* how the
list changes with an API key or a cloud provider (the fake follows the SDK's types).

**67. A rewind the agent remembers (M).** A rewind's "Rewound:" thread goes on with the agent's own memory of the
conversation up to there, not a compact account. For Claude Code: the next message starts `--resume` (the original
session) with `--fork-session`, `--resume-session-at` (the last entry before the turn rewound to) and
`--resume-drops-turn` (that turn's prompt); c3code gives each message it sends its own `uuid` and keeps, per turn, the
last entry's `uuid` before it. For Codex: the thread is forked, then `thread/revert` cuts the fork before that turn
(c3code keeps each turn's id). If either refuses, or the turn was before this (no ids kept), the rewind goes on as now,
and it's said which. The desktop first (67a); c3code-server, its page and c3 tui next (67b). *To check:* that the
original session is untouched (`--fork-session`; the fork, for Codex).

Why this order: 68 is small and only adds what the agent says; 67 changes what a rewind does.

How the testing goes: as in rounds 10 to 15.

## Round 17: one setup for both agents, and their skills turned on or off (written at v2.14, before its work; done at v2.18)

Research on 29 November 2026. The builds are the same as round 16 (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex
0.172.0; Codex 0.164.0, the one you run, has the same requests used here, from its own generated schema). What's left
that you would notice:

- **One setup for both agents.** c3code runs Claude Code and Codex side by side, but each keeps its own setup: Claude
  Code's CLAUDE.md, skills, MCP servers, hooks, commands and subagents aren't Codex's. Codex can take them on itself:
  `externalAgentConfig/detect` (`includeHome`, `cwds`) lists what it finds, each an item of a kind (`AGENTS_MD`,
  `CONFIG`, `SKILLS`, `PLUGINS`, `MCP_SERVER_CONFIG`, `SUBAGENTS`, `HOOKS`, `COMMANDS`, `MEMORY`, `SESSIONS`) with a
  description, its folder (or your home) and the details (which skills, servers, hooks...);
  `externalAgentConfig/import` (the items chosen) brings them over, and `externalAgentConfig/import/progress` and
  `/completed` say how it goes, kind by kind.
- **A skill turned off or on.** The agent's own commands and skills (48) are listed, but one that gets in the way can
  only be turned off in the agent's own files. Codex's `skills/config/write` (`name` or `path`, `enabled`) does it, and
  says what took effect (`effectiveEnabled`). Claude Code has no such request (only `reload_skills`), so it's Codex's.

Considered, not in this round: Claude Code's `request_user_dialog` (sent only to a front end that declared which
dialogs it draws), `mcp_set_servers` (c3code starts each session with the project's servers), Codex's
`mcpServer/tool/call` and `mcpServer/resource/read` (an MCP tool or resource used by c3code itself, not by the agent:
no use here yet), `thread/archive` (c3code's own archive is where you look), and those still kept for later.

**69. Codex takes on Claude Code's setup (M).** "Set Codex up like Claude Code..." in the command palette asks a
Codex session what it finds (this project's folder and your home) and lists it by kind, each with what it is and
where; you choose (all by default), and it's brought over; its progress and how each kind ended are said in the
thread. Nothing is brought over unasked. The desktop first (69a); c3code-server, its page and c3 tui next (69b).
*To check:* what `SESSIONS` brings (Claude Code's past conversations, as Codex threads), and whether it should be
left out by default (it may be many).

**70. A Codex skill turned off or on (S).** In "The agent's own commands and skills" (48), a Codex skill can be turned
off (or on again): `skills/config/write` by its path, and what took effect is said; the list then shows it as off. The
desktop first (70a); c3code-server, its page and c3 tui next (70b).

Why this order: 69 is the bigger one, and 70 builds on the list 48 already shows.

How the testing goes: as in rounds 10 to 16.

## Round 18: a rewind's files where there's no git (written at v2.18, before its work; done at v2.20)

Research on 29 November 2026. The builds are the same as round 17 (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex
0.172.0). What's left that you would notice:

- **A rewind's files where there's no git.** A rewind puts the folder's files back from c3code's checkpoint, which is
  a git commit; in a folder that isn't a repository there's none, and only the conversation is rewound ("the files
  weren't changed"). Claude Code keeps its own checkpoints of the files it changes, when the process starts with
  `CLAUDE_CODE_ENABLE_SDK_FILE_CHECKPOINTING` (the SDK's `enableFileCheckpointing`; a managed
  `fileCheckpointingEnabled: false` keeps it off), and `rewind_files` (`user_message_id`: the turn's prompt, the `uuid`
  c3code now gives each message, round 16; `dry_run`) puts them back as they were before that message, saying which
  files and how many lines (`RewindFilesResult`: `canRewind`, `filesChanged`, `insertions`, `deletions`, `error`).
  Codex has nothing like it (`thread/revert` is its history only).

Considered, not in this round: Codex's `mcpServerStatus/list` (c3code already says each MCP server's state as Codex
starts it, 45), `rename_session` and `thread/name/set`, `get_session_cost`, and those kept for later.

**71. A rewind's files without git (M).** c3code starts Claude Code with its file checkpoints on. A rewind in a folder
with no c3code checkpoint asks the original thread's Claude Code session, first as a dry run: the question says which
files would go back and how many lines ("these 3 files go back: ..."); if Claude Code can't (`canRewind` false, or its
session has gone), it says why, and the conversation is rewound alone, as now. Then it's done (`rewind_files`), and the
new thread says which files went back. Only files Claude Code changed itself go back: what you or other programs
changed doesn't (said in the question). The desktop first (71a); c3code-server, its page and c3 tui next (71b).
*To check:* that the checkpoints don't cost much in a big folder (they're of the files it changes only), and what
happens with the session not running (it must be running: c3code starts it again, resumed, to ask).

How the testing goes: as in rounds 10 to 17.

## Round 19: a declined request, and thinking as it goes (written at v2.20, before its work; done at v2.24)

Research on 29 November 2026. The builds are the same as round 18 (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex
0.172.0: npm, that day). Going through the SDK's message and request types for what c3code still drops:

- **A declined request.** When the model declines a request and no other model takes it, Claude Code sends
  `model_refusal_no_fallback` (`original_model`, `api_refusal_category`, `api_refusal_explanation`,
  `refused_user_message_uuid`, `content`). c3code drops it: the turn just ends, with nothing said. When another model
  does take it (`model_refusal_fallback`, which c3code says since 63), the reply it began is taken back
  (`retracted_message_uuids`), but c3code still shows it, above the new one. Codex has no such message.
- **Thinking as it goes.** While the model thinks, what's running now (66) says nothing; a long think looks stuck.
  Claude Code sends `thinking_tokens` (`estimated_tokens` so far); Codex sends its reasoning summary as it comes
  (`item/reasoning/summaryTextDelta`), whose first line is a heading ("**Checking the build script**"). c3code shows
  the reasoning only once the step is done.

Considered, not in this round: `file_suggestions` (c3code's @-mentions already walk a folder without git),
`get_binary_version` (the doctor already asks each agent's version), `control_request_progress` (c3code's requests to
the agent are short), `set_max_thinking_tokens` (the effort levels, 55 and 68, are how you set it), and those still
kept for later.

**72. A declined request (S).** `model_refusal_no_fallback` is said in the thread as an error: that the model declined
the request, its category and explanation if it gave them (in plain words), and that the request is back in the
message box to change and send again (the user message `refused_user_message_uuid` names: c3code gives each message
its uuid, round 16, so it knows which). A fallback's taken-back reply is marked "taken back" where it's shown (c3code
keeps each reply's `uuid` with it in the log, so the ids can be matched), not removed: you saw it. The desktop first
(72a); c3code-server, its page and c3 tui next (72b). *To check:* how a refused partial looks when it's only part of
a reply (the ids are per block).

**73. Thinking as it goes (S).** What's running now says "Thinking" while the model thinks: for Claude Code, with
about how much so far ("Thinking, about 1,200 tokens so far"), each `thinking_tokens` as it comes; for Codex, with the
heading of its summary as it comes ("Thinking: Checking the build script"). It goes when the step after it starts or the
turn ends, as the others do. The desktop first (73a); c3code-server, its page and c3 tui next (73b).

How the testing goes: as in rounds 10 to 18.

## Round 20: what Codex says while it works (written at v2.24, before its work; done at v2.26)

Research on 29 November 2026. The builds are the same as round 19 (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex
0.172.0; Codex's app-server schema generated from that build, `codex app-server generate-json-schema`). Claude Code's
messages are all read or considered now (rounds 15 to 19); going through Codex's notifications for what c3code drops
while a turn runs:

- **An MCP tool's progress.** A long MCP tool call (a search, a deploy) says how it's going:
  `item/mcpToolCall/progress` (`itemId`, `message`). c3code shows the call when it starts and when it ends, and nothing
  between: what's running now (66) says only its time.
- **A reply held for a safety check.** Codex can hold the model's reply while it checks it
  (`model/safetyBuffering/updated`: `model`, `reasons`, `useCases`, `showBufferingUi`, `fasterModel`). Its own front end
  shows that the reply is held when `showBufferingUi` is true; c3code shows nothing, so the turn looks stuck.

Considered, not in this round: Codex's `review/start` (its own code review: c3code's review gate, 26, has its own
reviewer, and a second one is a feature of its own, kept for later), `model/verification` (an account's verified
access: nothing to do about it here), `turn/moderationMetadata` (no fixed shape), `item/plan/delta` (the plan is shown
once Codex says it, 40), and those still kept for later.

**74. What Codex says while it works (S).** What's running now says an MCP tool's last progress message with the
step ("Running github search_issues: fetched 40 of 120"), as it does a command's last line of output; and while a reply
is held, "Codex is checking the reply before it shows it" (with its reasons in plain words, if it gives them), until
the reply comes or the turn ends. If Codex names a faster model, the thread says once, as a note, that that model
isn't held this way. The desktop first (74a); c3code-server, its page and c3 tui next (74b). *To check:* whether
`showBufferingUi` false ever follows a true one in the same turn (then the held line goes).

How the testing goes: as in rounds 10 to 19.

## Round 21: Codex reviews the changes (written at v2.26, before its work; done at v2.28)

Research on 29 November 2026. The builds are the same as round 20 (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex
0.172.0, its schema generated from that build). What round 20 kept for later, and is now the largest thing left that
you would notice:

- **Codex's own code review.** Codex reviews changes itself: `review/start` (`threadId`, `target`: `uncommittedChanges`,
  `baseBranch` with `branch`, `commit` with `sha` and a `title`, or `custom` with `instructions`; `delivery` `inline`)
  runs a review turn in the thread; it begins with an `enteredReviewMode` item and ends with an `exitedReviewMode` item
  whose `review` is the review, as text. c3code's review gate (28) has its own reviewer, a second agent given the diff;
  Codex's is the one its own front end has (`/review`), and you can ask for it on any Codex thread, when you want,
  without the gate.

Considered, not in this round: using Codex's reviewer for the review gate itself (the gate's verdict and findings are
read from its own reviewer's answer, 28; Codex's review is prose with no verdict to read), Claude Code's own review
(its `/review` command is one of its commands, which c3code already offers, 48), and those still kept for later.

**75. Codex reviews the changes (M).** "Have Codex review the changes..." in the palette, on a Codex thread: what to
review (what's not committed; the branch against another, its name asked, the default branch first; or one commit,
from the last few); sent as `review/start` on the thread. While it runs, what's running now says "Codex is reviewing
the changes"; its review is shown in the thread under a heading ("Codex's review of what's not committed"), and the
thread goes on as before. If Codex can't start it (no changes, not a repository), it says why. The desktop first
(75a); c3code-server, its page and c3 tui next (75b). *To check:* what the review's text looks like for a real
review (its findings' layout), and whether the thread's next message sees the review (it's in the thread, so it should).

How the testing goes: as in rounds 10 to 20.

## Round 22: a turn's changes where there's no git (written at v2.28, before its work; done at v2.30)

Research on 29 November 2026. The builds are the same as round 21 (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex
0.172.0, its schema generated from that build). Round 18 made a rewind work in a folder that isn't a repository; the
turn's change summary ("2 files changed, +12 -3", 3e) still needs git, so there it says nothing:

- **Codex says its turn's diff.** `turn/diff/updated` (`threadId`, `turnId`, `diff`: "the latest aggregated diff
  across all file changes in the turn", unified) comes as the turn goes. c3code drops it.
- **Claude Code can say which files a turn changed.** Its `rewind_files` dry run (round 18) for the turn's own message
  says the files it changed since then and the lines added and removed. Asked as the turn ends, for that turn's
  message, that's the turn's changes (its own: what you or other programs changed isn't in it).

Considered, not in this round: the review (Ctrl+E: the files, their diffs, revert, commit) without git (it's git's:
revert and commit need it), Codex's `item/fileChange/patchUpdated` (each edit's patch: the turn's diff covers them), and
those still kept for later.

**76. A turn's changes without git (S).** In a folder that isn't a repository, the change summary after a turn comes
from the agent: Codex's last `turn/diff/updated` of the turn, counted (files, lines added and removed, a file's name
from its `+++`/`---` lines); Claude Code's `rewind_files` dry run for the turn's message, asked as the turn ends
(`filesChanged`, `insertions`, `deletions`). It's said as git's is ("2 files changed, +12 -3"), with the files. In a
repository, git's stays. The desktop first (76a); c3code-server, its page and c3 tui next (76b). *To check:* that the
dry run doesn't slow the turn's end (it's asked after; the summary comes when it answers).

How the testing goes: as in rounds 10 to 21.

## Round 23: Codex's own goal (written at v2.30, before its work; done at v2.32)

Research on 29 November 2026. The builds are the same as round 22 (Claude Code 2.1.332, its Agent SDK 0.3.332, Codex
0.172.0, its schema generated from that build). The largest part of Codex's app-server c3code doesn't use yet:

- **Codex's own goal.** A Codex thread can have a goal: `thread/goal/set` (`objective`, `tokenBudget`, `status`, and
  `origin` "user": "missing provenance does not supply user authorization"), `thread/goal/get`, `thread/goal/clear`;
  `thread/goal/updated` says how it stands (`status`: active, paused, blocked, usageLimited, budgetLimited, complete;
  `tokensUsed`, `timeUsedSeconds`) and `thread/goal/cleared` that it's gone. Codex works toward it itself, turn after
  turn, until it's complete, blocked or out of budget.

c3code's own goals (the goal feature: a definition of done, checked after each turn, in the goal's own worktree) are
c3code's, for any agent; Codex's is Codex's, on the thread you're in, and it decides itself when it's done. Both are
offered, each said for what it is: "Give Codex a goal..." on a Codex thread, beside c3code's "Work toward a goal...".

Considered, not in this round: Codex's `command/exec` (a command run without the model: c3code's "!command" runs in the
folder already), `fuzzyFileSearch` (c3code's @-mentions find files themselves), `account/rateLimitResetCredit/consume`
(spending a reset credit is the account's owner's to do, on its own page), and those still kept for later.

**77. Codex's own goal (M).** "Give Codex a goal..." on a Codex thread asks for the objective and, if you want one, a
token budget; sent as `thread/goal/set` (origin "user"). How it stands is said as it changes: in what's running now
while it's active ("Codex's goal: 12,400 tokens, 3 min so far"), and in the thread when it's paused, blocked, out of
budget or usage, or complete. "Pause Codex's goal", "Resume Codex's goal" and "Clear Codex's goal" while it has one.
The desktop first (77a); c3code-server, its page and c3 tui next (77b). Checked with Codex 0.172.0 itself (no account,
a scratch folder): `thread/goal/set` answers with the goal "active", then `thread/goal/updated`, and Codex starts a
turn by itself (`turn/started`, with no `turn/start` from c3code): c3code takes it as the thread's turn, busy, as if
you'd sent a message. *To check:* what "blocked" asks of you.

How the testing goes: as in rounds 10 to 22.

## Round 24: a project's MCP servers for Codex, whole and off the command line (written at v2.32, before its work; done at v2.33)

Research on 30 November 2026. Claude Code is now 2.1.333 (its Agent SDK 0.3.333); Codex is still 0.172.0. The SDK's
change that bears on c3code: it now gives Claude Code its MCP servers over stdin by default ("so server `env` and
`headers` stay off the command line, where other users of the machine could read them"). c3code gives Claude Code its
project's MCP servers as a file's path (`--mcp-config`), so nothing of them is on its command line. Codex is another
matter:

- **Codex gets only half of a project's MCP servers, on its command line.** c3code passes each server to Codex as
  `-c mcp_servers.<name>.command=...` and `.args=...`: a server's `env` (where its API key usually is) isn't passed at
  all, so such a server fails under Codex, and a server reached by URL (`url`, `headers`) isn't passed either; what is
  passed (its arguments, which can hold a token) is on the command line. Codex's `thread/start` takes a `config` object
  (the same settings as `-c`, over stdin). Checked with Codex 0.172.0 itself (no account, a scratch folder): servers
  given there, one with `command`, `args` and `env`, one with `url` and `http_headers`, are each started
  (`mcpServer/startupStatus/updated`).

Considered, not in this round: the SDK's other changes (the remote-session manifests and `mcp_call` checks are for front
ends that run Claude Code remotely or call its MCP tools themselves), and those still kept for later.

**78. A project's MCP servers for Codex, whole (S).** The project's MCP servers (and the team packs', as now) go to
Codex in `thread/start`'s and `thread/resume`'s `config`: `command`, `args`, `env`, `cwd`; or `url`, with its
`headers` as `http_headers`. Nothing of them is on Codex's command line any more. It's engine/turn's (both front ends
open Codex's thread through it), so one slice: the desktop and c3code-server at once. `thread/fork` (a rewind's fork,
67) takes `config` as well, and gets it too.

How the testing goes: as in rounds 10 to 23.

## Round 25: when an MCP server asks, under Codex (written after v2.33, before its work; done at v2.35)

Research on 30 November 2026. The builds are the same as round 24 (Claude Code 2.1.333, its Agent SDK 0.3.333, Codex
0.172.0, the newest on npm today). With nothing new in them, this round looked at what Codex asks of a front end that
c3code still refuses. c3code answers every request it doesn't know with an error ("not supported here"); three of
Codex's are among them: `mcpServer/elicitation/request`, `item/permissions/requestApproval` and
`item/tool/requestUserInput`. To see when each is sent, Codex 0.172.0 itself was run (no account, a scratch folder)
against a stand-in for the model (a local server that answers its requests from a script) and a small MCP server whose
one tool asks a question before it answers:

- **Codex asks before it runs any MCP tool, and c3code says no for you.** With c3code's own settings (`on-request` and
  `workspace-write`, its default; `untrusted` too), Codex asks before each MCP tool call, as an
  `mcpServer/elicitation/request` whose `_meta` says `codex_approval_kind: "mcp_tool_call"` (with the tool, its
  description and its arguments; "Allow the asker MCP server to run tool \"deploy\"?"). c3code's error answer is taken
  as a refusal: the model is told "user rejected MCP tool call", and the tool never runs. So a project's MCP servers,
  which reach Codex whole since round 24, can't do anything under Codex unless it runs with "never". Answered
  `accept`, the tool runs; with `_meta: {"persist": "session"}`, the next call of it in the thread isn't asked again
  (`"always"` saved nothing here: these servers come in the thread's config, not a file of Codex's).
- **An MCP server's own question is refused too.** A server that asks for a few values (MCP's `elicitation/create`, a
  form) or for a link to be opened reaches c3code the same way (`mode` `form` or `url`, its `message` and
  `requestedSchema`). Claude Code's are shown as a form since round 4 (38); Codex's are declined, even with "never".
  Answered with `action` and `content`, the server gets them as MCP says.
- `serverRequest/resolved` comes when a request is answered or taken back (a turn interrupted while it waits): the
  question or approval it names isn't waiting any more.

Considered, not in this round: `item/tool/requestUserInput` (Codex's own questions: offered to the model, but it's told
"request_user_input is unavailable in Default mode", and c3code doesn't run Codex in its Plan mode),
`item/permissions/requestApproval` (asking for more of the sandbox: the tool that asks isn't offered in these modes),
Codex's guardian reviews (still marked unstable, "expected to change soon"), and those still kept for later.

**79. When an MCP server asks, under Codex (M).** *79a done at v2.34; 79b at v2.35.* providers/codex_rpc reads `mcpServer/elicitation/request`: with
`codex_approval_kind` `mcp_tool_call`, an approval ("Run asker's tool deploy" and its arguments, as Codex shows them in
`tool_params_display`, else as JSON); otherwise a question (a form: its message and schema; a link: its URL). engine/turn
makes the first a `TurnApproval` (allow; "always" is allow for this thread, `persist` `session`; deny is decline) and the
second the `TurnAsk` that waits, as Claude Code's are, so every front end that shows those shows these; the answers go
back as Codex takes them. `serverRequest/resolved` clears what it names. 79a: the core and the desktop (a regression
test with the fake Codex asking both). 79b: c3code-server, the remote page and c3 tui (their checks; what they need
beyond them, if anything).

How the testing goes: as in rounds 10 to 24. And Codex itself, against the stand-in model, before 79a ships: a tool
allowed for the thread runs twice and is asked once; a server's form is answered.

## Round 26: Codex's Plan mode (written after v2.35, before its work; done at v2.37)

Research on 1 December 2026. The builds are the same as round 25 (Claude Code 2.1.333, its Agent SDK 0.3.333, Codex
0.172.0; Codex's 0.174.0 is still an alpha). Round 25 left Codex's own questions (`item/tool/requestUserInput`) because
the model is told they're "unavailable in Default mode" and c3code never runs Codex in its Plan mode. That's the
largest thing left between a Codex thread and a Claude one: Claude Code's plan mode has been c3code's since round 4
(its questions, 39; its plan to approve, 40), Codex's not at all. Codex 0.172.0 was run again against the stand-in
for the model (no account, a scratch folder), with its experimental fields (c3code already asks for them):

- **Plan mode is per turn, and stays.** `turn/start`'s `collaborationMode` (`{"mode": "plan", "settings": {"model":
  ..., "developer_instructions": null}}`; null means Codex's own instructions) puts the thread in Plan mode; the
  thread's settings say so from then on (`thread/settings/updated`), until a turn says `default`. The model is told
  to explore, ask, and give a plan that leaves no decision to whoever carries it out, inside `<proposed_plan>` tags.
  A turn in `default` tells the model "You are now in Default mode" and Plan mode's rules end. `settings.model` is
  required and is used as it is: an empty one reaches the model empty, so c3code sends the thread's model (thread/start
  and thread/resume say which).
- **Plan mode doesn't stop changes by itself.** With c3code's own sandbox (`workspaceWrite`, `on-request`) the model
  ran `touch` in Plan mode and the file was made, without asking: only the instructions say not to. So c3code's Plan
  mode sends a read-only sandbox with its turns, and its own mode back when it ends.
- **Its questions.** In Plan mode the model gets `request_user_input` (one to three questions, each with a short
  header, two or three choices with what each means, the recommended one first). Codex sends it as
  `item/tool/requestUserInput` (`questions`: `id`, `header`, `question`, `options`, `isOther` (true: your own words
  too), `isSecret`) and waits; the answer is `{"answers": {"<id>": {"answers": ["<label or your words>"]}}}`, given to
  the model as it is. c3code answers it with an error today.
- **Its plan.** The tagged plan comes as a `plan` item (`item/started`, `item/plan/delta`, `item/completed`, its
  `text` the Markdown without the tags); what the model says around it stays its reply. Codex's own app then asks
  "Implement this plan?": "Yes, implement this plan" (switch to Default and start coding: a turn in `default` with
  "Implement the plan.") or "No, stay in Plan mode".

Considered, not in this round: `collaborationMode/list` (the modes and their presets: there are two, and c3code
names them itself), `item/permissions/requestApproval` (still not offered in these modes), Codex's guardian reviews
(still unstable), and those still kept for later.

**80. Codex's Plan mode (M).** A Codex thread gets Plan among its modes (the mode picker; switched in place, 57).
providers/codex_rpc puts `collaborationMode` on `turn/start` (`plan`, or `default` when it ends) with a read-only
sandbox in Plan mode; reads `item/tool/requestUserInput` as a question (each one a choice with its meanings; your own
words when `isOther`; hidden typing when `isSecret`) and writes its answer; reads the `plan` item. engine/turn makes the
question the `TurnAsk` that waits (`codex`, as Claude's own, 39) and the plan an approval as Claude's plan is (40):
"Implement this plan?", yes (the mode it was in before Plan, and "Implement the plan.") or keep planning (your words,
if any, as the next message, still in Plan mode). `serverRequest/resolved` takes a question back (79). 80a: the core
and the desktop (a regression test with the fake Codex asking, then planning). 80b: c3code-server, the remote page and
c3 tui.

How the testing goes: as in rounds 10 to 25. And Codex itself, against the stand-in model, before 80a ships: a
question answered (a choice, and your own words), a plan given, then carried out in Default mode.

*80a done at v2.36.* Checked against Codex 0.172.0 and the stand-in model: a question answered in your own words, a
write refused by the read-only sandbox in Plan mode, and the plan carried out in Default mode.

*80b done at v2.37.* c3code-server's checks run the stand-in's "plan the db": its question answered, its plan
kept planning with your words, then implemented; the remote page's plan box and c3 tui's the same.

## Round 27: what Codex does that c3code doesn't show (written after v2.37, before its work; done at v2.38)

Research on 1 December 2026. The builds are the same as round 26 (Claude Code 2.1.333, its Agent SDK 0.3.333, Codex
0.172.0; 0.174.0 is still an alpha, now alpha.14). With nothing new in them, this round set the kinds of item Codex
sends (its schema lists 19) against those c3code reads. The desktop reads seven (providers/codex.c), the core that
c3code-server and c3 tui run on six (providers/codex_rpc.c), and the desktop's one more is `webSearch`. Codex 0.172.0
was run again against the stand-in model, with c3code's own settings, to see which of the rest a turn can send:

- **Its web searches.** Codex offers the model `web_search` by default. Each search, page opened or text found in a page
  comes as a `webSearch` item, started and completed, with `action` (`search` with `query`/`queries`, `openPage` with
  `url`, `findInPage` with `url` and `pattern`, or `other`) and a `query` Codex fills in for each (the search, the
  page's address, or "'pattern' in url"). The desktop shows each as a "WebSearch" step with that `query`, whatever it
  was; c3code-server and c3 tui show none, where they show Claude Code's WebSearch and WebFetch.
- **The images it views.** `view_image` is offered by default too: an `imageView` item with the image's path. Nothing
  in c3code shows it, where Claude Code's Read of an image is a step.
- **Not sent with c3code's settings:** its subagents (`collabAgentToolCall`, `subAgentActivity`: `multi_agent_v2` is off
  by default, and with it on the model gets one `collaboration` tool; the old `multi_agent` is deprecated and not
  offered), image generation (`imageGeneration`: not offered with an API key), `dynamicToolCall` (tools a front end
  adds itself, which c3code doesn't), `sleep` (its tool is offered only in some modes), and `hookPrompt` (hooks'
  prompts; c3code's hooks are its own). `contextCompaction` c3code already says, from `thread/compacted`.

Considered, not in this round: Codex's subagents (off by default; for when they're on, a later round with the
subagents list, 44), `item/permissions/requestApproval` (its tool, `request_permissions_tool`, still under
development), Codex's guardian reviews (still unstable), and those still kept for later.

**81. Codex's web searches and the images it views (S).** providers/codex_rpc reads `webSearch` and `imageView` at
`item/started` as steps (CX_TOOL), named as Claude's are: "WebSearch <query>", "WebFetch <url>", "WebFetch '<pattern>'
in <url>" (by `action`; `query` when there's no action), and "ViewImage <path>" (a step is a name and its detail
everywhere: the first wording, "Searched the web: <query>", read as "**Searched** `the web: …`" in the thread, so it
changed while 81 was tested); the engine passes them on as it does a command,
so c3code-server's thread, the remote page and c3 tui show them. The desktop's providers/codex.c says them the same
way, the image's path a link that opens it, as an attached image's is. tests/fake_codex gains "search the web" (a search, a page
opened, text found, an image viewed); the unit tests, a server check, a TUI check and a desktop test (t139).

*81 done at v2.38.* The stand-in's "search the web" shows its four steps in c3code-server's thread, in c3 tui and on
the desktop, where WebSearch and WebFetch read as Claude's do and the image's path opens it.

## Round 28: what Claude Code's steps say (written after v2.38, before its work; done at v2.39)

Research on 1 December 2026, with the same builds as round 27 (Claude Code 2.1.333 is the latest; its 2.1.332 binary
was run here). Round 27 set what Codex sends against what c3code shows; this round does the same for Claude Code's
tools. Claude Code 2.1.332 was started as c3code starts it (`-p`, stream-json both ways, `--permission-prompt-tool
stdio`), in a clean environment, and its `system/init` lists the tools it offers: Task, AskUserQuestion, Bash,
CronCreate, CronDelete, CronList, DesignSync, Edit, EnterPlanMode, EnterWorktree, ExitPlanMode, ExitWorktree,
ListAgents, Monitor, NotebookEdit, PushNotification, Read, ReportFindings, ScheduleWakeup, SendMessage, Skill, TaskStop,
ToolSearch, WebFetch, WebSearch, Workflow and Write. Their inputs are in the Agent SDK 0.3.333's `sdk-tools.d.ts`.

- **Steps that say nothing.** c3code says a Claude step as its tool's name and one detail, the first of a file, a
  command, a pattern, a path, an address, a query or a description that its input has (providers/claude_stream's
  `tool_summary` for the core, ui/render's `render_tool_use` on the desktop, the same keys in export and search). Ten
  of the tools above have none of these, so their steps are a bare name: Skill (`skill`), ScheduleWakeup (`reason`,
  `delaySeconds`), CronCreate (`cron`, `prompt`), CronDelete (`id`), PushNotification (`message`), SendMessage (`to`),
  NotebookEdit (`notebook_path`), ExitWorktree (`action`), TaskStop (`task_id` or `shell_id`), and ReportFindings (its
  `findings`); EnterWorktree and Workflow have a detail only sometimes (`path`; `description`), not by `name`/`title`.
- **Its checklist.** c3code's desktop shows Claude's checklist from TodoWrite. Claude Code 2.1.332 no longer offers
  TodoWrite: its task tools (TaskCreate, TaskGet, TaskList, TaskUpdate) take its place, and in a `-p` session it
  offers them only for older models (Claude 3 to 4.7, by its own list) or when `CLAUDE_CODE_ENABLE_TODO_TOOLS` is set.
  With today's models there is no checklist to show; with an older one, TaskCreate says its `description` where its
  `subject` is the item, and TaskUpdate and TaskGet say nothing (`taskId`, `status`).

Considered, not in this round: showing Claude Code's task tools as the checklist (only with older models now, and the
list is kept across calls by id, so the step's detail is what 82 gives it), turning the task tools on for today's
models (Claude Code leaves them off on purpose), Codex's subagents, Codex's guardian reviews (still unstable), and
those still kept for later.

**82. Claude Code's steps said by what they do (S).** work/tool_detail (portable) gives a Claude step's detail: by the
tool's own fields for those above (Skill: the skill; ScheduleWakeup: "in 20 min: <reason>"; CronCreate: "<cron>
<prompt>"; CronDelete, TaskGet, TaskStop: the id; PushNotification: the message; SendMessage: "to <to>"; NotebookEdit:
the notebook; ExitWorktree: keep or remove; EnterWorktree and Workflow: their name; TaskCreate: the subject;
TaskUpdate: "#<id> <status>"; ReportFindings: how many findings), else the common keys in the order each place uses now.
providers/claude_stream's `tool_summary` (so c3code-server, the remote page and c3 tui), ui/render's `render_tool_use`
(the desktop, a notebook's path a link as a file's is), export and search use it. tests/fake_claude gains "use the
tools" (a step of each); the unit tests, a server check, a TUI check and a desktop test (t140).

*82 done at v2.39.* The stand-in Claude's "use the tools" says six of them by their own fields in c3code-server's
thread, in c3 tui and on the desktop, where the notebook's path opens it.

## Round 29: a rule Claude Code keeps, forgotten (written after v2.39, before its work; done at v2.41)

Research on 1 December 2026. Neither agent has a new release (Claude Code 2.1.333, its Agent SDK 0.3.333, Codex
0.172.0; Codex 0.174.0 is still an alpha, now alpha.15). So this round takes up the item earlier rounds kept for later
most often: changing permission rules (rounds 14, 15 and 16 kept it, 65 shows them).

- **Where a rule goes.** c3code's "always allow" sends Claude Code's own suggestions back (`updatedPermissions`), and
  most of those are kept in the project's local settings file (`.claude/settings.local.json`), for good. c3code shows
  them (65) but can't take one back: Claude Code takes a rule out (`removeRules`) only in an answer to an approval, and
  its `update_settings` takes only `outputStyle` and `effortLevel`. Codex's "allow for this thread" is
  `acceptForSession`, kept nowhere, so this is Claude Code's alone.
- **A rule taken out of its file.** Claude Code 2.1.333 was run here as c3code runs it, with rules in the user's, the
  project's and the project's local settings files. Taking a rule out of its file, with the session running, took it
  out of the session: `list_permission_rules` stopped listing it within two seconds, with no restart. Its answer says
  where each rule is kept (`source`, and `editability` `persistent` for the three files) and the folder they're read
  from (`originalCwd`), and gives each rule exactly as the file has it. (The project's settings file's allow rules
  weren't listed at all in this run, its ask and deny rules were: Claude Code's own choice, not c3code's.)
- **What can't be forgotten.** Rules for this session only (`session`, `cliArg`) end with the session; the others
  (`policySettings`, `flagSettings`, a command's, an MCP server's) are fixed. 83 says so and offers only the three files.

Considered, not in this round: adding a rule by hand (an approval's "always allow" already adds one, and a rule typed
in a box is easy to get wrong), taking a session rule back in the next approval's answer (it would wait for an
approval that may not come), Codex's subagents, Codex's guardian reviews (still unstable), and those still kept for
later.

**83. A rule Claude Code keeps, forgotten (S).** work/settings_edit (portable) takes one rule (by its kind, allow, ask
or deny, and its text) out of a Claude Code settings file, the rest of the file as it was, byte for byte (no
re-indenting; comments kept), and checks the result reads as the same settings less that rule, or leaves the file
alone; it's written whole or not at all. Which file: `userSettings` is the user's `.claude/settings.json` (or
`CLAUDE_CONFIG_DIR`'s), `projectSettings` and `localSettings` are `.claude/settings.json` and
`.claude/settings.local.json` in `originalCwd`. "Forget a rule Claude Code keeps..." in the desktop's palette asks
Claude Code's list, then lists the rules kept in those files (allow, ask, deny; where each is kept); one chosen is
taken out, the list is asked again, and the thread says whether it's gone (one from the project's shared settings
file says that it changed a file others may use). The core and the desktop first (83a); c3code-server (a route that
forgets a rule), its page and c3 tui next (83b). tests/fake_claude lists the rules in its folder's local settings file;
the unit tests, a desktop test, then a server check and a TUI check.

*83a done at v2.40.* The stand-in Claude's rules from its folder's local settings file are listed on the desktop, one
chosen is out of the file with the rest of it as it was, and the thread says it's gone (t141); a rule whose file isn't
there says so. *83b done at v2.41.* The same rule forgotten from c3code-server, its page and c3 tui. Who may do it (the
plan didn't say) was settled at v2.41: the thread's owner, as for sharing it, not whoever may send in it, since a rule
taken out of the user's settings file changes Claude Code everywhere for that person, and on a server that's its owner.

## Round 30: why Claude Code didn't start, from Claude Code (written after v2.41, before its work; done at v2.42)

Research on 1 December 2026. Neither agent has a new release (Claude Code 2.1.333 is the latest, 2.1.334 is tagged
"next"; its Agent SDK 0.3.333, 0.3.334 next; Codex 0.172.0, 0.174.0-alpha.16). The SDK's 0.3.333 and 0.3.334 types were
set side by side: 0.3.334 adds three reasons Claude Code gives for not starting (`resume_target_not_found`,
`consumer_terms_review_in_terminal`, `consumer_terms_accept_on_web`) to the 25 it gives already, which c3code reads none
of. Claude Code 2.1.332 was started here as c3code starts it, made to fail:

- **What it says.** A start that fails for a known cause writes one result before it exits: `error_during_execution`,
  `is_error`, its message in `errors` (an array of strings), and `startup_failure_reason`. A folder that's gone gave
  `cwd_unavailable` ("The current directory no longer exists..."), approvals skipped as root `bypass_root`, a broken
  `~/.claude.json` `config_file_invalid` with `invalid_config_file` (`path`, `backup_path`, the copy to restore).
  Most causes write it only when `CLAUDE_CODE_STARTUP_FAILURE_RESULTS` is set (without it, `bypass_root` wrote nothing
  to stdout); a few always do. A `--resume` of a conversation Claude Code doesn't have wrote the result with
  "No conversation found with session ID: ..." and no reason (2.1.334's `resume_target_not_found`).
- **What c3code says now.** An error result has no `result` text, only `errors`, and c3code reads neither `errors`
  nor the reason: the desktop says "Turn failed (error_during_execution)" and nothing after, c3code-server "Stopped in
  0.0s". The cause reaches you only through stderr, which roadmap 32 guesses a fix from by its words. This goes for a
  turn that fails mid-session too (`errors` is all an error result says).
- **A conversation that's gone.** The desktop forgets a thread's session whenever Claude Code ends before it starts
  (the next message then starts a new one): right when the conversation is gone, wrong when the folder or a settings
  file is (the conversation is still there once that's fixed). c3code-server never forgets it, so a thread whose
  conversation is gone fails the same way on every message.

Considered, not in this round: the reasons only an organization's managed settings give (`org_pin_*`,
`managed_settings_*`, `provider_not_allowed`: Claude Code's own words are said, with no fix of c3code's), the
`--await-initialize` and `--initialize-fields` ones (c3code doesn't use them), restoring a config file's backup for you
(Claude Code says to check it first: c3code names it), Codex's subagents, Codex's guardian reviews (still unstable),
and those still kept for later.

**84. Why Claude Code didn't start, from Claude Code (S).** work/agent_health (portable) reads an error result: its
`errors` as Claude Code's words, and from `startup_failure_reason` the fix for the reasons a c3code user meets
(`cwd_unavailable`: the thread's folder is gone or can't be read; `shell_tool_missing`: Git for Windows, or the
PowerShell tool; `bypass_root`: another approval mode; `config_file_invalid`: the file, and the backup Claude Code found;
`resume_target_not_found`, or before it the words "No conversation found with session ID": the conversation is gone,
and the next message starts a new one; the sign-in and terms ones: sign in again, or answer the terms in a terminal or
on claude.ai; `cli_version_too_old`, `temp_dir_unusable`, `proxy_invalid`, `sandbox_required_unavailable`,
`session_held_by_background`); any other reason, Claude Code's words alone. c3code starts Claude Code with
`CLAUDE_CODE_STARTUP_FAILURE_RESULTS=1`. When a result gave a reason, its words and fix replace the guess from stderr; a
thread's session is forgotten only when the conversation is gone (with no result at all, as before). The core and the
desktop first (84a); c3code-server, its page and c3 tui next (84b), where the engine forgets the session when it's gone.
*Changed at v2.42, before the work:* one release, not two (the plan of record says why).
tests/fake_claude fails to start as its folder's `fake_startup_failure` file says (the result only with the setting,
as Claude Code); the unit tests, a desktop test, then a server check and a TUI check.

*84 done at v2.42.* The desktop test found two things the unit tests couldn't: the desktop read the words into too small a
buffer, so a conversation it no longer has (known by its words alone before Claude Code 2.1.334) wasn't seen as one, and the
desktop said the words twice, once drawn from the result and once from the engine, so a front end that draws results
itself now tells the engine so (`draws_results`) and the engine says them only for the others.

## Round 31: how full, by Claude Code's own measure (written after v2.42, before its work)

Research on 2 December 2026. Claude Code 2.1.334 is now the latest (and its Agent SDK 0.3.334); Codex 0.173.0 is out
(0.174.0 is still an alpha, now alpha.17). Codex 0.173.0's app-server schema, generated from its build and set beside
0.172.0's, adds a sign-in to an organization's config server, a failure policy for hooks an organization requires, and
a file's size in `fs/getMetadata`, and drops a web search hint: none of it reaches a c3code user. Its subagents are as
round 28 found them (`multi_agent_v2` off by default; the old `multi_agent` on but deprecated, and not offered with
c3code's settings). Claude Code 2.1.333 and 2.1.334's changelogs were read for what a front end that runs `claude -p`
meets: 2.1.333 stops a launch that gives `--allowedTools` or `--tools` several values (c3code gives neither), and 2.1.334
says "Auto-compact's per-model default is now near 400K on most current 1M models, including `-p` and SDK runs", with
an Auto-compact row in `/config` to change it. Claude Code 2.1.334 was run here as c3code runs it and asked
`get_context_usage`:

- **Its own measure.** The answer gives `maxTokens`, the window Claude Code fills, and `autoCompactThreshold`, where
  it compacts by itself (`isAutoCompactEnabled`). With no setting, here (a key that can't fetch the model list), it was
  1,000,000 and 967,000. With an auto-compact window of 400,000 (what `/autocompact` and the new `/config` row save),
  `maxTokens` was 400,000 and it compacts at 367,000; with auto-compact off, the window was 1,000,000 and there was no
  threshold. The tuned default of about 400K couldn't be seen here, but it is the same setting.
- **What c3code measures against.** The desktop's meter ("Context 42%") and its "getting full" offer (at 80%) take the
  window from a result's `modelUsage` (the model's `contextWindow`, 1,000,000 for these models), so with a 400K window
  the meter says 37% when Claude Code compacts, and the offer never comes. The insights page's "over 60% full" uses the
  same number. c3code-server, the remote page and c3 tui say nothing of how full a thread is.

Considered, not in this round: changing the auto-compact window from c3code (Claude Code's `/config` and `/autocompact`
do it, and it's kept in the user's settings), Codex's (its token usage gives `modelContextWindow` and c3code uses it;
where it compacts isn't in its protocol), the breakdown by kind of message (59's report already gives Claude Code's
own account when asked), Codex's subagents, Codex's guardian reviews (still unstable), and those still kept for later.

**85. How full, by Claude Code's own measure (S).** After each Claude Code turn (and once a session starts), c3code asks
`get_context_usage`, which Claude Code answers itself with no call to the model, and keeps its `maxTokens` as the
thread's window and `autoCompactThreshold` (or none) as where it compacts; a result's `modelUsage` is used only until
that answer comes, as now. The meter is the fill of that window and names where it compacts ("Context 42% \u00B7
compacts at 92%"), or says it won't; the "getting full" offer comes at 80% of the window only when Claude Code won't
compact by itself, and otherwise near the threshold says it will compact soon (Compact now is still offered). The
insights page goes by the same numbers. The core and the desktop first (85a); then c3code-server keeps them for each
thread and says them, and the remote page and c3 tui show them (85b). tests/fake_claude answers `get_context_usage` with
a window and threshold its folder's `fake_context` file gives; the unit tests, a desktop test, then a server check and a
TUI check.

*85a done at v2.43.* The stand-in Claude's window and threshold from its folder's file reach the desktop's meter after each
turn, over the 200K its result gives (t143); near where it compacts the offer says so, and with auto-compact off the meter
says it won't compact and the offer comes at 80%.

*85b done at v2.44.* c3code-server keeps the stand-in Claude's window and threshold for the thread, in its JSON and the list's and over a restart; the page and c3 tui say how full and that it will compact soon, or that it won't compact (server checks, a TUI check).

## Round 32: where Claude Code compacts, chosen for a thread (written after v2.44, before its work)

Research on 2 December 2026. Neither agent has a new release since round 31 (Claude Code 2.1.334; Codex 0.173.0, its
next an alpha, now 0.175.0-alpha.1). So this round takes up what round 31 kept for later: choosing where Claude Code
compacts from c3code, now that c3code shows it (85). Claude Code 2.1.334 was run here as c3code runs it:

- **The window, at launch.** `--settings '{"autoCompactWindow":300000}'` gives a window of 300,000 that compacts at
  267,000 (`get_context_usage`); `"auto"` is the window tuned for the model. Its settings also take
  `modelSettings.<model>.autoCompactWindow`, what `/autocompact` saves.
- **Not live.** `apply_flag_settings` with `autoCompactWindow`, top-level or under `modelSettings`, is taken into the
  flag layer (`get_settings` lists it) but the session's window stays as it started. A changed window takes effect when
  the session next starts (resumed, its conversation kept).
- **Off and on, live.** `apply_flag_settings` with `autoCompactEnabled: false` turns auto-compact off at once (no
  threshold, `isAutoCompactEnabled` false), and `true` back on.
- **One `--settings`.** Given twice, only the last is used; c3code already gives one for a sandbox policy
  (work/sandbox_policy), so the two must be one JSON object.

Considered, not in this round: saving the choice into Claude Code's own settings (`update_settings` writes only
`outputStyle` and `effortLevel`; `/autocompact` and `/config` are where to change it for every session), Codex's
compaction (where it compacts isn't in its protocol), and those still kept for later.

**86. Where Claude Code compacts, chosen for a thread (S).** A Claude Code thread can keep Claude Code's own setting (the
default: nothing given), or have a window of its own (200K, 300K, 400K, 600K, or the model's tuned one, "auto"), or
auto-compact off. c3code keeps the choice with the thread and gives it at each launch in the one `--settings` JSON
(merged with the sandbox's; engine/agent_cmd builds it, quoted to work on Windows and under a shell). Off and on go to
the running session at once (`apply_flag_settings`); a new window goes when the session next starts, and c3code says
so (the meter, 85, then says where it compacts). On the desktop it's "Where Claude Code compacts..." in Ctrl+K, and
the "getting full" offer, when it won't compact, says auto-compact is off. The core and the desktop first (86a); then c3code-server's thread JSON and an endpoint to set it, the remote page and c3 tui (86b).
tests/fake_claude logs `--settings` and `apply_flag_settings`, and answers `get_context_usage` by them; the unit tests,
a desktop test, then a server check and a TUI check.

*86a done at v2.45.* On the desktop, auto-compact off goes to the stand-in Claude's running session and the meter says it won't compact; a 300K window resumes its session with one --settings, and the meter says where it compacts (t144).

*86b done at v2.46.* c3code-server keeps the choice in its index and gives the choices in the thread's JSON; POST /api/thread/compact turns auto-compact off at once or restarts the session with a window (refused while a turn runs); the remote page's "Compacts" list and c3 tui's "Where Claude Code compacts…" set it (server and TUI tests).

## Round 33: a question on the side, while Claude Code works (written after v2.46, before its work)

Research on 2 December 2026. Neither agent has a new release since round 32 (Claude Code 2.1.334; Codex 0.173.0, its
next an alpha, now 0.175.0-alpha.4). Codex's guardian reviews are still marked unstable (their notifications'
"shape is expected to change soon") and its subagents (`multi_agent_v2`) are still off by default. So this round looks
at what Claude Code 2.1.334 takes that c3code doesn't send, and finds `side_question`, the request behind Claude Code's
own `/btw`. It was run here as c3code runs Claude Code (`-p`, stream-json both ways):

- **The request.** `{"subtype":"side_question","question":"...","history":[{"question":"...","response":"..."}]}`.
  Claude Code first says `{"type":"system","subtype":"control_request_progress","request_id":...,"status":"started"}`,
  then answers `{"response":"...","synthetic":false}` (`response` null if the model gave no text).
- **While a turn runs.** Sent six seconds into a turn writing a 400-word story, it was answered at once, from the
  conversation so far (a word given in the message), and the turn went on and finished as before.
- **Not in the conversation.** The model answers with no tools ("Side questions cannot use tools"), in one reply, and
  neither the question nor the answer is added: asked next whether it had been asked about the word, the session said
  no. `history` carries earlier side questions and answers, so a follow-up can build on them.
- **What c3code does today.** A message sent while a turn runs is steered into it (turn_steer) or waits; either way it
  becomes part of the conversation. There is no way to ask what Claude is doing, or about something it said, without
  adding to it.

Considered, not in this round: Codex (no such request: a side question there would be a fork, `thread/fork` with
`ephemeral`, and a turn on it, with its tools; a later round if wanted), the `autocompact_state` message Claude Code
2.1.334 now sends at start (where it compacts and why: 85 already asks `get_context_usage`), `fork_conversation` (only
under Remote Control), Codex's subagents and guardian reviews (above), and those still kept for later.

**87. A question on the side (S).** In a Claude Code thread, a question can be asked on the side, while Claude works
or between turns: "/btw" and the question in the message box (Claude Code's own word), or "Ask on the side..." in
Ctrl+K. c3code sends `side_question` with the thread's earlier side questions and answers as `history` (those since
the session started, at most ten), and starting the session first if it isn't running, as Compact does. The question
and its answer are shown in the thread set apart ("On the side"), kept in its log but never sent as part of the
conversation, and said to a screen reader; while it's being answered the thread says so. A second one while the first
is answered waits for it. An error or no answer is said. Codex and ACP threads say it's Claude Code's. The core
(providers/claude_stream builds the request and reads the answer; engine/turn's `turn_side_question` and the answer
through the sink) and the desktop first (87a); then c3code-server (`POST /api/thread/side`, the answer in the thread),
the remote page and c3 tui (87b). tests/fake_claude answers `side_question` from what it was sent; the unit tests, a
desktop test, then a server check and a TUI check.

*87a done at v2.47.* "/btw" and a question in the message box, or "Ask Claude Code on the side…" in Ctrl+K, sends Claude Code's side_question while it works or between turns (its session started first if it isn't running); the answer is shown under "On the side" with the question, read to a screen reader, and never sent as a message; up to ten earlier ones go with the next as its history; a second waits for the first; a Codex thread says it's Claude Code's; an error is said (t145).

*87b done at v2.48.* c3code-server asks it (POST /api/thread/side, or "/btw" sent as a message), starting the session first; the question and its answer come in the thread set apart, never as a message; its JSON says while one is answered and gives the last answer; a second waits, a third is refused; Codex threads refuse it; /btw is among Claude Code's commands; the remote page says the answer to a screen reader; c3 tui puts "/btw " in its message box from Ctrl+K. The history is built in the core for both (server and TUI checks).

## Round 34: a message sent while it works, taken back while it waits (written after v2.48, before its work)

Research on 2 December 2026. Neither agent has a new release since round 33 (Claude Code 2.1.334; Codex 0.173.0, its
next an alpha, now 0.175.0-alpha.9). So this round set the requests Claude Code 2.1.334 takes beside the ones c3code
sends, as round 33 did, and ran the ones a person would meet. Most are Claude Code's own screens (`get_*_dialog`),
claude.ai's (`rename_session`, `get_workspace_diff`) or marked internal (`post_turn_summary`, `export_conversation`).
One is neither: `cancel_async_message`. Claude Code 2.1.334 was run here as c3code runs it (`-p`, stream-json both ways):

- **What it says of a message.** A user message given a `uuid` is followed by `command_lifecycle` lines for it:
  `queued` when it's received, `started` when a turn takes it in, `completed` when that turn ends.
- **A message while it works waits.** One sent with `priority: "next"` four seconds into a turn (61, steering) stays
  `queued` until the turn's next step: after a tool's result, or, in a turn that writes one long reply and uses no tools,
  not until that reply ends. Here it was taken in after the first of two shell commands (`started`, and the next
  `status` lists both messages' uuids), and the reply did what it asked.
- **Taken back.** `{"subtype":"cancel_async_message","message_uuid":"..."}` while it's `queued` answers
  `{"cancelled":true,"message_uuid":"..."}`, the message's lifecycle says `cancelled`, and the turn goes on without it
  (asked to name a cat and to say a word, the story did neither). Once it's `started`, the answer is
  `{"cancelled":false}` and nothing changes.
- **What c3code does today.** It sends a message while Claude Code works with no `uuid` and says "Sent while it works:
  it takes it at its next step." It doesn't know when (or whether) it was taken in, and once sent there is no way to
  take it back: only Stop, which ends the whole turn. The undo before sending (a grace period, on the desktop) ends
  before it reaches Claude Code.

Considered, not in this round: Codex (its `turn/steer` is taken into the turn at once, with nothing to take back), a
message waiting with `priority: "later"` (c3code keeps its own queue of those and can already discard it), Claude Code's
`autocompact_state` (85 asks `get_context_usage`), `post_turn_summary` and `task_summary` (internal, and their words
change), `rename_session` (claude.ai's titles), and those still kept for later.

**88. A message sent while it works, taken back while it waits (S).** c3code gives each message it sends Claude Code a
`uuid` and reads `command_lifecycle` for it. A message sent while Claude Code works is shown as waiting for its next
step until Claude Code takes it in, then as taken in ("Claude Code took in your message"). While it waits it can be
taken back: c3code sends `cancel_async_message`; when Claude Code says it's cancelled, the thread says so and the text
goes back into the message box (or, where there is none, is shown), and it isn't part of the conversation; when it
says it was already taken in, the thread says that instead. A turn that ends with one still waiting takes it in as
its next turn, as now. Codex threads don't offer it (their steer is taken at once). On the desktop, "Take back the
message sent while it works" in Ctrl+K (it takes back the last one that still waits; the message box's Up arrow
stays the history it is). The core (providers/claude_stream gives the `uuid`, builds the request and
reads the lifecycle; engine/turn's `turn_unsteer`, and the sink says taken in, taken back or too late) and the desktop
first (88a); then c3code-server (`POST /api/thread/unsteer`, the waiting message in the thread's JSON), the remote
page's "Take it back" and c3 tui's command (88b). tests/fake_claude holds a message sent while it works until its
next step (a time its environment gives), says its lifecycle and answers `cancel_async_message`; the unit tests, a
desktop test, then a server check and a TUI check.

*88a done at v2.49.* A message sent while the stand-in Claude works carries its uuid; taken back from Ctrl+K before its next step, it's said and back in the message box, and sent again it's taken in and said; when the stand-in had just taken it in, it's too late, and said (t146).

*88b done at v2.50.* c3code-server takes one back (POST /api/thread/unsteer), says what happened in the thread, and gives how many wait and the last taken back in its JSON; Codex threads refuse it; the remote page's "Take it back" puts its text back in the message box; c3 tui's Ctrl+K takes it back (server and TUI checks).

## Round 35: fast, chosen for a thread (written after v2.48, before its work)

Research on 2 December 2026. Neither agent has a new release since round 34 (Claude Code 2.1.334; Codex 0.173.0, its
next an alpha, now 0.175.0-alpha.10). Round 34 went through what Claude Code takes that c3code doesn't send, so this
round did the same for Codex 0.173.0: the app-server methods, and the fields of the requests c3code already sends.
Most of the methods are Codex's own app (thread sections, attachments, plugin sharing, its marketplace) or already
considered (`thread/shellCommand`, `command/exec`, `fuzzyFileSearch`, `mcpServer/tool/call`, `thread/name/set`); of the
fields, one has a counterpart in Claude Code that c3code doesn't use either: a faster tier. Both were run here:

- **Codex.** `model/list` gives each model its tiers: every model now has `{"id":"priority","name":"Fast"}` with its
  own words ("2x speed, increased usage", "1.5x speed"), and some have it as their default (`defaultServiceTier`).
  `thread/start` (and `thread/resume`) take `serviceTier` and answer the tier that applies (`priority`; `"fast"` is
  taken as `priority`, `"default"` is standard speed, a tier it doesn't know is dropped). `turn/start`'s `serviceTier`
  changes it for that turn and those after.
- **Claude Code.** It has a fast mode (`/fast`, "Toggle fast mode (Opus 5.5)"; `initialize` says which models take
  it, `supportsFastMode`). Under c3code (`-p`, stream-json) it's off and can't be turned on: the init answer and every
  `result` say `"fast_mode_state":"off","fast_mode_disabled_reason":"sdk_opt_in_required"`, and `/fast on` says
  "Fast mode is not available in the Agent SDK". The opt-in is `"fastMode":true` in the flag settings at launch
  (`--settings`); it also turns fast mode on ("When true, fast mode is enabled"). `apply_flag_settings` with it is
  accepted but doesn't opt a running session in. Opted in, `/fast off` turns it off in the session at once ("Fast mode
  OFF (this session only)") and `/fast on` back on. Where it can't serve, the state stays off with Claude Code's
  reason (`extra_usage_disabled`, `model_not_allowed`, `not_first_party`, `network_error`, `pending`, ...): on this
  machine's account, "Fast mode unavailable: Fast mode requires usage credits". Each result's `usage.speed` says
  `standard` or `fast`. (Fast mode actually on wasn't seen here, for that reason.)
- **What c3code does today.** Neither: no `serviceTier`, no `fastMode`. A Codex model whose default is the fast tier
  runs fast without c3code saying so, and "/fast" from c3code's list of Claude Code's commands says it isn't available.

Considered, not in this round: Codex's `thread/inject_items` (items added to what the model sees with no turn: no
request a person makes needs it yet), `thread/turns/list` and `thread/items/list` (c3code keeps its own log),
`permissionProfile/list` (c3code's sandbox policy chooses for both agents), `outputSchema` (a reply's JSON shape: for
programs, not people), Codex's `thread/approveGuardianDeniedAction` (guardian reviews, still unstable), and those still
kept for later.

**89. Fast, chosen for a thread (S).** A thread can be Fast, or not, or left to the agent (the default, and today's:
nothing given). The choice is kept with the thread. For Codex, c3code gives `serviceTier` with each turn (`priority`
when Fast, `default` when turned off), says when Codex runs fast by itself (a model whose own default is the fast tier:
`thread/start` answers `priority`), and offers Fast only for a model whose `model/list` gives it, with Codex's words
for it. For Claude Code, c3code gives
`"fastMode":true` in the one `--settings` at launch (merged with the sandbox's and where it compacts, 86); a change in a
running session goes when the session next starts (resumed, its conversation kept), and c3code says so. c3code reads
`fast_mode_state` and `fast_mode_disabled_reason` from the init answer and each result: chosen Fast but off, the thread
says why once in plain words (needs usage credits, not this model, not this provider, ...); on, the thread shows Fast
where it shows the model, and a turn's cost line says it ran fast (`usage.speed`). On the desktop it's "Fast" in Ctrl+K
(on and off) and beside the model in the thread's header. The core (providers/claude_stream and codex_rpc read and
give it; engine/agent_cmd's settings; work/fast_mode (portable) words the states) and the desktop first (89a); then
c3code-server (the thread's JSON, `POST /api/thread/fast`), the remote page and c3 tui (89b). tests/fake_claude logs
`--settings` and answers with a fast state (one its environment gives) and tests/fake_codex logs `serviceTier` and
lists a model with the tier; the unit tests, a desktop test, then a server check and a TUI check.

*89a done at v2.51.* "Turn on Fast" resumes the stand-in Claude's session with "fastMode" in its one --settings; it says it's on (said; its result ran fast), and, when the stand-in says why not, that's said in plain words; the stand-in Codex's next turn asks for its fast tier and says it, in its words, and a model fast by itself is said and turned off (t147).

*89b done at v2.52.* c3code-server keeps the choice (POST /api/thread/fast), resumes Claude Code's session with it (refused while a turn runs) and asks Codex's next turn for its tier; what each says comes in the thread, and its JSON gives the choice and whether it runs fast; other agents refuse it; the remote page's "Fast" button and c3 tui's "Turn Fast on or off" (server and TUI checks).

## Round 36: another model when Claude's fails (written after v2.52, before its work)

Research on 2 December 2026. Neither agent has a new release since round 35 (Claude Code 2.1.334; Codex 0.173.0, its
next an alpha, now 0.175.0-alpha.10). Codex's guardian reviews are on by default now (`guardian_approval` stable), but
only when a person chooses `approvalsReviewer: "auto_review"`, and their notifications are still marked unstable
("expected to change soon"); its old subagents (`multi_agent`) are deprecated and, as round 31 found, not offered. So
this round went the other way from round 34: what Claude Code 2.1.334 says that c3code never reads. Of the 44 kinds of
`system` message c3code ignores, most are its own app's (`ui_*`, `voice_call_talk`, cloud workers, Remote Control) or
already covered another way; one says something a person needs to know and c3code can't tell them today. It was run
here as c3code runs Claude Code (`-p`, stream-json both ways):

- **Another model, for the turn.** Started with `--fallback-model`, a turn whose model fails goes on with the other
  one, and Claude Code says so: `{"type":"system","subtype":"model_fallback","trigger":"model_not_found",
  "original_model":"claude-nonexistent-9","fallback_model":"claude-sonnet-5-5","content":"Switched to Sonnet 5.5
  because claude-nonexistent-9 is not available"}`. Its triggers: `model_not_found`, `permission_denied` (the
  organization has no access), `overloaded` (repeated 529s), `server_error`, `last_resort`, `model_blocked`. The reply,
  `message.model` and the result's `modelUsage` are the other model's.
- **Only for that turn.** The next message tries the thread's model again; with it still failing, it's switched and
  said again (two turns here: said twice).
- **Without one.** The turn ends at once with Claude Code's words, "There's an issue with the selected model
  (claude-nonexistent-9). It may not exist or you may not have access to it." c3code gives no `--fallback-model`, so
  this is what a c3code user gets today. (An overloaded model couldn't be brought about here; its trigger is in the
  schema, as above.)
- **The same model.** `--fallback-model sonnet` with `--model sonnet` is taken without a word, and means nothing.

Considered, not in this round: `model_consent_fallback` (a model that needs usage credits, declined in Claude Code's
own consent prompt: c3code's sessions don't show it), `post_turn_summary` (Claude Code's own one-line status of a turn:
c3code has its own, 37), `turn_preempted` (only for messages sent with `mayRestartTurn`, which c3code doesn't send),
`late_allow_not_run` (cloud workers'), `session_title_changed` (only under Remote Control), Codex's guardian reviews
(still unstable), and those still kept for later.

**90. Another model when Claude's fails (S).** An app-wide setting: when a Claude Code thread's model fails
(unavailable, not allowed, overloaded, a server error), its turn goes on with another of Claude Code's models, or
doesn't (the default, and today's). The setting is kept with c3code's settings. c3code gives `--fallback-model` when a
session starts, unless it's the thread's own model; a change goes when each session next starts. c3code reads
`model_fallback`: Claude Code's words are said in the thread (once a turn, a screen reader told for the thread you're
in), and the turn's line says the model it ran on. With no fallback set, a turn that failed because
its model is unavailable or overloaded says, after Claude Code's words, where to choose one. Codex's own reroute is
already said (43). On the desktop it's "Another model when Claude's fails" in Ctrl+K (the models, and None). The core
(providers/claude_stream reads it; work/agent_say words it; the launch's arguments) and the desktop first (90a); then
c3code-server (its own setting, `GET` and `POST /api/claude/fallback`; what's said comes in the thread), the remote
page and c3 tui (90b). tests/fake_claude logs `--fallback-model`, and for a model its environment names as failing
switches and says so as Claude Code does (or, with none, fails as it does); the unit tests, a desktop test, then a
server check and a TUI check.

*90a done at v2.53.* Ctrl+K "Another model when Claude's fails" lists None and Claude's models and keeps the choice with c3code's settings; the next session starts with --fallback-model, and when the stand-in Claude's model fails, its words for the switch are said for that turn; with none set, the failed turn says where to choose one (t148).

*90b done at v2.54.* c3code-server keeps the choice (GET and POST /api/claude/fallback, the owner's) and starts each Claude Code session with it; the switch is said in the thread and its Done line names the model it ran on; with none, the failed turn says where to choose one; the remote page's "If the model fails" beside the model and c3 tui's Ctrl+K choose it (server and TUI checks).

## Round 37: what Claude Code did to the repository, followed (written after v2.54, before its work)

Research on 2 December 2026. Neither agent has a new release since round 36 (Claude Code 2.1.334; Codex 0.173.0). Round
36 went through the kinds of `system` message Claude Code 2.1.334 sends that c3code never reads; this round takes the
next of them that changes what a person sees. It was run here as c3code runs Claude Code (`-p`, stream-json both
ways), in a repository with a remote, asked to commit a file and push:

- **As it happens.** Right after each git command, mid-turn: `{"type":"system","subtype":"vcs_state_changed",
  "kind":"commit","branch":"main","cwd":"..."}`, then the same with `"kind":"push"`. Its kinds: `commit` (a cherry-pick
  too), `push`, `merge`, `rebase`; dry runs aren't said. A push of several branches is one each; `branch` is left out
  when Claude Code can't tell. Claude Code calls it a signal to look again, not the state itself.
- **What it did, exactly.** The tool's result carries it too: `tool_use_result.gitOperation` was `{"commit":{"sha":
  "fc86089","kind":"committed","branch":"main"},"push":{"branch":"main"}}`. Its schema also has `commit.kind`
  `amended` and `cherry-picked`, `branch` (`{"ref","action":"merged"|"rebased"}`) and `pr` (a pull request it made
  with `gh`: `number`, `url`, and `action`, from `created` and `merged` to `ready` and `draft`; `changed` false when
  `gh` had nothing to do). Claude Code calls it "client-facing": for a front end to show git activity without
  reading the command's output.
- **What c3code does today.** It looks at the folder's git state only when the turn ends. What follows a push (CI
  watching, features/ci_checks; the pull request onto its Linear issue, features/linear) follows only a push made from c3code's own commit dialog (EV_PUSHED), so a branch
  Claude pushed itself isn't watched, and nothing says it was pushed.

Considered, not in this round: Codex (no such notice; reading its commands for "git push" would be c3code guessing),
`task_summary` (Claude Code's own phrase for what it's doing: c3code says what's running now, 66), `turn_duration` and
`per_turn_effort_changed` (for Claude Code's own records), `memory_saved` (its auto-memory, which c3code's sessions don't
use), `stop_hook_summary` (c3code says hooks, 47), and those still kept for later.

**91. What Claude Code did to the repository, followed (S).** When Claude Code says it committed, pushed, merged or
rebased (`vcs_state_changed`), c3code looks at the folder's git state then, not only when the turn ends; and the thread
says what it did, from the tool's `gitOperation`: a commit (its short id, amended or cherry-picked, on which branch), a
push, a merge or rebase, a pull request (its number and link, and what was done to it; nothing when `gh` had nothing to
do). A push it made is followed as one made from c3code is: CI is watched when the project asks for it, and its pull request
goes onto the thread's Linear issue, as after c3code's own push. The core (providers/claude_stream reads it; engine/turn passes it on; work/agent_git (portable) words
it) and the desktop first (91a); then c3code-server (said in the thread; the thread's JSON gives
what it last did, `git_did`, with when), the remote page (beneath the thread's title) and c3 tui (91b). tests/fake_claude commits and pushes when asked to, as
Claude Code says it; the unit tests, a desktop test, then a server check and a TUI check.

*91a done at v2.55.* When the stand-in Claude commits and pushes, saying it as Claude Code 2.1.334 does, the thread says what it did (the commit's short id, the branch, the push) once, from the tool's gitOperation; git is looked at again on each signal; and its push is followed as c3code's own is: CI is watched, as the project asks (t149).

*91b done at v2.56.* c3code-server says what the stand-in Claude did to the repository in the thread, once, and gives the last it did in the thread's JSON (git_did, with when), kept with the thread; the remote page shows it beneath the title and c3 tui's status line ends with it (server and TUI checks).

## Round 38: a hook's output as it runs (written after v2.56, before its work)

Research on 2 December 2026. Neither agent has a new release since round 37 (Claude Code 2.1.334; Codex 0.173.0, its
next an alpha). Of the 72 kinds of `system` message Claude Code 2.1.334 has, c3code reads 25; of the rest, all but a
dozen are marked internal (for claude.ai, its desktop app or its own records). Of that dozen, the one a person would
meet is `hook_progress`. Claude Code was run here as c3code runs it (`-p`, stream-json both ways,
`--include-hook-events`), with a `PreToolUse` hook on Bash that prints three lines two seconds apart, one to stderr:

- **As it runs.** After `hook_started`, about once a second while the hook's output grows: `{"type":"system",
  "subtype":"hook_progress","hook_id":"...","hook_name":"PreToolUse:Bash","hook_event":"PreToolUse","stdout":"checking
  style 1/3\n","stderr":"","output":"checking style 1/3\n"}`. Each carries all the output so far, not the new part;
  `output` is stdout and stderr together, in the order written. Then `hook_response` as before.
- **Its name.** `hook_name` is the event and the matcher (`PreToolUse:Bash`), not a name of the hook's own: c3code says
  "Running the PreToolUse hook (PreToolUse:Bash)" today.
- **What c3code does today.** While a hook runs, what's running now (66) says which, and nothing more until it ends: a
  hook that runs a test suite or a linter for a minute says nothing of how far it is.

Considered, not in this round: `permission_check_status` (Claude Code says when a step has waited four seconds on auto
mode's check; marked internal, and here auto mode let both commands tried, a write and a network call, through with no
check at all, through a proxy that logged each request, so it couldn't be seen), `turn_preempted` (only for a host that
declares it in its initialize request, with a rollout flag), `session_title_changed` and `task_list_statuses`
(internal; c3code keeps its own titles and tasks), `api_error` (internal twin of `api_retry`, which c3code reads),
Codex (its `hook/started` and `hook/completed` carry no output as it runs), and those still kept for later.

**92. A hook's output as it runs (S).** While a Claude Code hook runs, what's running now says its last line of output
so far, as `hook_progress` brings it ("Running the PreToolUse hook for Bash: checking style 2/3"), cut to a line, with
a terminal's colour codes dropped; and a hook named for its event and matcher is said that way ("the PreToolUse hook
for Bash", not "(PreToolUse:Bash)"). work/running_now (portable) keeps and words it; providers/claude_stream and
engine/turn pass it on. What's running now reaches every front end from the engine, so this ships whole at v2.57, as
84 did: tests/fake_claude's slow hook prints as it runs; the unit tests, the desktop's test of what's running now
(t124), the server check and the TUI check.

*92 done at v2.57.* While the stand-in Claude's hook runs, what's running now says its last line of output as it comes, on the desktop (t124), in c3code-server's thread JSON and on the remote page (server checks), and in c3 tui (TUI check); a hook named by its event and matcher is said as one.

## Round 39: Codex's subagents, when you turn them on (written after v2.57, before its work)

Research on 3 December 2026. Claude Code 2.1.335 is out; its stream sends the same 175 kinds of message (`subtype`) as
2.1.334, and its new `Interrupt` hook tells a hook who stopped a turn (c3code stops one only when a person presses
Stop, which Claude Code already reports as a person's, through a client). Of the kinds c3code doesn't read, the one
not yet looked at that a person would meet, `instruction_size_warning`, is sent to Claude Desktop's Code tab alone.
Codex has no new release (0.173.0; its next an alpha, now 0.175.0-alpha.24). So this round takes the item rounds 28 to
38 kept for later most often: Codex's subagents. They're off by default (`multi_agent_v2`), and one line in a person's
own Codex settings turns them on, for every front end Codex has, c3code's too. Codex 0.173.0 was run here as c3code
runs it (`app-server`), with `[features] multi_agent_v2 = true` and a stand-in model that spawns one:

- **What the model gets.** One `collaboration` tool set: `spawn_agent` (a task name, a message, `fork_turns`, a model
  and effort if it wants), `followup_task`, `send_message`, `wait_agent`, `interrupt_agent` and `list_agents`.
- **What c3code is sent.** On the thread: a `subAgentActivity` item for each start (`kind` `started`, with
  `agentThreadId`, `agentPath` `/root/lint` and its model), each follow-up (`interacted`), each stop (`interrupted`)
  and each end (`completed`); and a `collabAgentToolCall` item for the model's `wait`. And on the same connection, the
  subagent's own thread, whole: its `turn/started`, its items (its reply, its commands), its `thread/tokenUsage/updated`
  and its `turn/completed`, each with the subagent's `threadId`.
- **What c3code does with it today.** It doesn't look at `threadId`: the subagent's reply is shown as Codex's own, its
  `turn/started` is taken for a turn Codex started itself (77), its token use for the thread's, and its `turn/completed`
  ends the thread's turn while Codex is still working on it. Nothing says a subagent ran, or what it found.
- **Outliving the turn.** A subagent the model doesn't wait for goes on after the thread's turn has ended; its reply,
  its `turn/completed` and the thread's `subAgentActivity` `completed` come then, between turns, with no new turn.
- **Stopping one.** `turn/interrupt` with the subagent's thread and turn stops it alone: the thread's turn goes on, and
  the subagent's own `turn/completed` says `interrupted` (with no `subAgentActivity` on the thread for it).

Considered, not in this round: `send_message` and `followup_task` from c3code (the model's to use; a person's message
goes to the thread), each subagent's own steps (its thread can be read with `thread/read`, a later round's if asked),
Codex's guardian reviews (still unstable), and those still kept for later.

**93. Codex's subagents, when you turn them on (S).** What Codex sends for another thread on the connection (a
subagent's) is kept apart from the thread's own: never its reply, its turn, its tokens or its turn's end. Each subagent
is one of the thread's tasks (44), as Claude Code's background work is: listed while it runs (its task name, "Codex
subagent"), its end said in the thread with its last words ("A subagent finished: lint. style ok."), a stopped one said
too; and Stop on it stops it alone (56), through `turn/interrupt` for its thread. providers/codex_rpc (portable) keeps
the thread's own id and each subagent's thread, turn and last words, and makes task messages of its start (from
`subAgentActivity`) and of its end (from its own `turn/completed`: done, stopped or failed);
engine/turn lists them and stops one; work/agent_tasks words a subagent's end; the desktop's Codex view leaves out
another thread's notifications. tests/fake_codex spawns a subagent when asked, a quick one and one that runs until it's
stopped; the unit tests, a desktop test, a server check and a TUI check. What the engine lists reaches every front end,
so this ships whole at v2.58.

*93 done at v2.58.* With the stand-in Codex's subagents, what it sends for a subagent's thread stays out of the thread (its reply, its steps, its tokens, its turn's end); each subagent is listed while it runs and its end said with its last words, on the desktop (t150), in c3code-server and on the remote page (server checks), and in c3 tui (TUI check); one that outlives the turn is stopped alone, through turn/interrupt for its thread, from each of them.

## Round 40: a question on the side, to Codex too (written after v2.58, before its work)

Research on 3 December 2026. Claude Code 2.1.336 is out: one new kind of message, `subagent_file_changes` (the files
subagents and Stop hooks changed, marked internal and sent only to a host that asked for Bash edit diffs), and new
internal fields on a subagent's end (its API error, its turn limit). Codex has no new release (0.173.0; its next an
alpha, now 0.175.0-alpha.26). So this round takes up what round 33 kept for later: a question on the side to Codex.
Codex's own app has one ("side chats"), and 0.173.0 was run here as c3code runs it (`app-server`), with a stand-in
model and a turn running a six-second command:

- **How.** `thread/fork` with `ephemeral: true` (and `excludeTurns: true`, which Codex requires of an ephemeral fork)
  makes a thread from the conversation so far that's never saved: no rollout file, not in Codex's list of threads. A
  `turn/start` on it, with the question, is answered from the conversation, while the thread's own turn goes on.
  `thread/unsubscribe` closes it after.
- **What the model sees.** The conversation up to now, with the running turn ended for it alone ("The user interrupted
  the previous turn": in the fork, not the thread). Codex's own side chats add a boundary first, as a developer
  message: what came before is for reference, nothing in it is to be carried on, nothing is to be changed.
  `developerInstructions` on the fork are not used; `thread/inject_items` puts the boundary in, and it reaches the model.
- **Keeping it from changing anything.** The fork takes its own `sandbox` (`read-only`) and `approvalPolicy`
  (`never`): it can read and search, as Codex's side chats can, and asks for nothing.
- **Its notifications.** The fork's `turn/started`, items, token use and `turn/completed` come on the same connection
  with its own `threadId`, as a subagent's do (93): since v2.58 c3code keeps another thread's out of the thread; today it
  would take them for a subagent's it doesn't know, and drop them.
- **A thread with no turn yet** can't be forked ("no rollout found"): there's nothing to ask about yet.

Considered, not in this round: Codex's side chats kept and reopened (c3code's side answers are shown in the thread
already), `subagent_file_changes` (internal), a subagent's turn limit and API error (internal), Codex's guardian reviews
(still unstable), and those still kept for later.

**94. A question on the side, to Codex too (S).** "/btw" and a question, or "Ask on the side..." in the palette, in a
Codex thread as in a Claude Code one (87): Codex answers it from the conversation while it works or between turns, and
neither the question nor the answer becomes part of the conversation. providers/codex_rpc (portable) forks the thread,
ephemeral, read-only and asking nothing, puts in the side conversation's boundary (with the earlier questions on the side
and their answers, as Claude Code is given them), asks, keeps the fork's notifications apart from the thread's and from
a subagent's, takes its answer from its turn's end, and closes it; engine/turn gives the answer to the front end as
Claude Code's is; a thread with nothing in it yet is said so. tests/fake_codex answers on a fork; the unit tests, the
desktop's test of a question on the side, a server check and a TUI check. What the engine answers reaches every front
end, so this ships whole at v2.59.

*94 done at v2.59.* With the stand-in Codex, "/btw" in a Codex thread, while it works, is asked on an ephemeral, read-only fork that asks nothing, after the side conversation's boundary; the turn goes on, the answer is shown set apart and never sent as a message, the fork's steps and tokens aren't the thread's, the fork is closed, and the next question goes with the first as its history; a thread with nothing in it yet is said so; a thread whose session isn't running starts it first. On the desktop (t151, and t145 for Claude Code), in c3code-server and on the remote page (server checks), and in c3 tui (TUI check).

## Round 41: sent to the background (written after v2.59, before its work)

Research on 3 December 2026. Codex 0.174.0 is out: its app-server sends the same notifications and takes the same
requests as 0.173.0; what's new is small (an MCP server's start says how long it took, `durationMs`; a filter by
connector when listing MCP servers; an image's metadata on an item; moderation results on a reply). Run here as c3code
runs it, with a stand-in model that runs a command asking "Proceed? [y/N]" and answers it, it says what the model typed
(`item/commandExecution/terminalInteraction`, with its `stdin`); in a terminal the command's own output already shows
it, so that is kept for later. Claude Code has no new release (2.1.336). Going through what Claude Code takes from a
host that c3code doesn't send yet, one a person would use: `background_tasks`, in its SDK's types "the control-request
equivalent of Ctrl+B". Claude Code 2.1.336 was run here as c3code runs it, told to run a 25-second command in the
foreground:

- **What it says of a command run in the foreground.** `task_started` with `is_backgrounded: false`, its `task_id`,
  `tool_use_id`, description and `task_type` (`local_bash`); by its SDK's types, a subagent run in the foreground too.
  c3code keeps these (44) and lists only the background ones; while one runs, the turn waits on it.
- **Sending it there.** `background_tasks` with its `tool_use_id`: Claude Code answers `backgrounded: true`, says
  `task_updated` (`is_backgrounded: true`) and `background_tasks_changed`, and the tool's result tells the model the
  command "was manually backgrounded by user", with its output file. The turn goes on at once; the command runs on, and
  its end is a `task_notification` like any background task's, between turns too.
- **One that already ended.** The same request for a step that's done answers `backgrounded: false`, and nothing else.
- **All at once.** With no `tool_use_id`, every foreground task goes (Ctrl+B); the answer is empty.

Considered, not in this round: Codex (no such request: a long command already hands back to the model while it runs,
and the model looks in on it), Codex's `terminalInteraction` (above), `start_shell_task` (a command started by the host, not the model: c3code's
own commands, `&` in the message box, run beside the agent already), MCP servers' start times, and those still kept for
later.

**95. Sent to the background (S).** While Claude Code runs a command or a subagent in the foreground, "Send to
background" sends it there, as its own Ctrl+B does: c3code says what's running in the foreground (its description), and
asks `background_tasks` for its `tool_use_id`. Claude Code goes on with the turn; the command joins the thread's
background tasks (44): listed, its output to hand (60), stoppable (56), and its end said. The thread says it: "Sent to
the background: Run the full test suite. Claude Code goes on." One that had ended already is said so. engine/turn keeps
which of Claude Code's tasks runs in the foreground (from work/agent_tasks), sends the request, and says the answer;
providers/claude_stream makes the request. The desktop's Ctrl+K and c3 tui's palette have "Send to background" while
one runs; c3code-server says it with the thread and takes `/api/background`; the remote page has the button beside
Stop. tests/fake_claude runs a command in the foreground when asked and sends it to the background as 2.1.336 does;
the unit tests, a desktop test, a server check and a TUI check. What the engine sends and says reaches every front end,
so this ships whole at v2.60.

*95 done at v2.60.* With the stand-in Claude Code, a command or subagent the turn waits on has "Send to background: X" in Ctrl+K (and c3code-server's /api/background, the remote page and c3 tui); it's asked of Claude Code for that one's tool_use_id, the answer is said in the thread, the task is one of the thread's background tasks from then (listed, its output, Stop) and its end is said; one that isn't running any more is said so. On the desktop (t152), in c3code-server and on the remote page (server checks), and in c3 tui (TUI check).

## Round 42: Claude Code's status (written after v2.60, before its work)

Research on 3 December 2026. Neither agent has a new release since round 41: Codex's changelog stops at 0.173.0 (0.174.0
is on npm, looked at in round 41), Claude Code's at 2.1.335 (2.1.336 is on npm, looked at in round 41). Going on
through what Claude Code 2.1.336 takes from a host that c3code doesn't send yet, those not looked at before:

- **`get_status`**: "the rows of the terminal's /status screen ... every value already rendered as text, for a host
  that shows them with its own widgets". Run here as c3code runs it, it answers sections of rows: "Session" (version,
  session ID, kind, cwd, login method, the Anthropic base URL, a proxy and extra CA certificates where there are), and
  "Environment" (model, MCP servers, "1 connected", auto mode). Today "/status" in a c3code thread is sent as a message,
  and Claude Code answers "/status isn't available in this environment." This is what a person checks when Claude Code
  doesn't do what they expect (which account, which model, which base URL or proxy), and it's all text.
- **`get_plan`**: the plan in Plan mode, without its path; a session with none answers `exists: false`. c3code shows
  Claude Code's plan already, as it asks to leave Plan mode (rounds 7 and 26): kept for later.
- **`set_cwd`**: another folder for the running session, as its own /cd. A c3code thread's folder is set as it starts;
  kept for later.
- **`away_summary`** (internal, said only to Claude Desktop) and `submit_feedback`/`message_rated` (feedback to
  Anthropic): not for c3code.

Considered, not in this round: Codex (its app-server has no status of its own: c3code shows its model, folder, account
and sandbox from what it says already), the three above, and those still kept for later.

**96. Claude Code's status (S).** "/status" in the message box of a Claude Code thread, or "Claude Code's status" in
the palette, asks the running session `get_status` (its session starts first, resumed, if it isn't running, as a
question on the side's does) and never sends "/status" as a message. engine/turn says the answer in the thread as one
entry, set apart, each section's title and its rows as "label: value" lines, so a screen reader reads it as text;
one that fails is said with why. providers/claude_stream makes the request and reads the answer. The desktop's Ctrl+K
and c3 tui's palette have it in a Claude Code thread; c3code-server takes "/status" as the desktop does, and
`/api/status`; the remote page and c3 tui show the entry from the thread. tests/fake_claude answers `get_status` as
2.1.336 does; the unit tests, a desktop test, a server check and a TUI check. What the engine says reaches every front
end, so this ships whole at v2.61.

*96 done at v2.61.* With the stand-in Claude Code, /status in a Claude Code thread (or "Claude Code's status" in Ctrl+K, c3code-server's API, the remote page and c3 tui) asks the running session for its own status and shows it in the thread, as Claude Code's /status does. On the desktop (t153), in c3code-server and on the remote page (server checks), and in c3 tui (TUI check).

## Round 43: Claude Code moved to another folder (written after v2.61, before its work)

Research on 4 December 2026. Neither agent has a new release since round 42: Claude Code is still 2.1.336 on npm, Codex
0.174.0 (0.176.0 is an alpha, now alpha.2). So this round takes up what round 42 kept for later: `set_cwd`, Claude
Code's own /cd. Claude Code 2.1.336 was run here as c3code runs it:

- **The request.** `set_cwd` with `path` (tilde-expanded and canonicalized, as /cd's argument). A folder Claude Code
  hasn't been trusted in answers `status: "needs_trust"` with `directory`, and nothing changes; sent again with
  `trust_accepted: true` and `trusted_directory` echoing that string exactly, it moves. Its schema says a host should
  show "a trust dialog for exactly this string".
- **A move.** It answers `status: "ok"`, the new `cwd`, `changed: true` and `transcript_relocated: true`; a new
  `system/init` carries the new cwd and the same session ID. The next turn's commands run there, and the session's
  transcript is moved to the new folder's project, so a later resume there finds it (checked: the file is gone from
  the old project's folder and is in the new one's).
- **Refused.** A folder that isn't there answers `status: "rejected"`, `reason: "not_found"` and a `message`
  ("Couldn't find a directory at ..."). During a turn: `rejected`, `busy`, "A turn is in progress ... can only change
  while the session is idle". The same folder: `ok` with `changed: false`.

Today a c3code thread's folder is fixed when it's made; "/cd" in its message box is sent to Claude Code as a message.
Considered, not in this round: Codex (no such request looked at here), `get_plan` (above), and those still kept for
later.

**97. Claude Code moved to another folder (M).** "/cd <folder>" in the message box of a Claude Code thread, or "Move
this thread to another folder..." in the palette (it puts "/cd " in the message box, as "Ask on the side..." does), asks the
running session `set_cwd` (its session starts first, resumed, if it isn't running) and never sends "/cd" as a
message. One that needs trust asks the person, naming exactly the folder Claude Code named, and on yes is sent again
with that trust; on no nothing moves. A move changes the thread's folder (saved, and what the sidebar, the Git panel,
the terminal and the next resume use) and is said in the thread ("Claude Code moved to X."); a refusal is said with
Claude Code's own why, busy included; the same folder is said so. engine/turn sends and reads it,
providers/claude_stream builds and reads the request. c3code-server takes "/cd" as the desktop does, and
`/api/cwd {id, path}`; the answer comes later, so a folder that needs trust is said in the thread and kept on it
(`cd_trust` in /api/thread) until the person answers: the remote page shows "Trust the folder", c3 tui has "Trust the
folder Claude Code asked about", and `/api/cwd {id, trust: true}` moves there with that trust (409 if none was asked). tests/fake_claude answers `set_cwd` as 2.1.336 does; the unit tests, a desktop test, a server check and a
TUI check. What the engine says reaches every front end, so this ships whole at v2.62.

*97 done at v2.62.* With the stand-in Claude Code, "/cd <folder>" in a Claude Code thread (or "Move this thread to another folder..." in Ctrl+K and c3 tui, /api/cwd in c3code-server) asks the running session `set_cwd` and is never sent as a message; a move is said and is the thread's folder from then (saved; the next session starts there); the same folder, one that isn't there and one asked while it works are said with Claude Code's why; a folder that needs trust is asked about, naming the folder it named (the desktop's Yes/No, the remote page's "Trust the folder", c3 tui's "Trust the folder Claude Code asked about"), and on yes asked again with that trust. On the desktop (t154), in c3code-server and on the remote page (server checks), and in c3 tui (TUI check). While testing it: the stand-in Claude Code now treats the session's own folder as trusted, as Claude Code does.

## Round 44: Codex's commands that outlive the turn (written after v2.62's checks, before its work)

Research on 4 December 2026. Neither agent has a new release since round 43: Claude Code is 2.1.336 on npm, Codex
0.174.0 (0.176.0-alpha.4 is an alpha). Round 42 found that Claude Code's commands and subagents go on in the background
and c3code lists them (44), stops one (56) and says each end; Codex's subagents joined that list at 93. Going through
what Codex 0.174.0's app-server takes that c3code doesn't send: `thread/backgroundTerminals/list`, `/terminate` and
`/clean`. Codex 0.174.0 was run here as c3code runs it, with a stand-in model that starts `echo serving; sleep 40`
with `exec_command` and a 1.5-second `yield_time_ms`, then says "The server is running.":

- **What it says of such a command.** `item/started` for a `commandExecution` with its `processId` and `source:
  "unifiedExecStartup"`, `status: "inProgress"`; then the model's reply and `turn/completed`, with no `item/completed`
  for the command. The command runs on after the turn.
- **Listed.** `thread/backgroundTerminals/list {threadId}` answers `data`: each one's `itemId` (the item's ID),
  `processId`, `command` (as the model gave it) and `cwd` (`osPid`, `cpuPercent` and `rssKb` were null here).
- **Its end, between turns.** With `sleep 6`: its last output (`item/commandExecution/outputDelta`) and
  `item/completed`, `status: "completed"`, `exitCode: 0`, `aggregatedOutput` ("serving\nstopped\n"), its duration.
- **Stopped.** `thread/backgroundTerminals/terminate {threadId, processId}` answers `terminated: true`; the item
  completes `status: "failed"`, `exitCode: -1`, with its output so far; the list is empty after. A `processId` that
  isn't a number is an error (-32600, "invalid background terminal process id"). `clean` stops them all and answers
  `{}`.

Today c3code shows such a command as a step of the turn that never ends, and its end, after the turn, as a step of a
turn that's over; nothing lists it or stops it but stopping the agent. Considered, not in this round: `cpuPercent`
and `rssKb` (null here), `clean` (Stop on each, as Claude Code's tasks have), Claude Code's `get_plan` (marked
internal in 2.1.336's schema), `register_repo_root` (a folder under the session's own only: c3code's other
repositories are beside it, and it gives them `--add-dir` already), and those still kept for later.

**98. Codex's commands that outlive the turn (M).** A Codex command still running when its turn ends is one of the
thread's background tasks (44), as Claude Code's are and Codex's subagents (93): providers/codex_rpc says it as a task
message (`task_started`, kind "Codex command", the command as its description, `is_backgrounded`), keyed by its
`processId`, and its `item/completed` after the turn as its end (`task_notification`: completed, failed or stopped,
with its exit code and the end of its output), not as a step. So every front end lists it under the thread, says its
end, and has Stop for it (56): engine/turn sends `thread/backgroundTerminals/terminate` with its `processId`, and it's
said stopped when its item completes. One that ended before its turn did is a step, as today. tests/fake_codex starts a
command that outlives the turn when asked, and answers `thread/backgroundTerminals/terminate` as 0.174.0 does; the unit
tests, a desktop test, a server check and a TUI check. What the core says reaches every front end, so this ships
whole at v2.63.

*98 done at v2.63.* With the stand-in Codex, a command still running when its turn ends is one of the thread's background tasks ("Codex command"): listed under the thread on the desktop, in the thread's tasks in c3code-server and on the remote page, counted in c3 tui; its step is done and its output after the turn isn't a step (the desktop's own log of Codex's items leaves it out too); its end is said with its exit code and how its output ends; Stop sends thread/backgroundTerminals/terminate with its processId, and it's said stopped. On the desktop (t155), in c3code-server and on the remote page (server checks), and in c3 tui (TUI check).

## Round 45: what an organization allows Codex (written after v2.63's checks, before its work)

Research on 4 December 2026. Neither agent has a new release since round 44: Claude Code is 2.1.336 on npm, Codex
0.174.0 (0.176.0-alpha.7 is an alpha). Going through the requests in Codex 0.174.0's stable app-server schema that
c3code doesn't send, those not looked at before: `configRequirements/read`, `thread/attachment/*` (a host's own records
kept with a thread: c3code keeps its own) and `account/workspaceMessages/read`. Codex 0.174.0 was run here as c3code
runs it, with an organization's requirements file (`/etc/codex/requirements.toml` on Linux) that allows the approval
policies `on-request` and `untrusted` and the sandboxes `read-only` and `workspace-write`:

- **Asked.** `configRequirements/read` answers `requirements` (null where there are none): among its fields
  `allowedApprovalPolicies` and `allowedSandboxModes` (each null where the organization says nothing), as the file
  gives them.
- **A thread started with what isn't allowed.** `thread/start` with `approvalPolicy: "never"` and `sandbox:
  "danger-full-access"` (c3code's Full access) still starts: Codex falls back to `on-request` and to **read-only**, and
  says so in two `configWarning`s and two `warning`s whose words are Rust's ("falling back to required value Managed {
  file_system: Restricted { entries: [...] } ... }"), each ending "(set by /etc/codex/requirements.toml)". Its answer
  carries what it runs with: `approvalPolicy: "on-request"`, `sandbox: {type: "readOnly"}`.
- **A turn that asks for it.** `turn/start` with `approvalPolicy: "never"`, or `sandboxPolicy: {type:
  "dangerFullAccess"}` (c3code's mode switched in place, 57), is refused: -32600, "invalid thread settings
  override: invalid value for `sandbox_mode`: `DangerFullAccess` is not in the allowed set [ReadOnly, WorkspaceWrite]
  (set by ...)". The message isn't sent.

Today c3code shows those warnings as they come, Rust's words and all, and goes on showing the mode that was chosen
(Full access) while Codex works read-only; a mode switched in place to one that isn't allowed loses the next message
to a refusal. Considered, not in this round: the requirements' other fields (models, web search, login methods,
hooks: each refused or said by Codex as it comes), `thread/attachment/*` and `account/workspaceMessages/read` (above),
and those still kept for later.

**99. What an organization allows Codex (S).** providers/codex_rpc asks `configRequirements/read` as a Codex session
starts and keeps the approval policies and sandboxes it allows, and reads what `thread/start` and `thread/resume`
answer Codex runs with. engine/turn says it plainly when that isn't what the thread's mode asked for ("Your
organization's requirements for Codex (set by X) don't allow full access or working without asking: Codex works
read-only, asking when it needs to."), once a session, in place of Codex's own warnings about it. Of a mode switched in
place, what they don't allow isn't sent, so the next message goes rather than being refused, and it's said what Codex
goes on with. With no requirements nothing changes. What the engine says reaches every front end. tests/fake_codex
answers `configRequirements/read` with requirements when asked, and falls back and refuses as 0.174.0 does; the unit
tests, a desktop test, a server check and a TUI check. It ships whole at v2.64.

*99 done at v2.64.* With the stand-in Codex and an organization's requirements that allow only asking and the read-only and folder sandboxes, c3code asks what's allowed (configRequirements/read, with its own id) as the session starts; a thread started in full-access mode that falls back is said once, in plain words, with where the requirements are set, and Codex's own words about it aren't shown; a mode switched in place to one that's allowed goes as before, and to full access again only what's allowed is sent, it's said what Codex goes on with, and the next message goes through. With no requirements, nothing changes. On the desktop (t156), in c3code-server and on the remote page (server checks), and in c3 tui (TUI check).

## Round 46: Codex in a thread's other repositories (written after v2.64's checks began, before its work)

Research on 4 December 2026. Neither agent has a new release since round 45: Claude Code is 2.1.336 on npm, Codex
0.174.0 (0.176.0-alpha.7 is an alpha). Of the requests and settings in Codex 0.174.0's stable app-server schema not
looked at before, one meets a c3code user who works across repositories: what a thread's other repositories are to
Codex. A c3code thread can work in up to four other repositories beside its folder (a frontend and a backend...).
Claude Code gets them as `--add-dir`; Codex is told them in the first message, and nothing more. Codex 0.174.0 was run
here as c3code runs it, with a folder and a second repository beside it:

- **Its sandbox.** In the folder sandbox (c3code's Auto mode, `workspace-write`), Codex writes in its folder alone; its
  own command line has `--add-dir` ("Additional directories that should be writable alongside the primary
  workspace"). `thread/start` with `config: {sandbox_workspace_write: {writable_roots: [the other]}}` answers
  `sandbox: {type: "workspaceWrite", writableRoots: [the other]}`; without it, `writableRoots: []`. `thread/resume`
  takes the same `config` and answers the same. A turn's `sandboxPolicy` (c3code's mode switched in place, 57) carries
  its own `writableRoots`, so one sent without them leaves the other repositories out from then on.
- **Its skills.** `skills/list` with `cwds: [the folder]` lists the folder's skills alone; with the other repository too
  it lists that one's skills as well (`.agents/skills` in each).

Today a Codex thread in Auto mode that works in another repository asks before each write there (or fails it), though
the person attached that repository to the thread to have it worked on; that repository's skills aren't offered after
"$". (The sandbox itself can't be watched here: this container runs Codex as root, without bubblewrap.) Considered, not
in this round: `skills/extraRoots/set` (skills from other roots for every thread of the session: a thread's
repositories are its own), `threadSection/*` and `thread/delete` (c3code keeps its own folders and threads),
`app/list`, `plugin/*` and `experimentalFeature/*` (marked experimental, or other front ends'), and those still kept
for later.

**100. Codex in a thread's other repositories (S).** A Codex thread's other repositories go with its session: engine/turn
puts them in the `config` it gives `thread/start`, `thread/resume` and `thread/fork` (`sandbox_workspace_write.
writable_roots`, beside the MCP servers of 78), in the `writableRoots` of a folder sandbox switched in place, and in the
`cwds` of `skills/list`, so their skills are offered after "$" too. Attaching or removing one while Codex runs starts its
session again with the next message, resumed, as Claude Code's does for `--add-dir` ("Codex picks it up with your next
message"). The first message still names them. Where a thread has none, nothing changes. A thread's other repositories
are the desktop's (c3code-server and c3 tui have none), so this is the core and the desktop. tests/fake_codex logs
what it's given and answers `writableRoots` and each folder's skills as 0.174.0 does; the unit tests and a desktop test.
It ships whole at v2.65.

*100 done at v2.65.* With the stand-in Codex and a thread in Auto mode that also works in another folder, c3code gives Codex that folder as a writable root of its folder sandbox as the thread starts (thread/start's config) and asks for its skills there too, and a skill of it goes with "$"; a mode switched in place to read-only and back to Auto keeps it writable, and a thread with no other folders sends none. Adding or removing a folder restarts Codex with the next message, as it does Claude Code. On the desktop (t157) and in the unit tests.

## Round 47: a thread's other repositories, beyond the desktop (written during v2.65's checks, before its work)

Research on 4 December 2026. Claude Code 2.1.337 is on npm as `next` (`latest` is still 2.1.336, its changelog not yet
written); of what its binary takes and says, the one name 2.1.336 doesn't have is `ready_idle`, a system message for
its self-hosted runner, not for a host such as c3code. Codex is still 0.174.0 (0.176.0-alpha.9 is an alpha). Of Codex
0.174.0's notifications c3code doesn't read, `modelProvider/authRecoveryStarted`/`Completed` come from a model
provider's own sign-in (AWS SSO) that can't be had here, and `thread/status/changed` says what c3code reads already
from the turn's own events. So this round looks at what round 46 left: a thread's other repositories are the desktop's
alone. In c3code-server a thread has its folder and nothing beside it (its threads carry no such field; `/api/new` takes
a folder), so a person on the remote page or in c3 tui who works across a frontend and a backend can't give the agent
the second, though the engine has taken them since 100 (`AgentCmd.add_dirs`, Claude Code's `--add-dir`;
`TurnOpts.add_dirs`, Codex's writable roots and skills' folders) and the server builds both agents' command lines
through it. Considered, not in this round: the two above, and those still kept for later.

**101. A thread's other repositories, beyond the desktop (M).** A c3code-server thread keeps up to four other
repositories beside its folder, saved with it, as the desktop's do. They're attached and removed on the remote page
(beside the thread's folder) and in c3 tui's Ctrl+K ("Work in another repository too", "Remove one of this thread's
other repositories"), through one request whose answer is said in the thread as the desktop says it; only the thread's
owner, or one its sharing lets manage it, can change them, since they widen what the agent can write. Claude Code gets
them as `--add-dir` and Codex as its thread's writable roots and skills' folders, from the same engine code the desktop
uses; the other agents are told them in the first message. Changing them while Claude Code or Codex runs starts its
session again with the next message, resumed ("picks it up with your next message"). A folder that doesn't exist on the
server's computer, the thread's own, or one already there, isn't added, and why is said. The thread's listing says how
many there are. Server checks (the request, what each agent is started with, the first message to another agent, who may
change them), c3 tui's TUI check, and the unit tests. It ships whole at v2.66.

*101 done at v2.66.* A c3code-server thread keeps up to four other repositories, saved with it; they're attached and removed through `/api/thread/repos`, on the remote page (beside the thread's settings, each with Remove) and in c3 tui's Ctrl+K, and the thread says each change. Claude Code is started again, resumed, with `--add-dir`; Codex gets them as its thread's writable roots and its skills' folders; another agent is told them with its first message after they're set, once. The thread's own folder, one already there, one not on the server's computer, and a teammate whose sharing doesn't let them manage the thread are refused, with why; they're kept across a restart. The rules and words are work/extra_repos (portable). Server checks, c3 tui's TUI check and the unit tests.

## Round 48: Codex thinking on a local model (written during v2.66's checks, before its work)

Research on 4 December 2026. Neither agent has a release since round 47 (Claude Code 2.1.337 is still `next`, with no
changelog; Codex 0.174.0). Going on through Codex 0.174.0's notifications c3code doesn't read, `item/reasoning/
textDelta` was run here: Codex 0.174.0 against a stand-in Responses endpoint that reasons as gpt-oss does on Ollama or
LM Studio (c3code's local models, roadmap 30), giving its reasoning as text (`reasoning_text`) and no summary. Codex
streams it as `item/reasoning/textDelta` (`itemId`, `delta`, `contentIndex`), with `show_raw_agent_reasoning` on or
off, and the item ends with `summary: []` and the text in `content`. OpenAI's own models give a summary instead
(`item/reasoning/summaryTextDelta`), which c3code says as it comes (66, 73: "Thinking: <its heading>").

Today, on a local model, nothing says Codex is thinking while it does: the message box's title stays as it was until the
reasoning ends, and a local model can reason for a minute or more on a modest computer. When it ends, its reasoning
isn't shown either: c3code shows a reasoning item's summary, else an item `text` that 0.174.0 doesn't send (the text is
in `content`), so a local model's thinking is lost from the thread. Considered, not in this round:
`thread/status/changed`, `thread/readState/changed` and `remoteControl/status/changed` (seen in the same run: what
c3code knows already, or another front end's), and those still kept for later.

**102. Codex thinking on a local model, said as it thinks (S).** engine/turn takes `item/reasoning/textDelta` as it
takes a summary's text: "Thinking" in the message box's title while it comes, on the desktop, the remote page and in c3
tui, and gone when the reasoning or a reply comes. A reasoning text has no heading, so none is said; where a model gives
a summary too, the summary's heading is what's said. When the reasoning ends, its text is the thread's thought, as a
summary is on the desktop (providers/codex and providers/codex_rpc read `content` when there's no summary).
tests/fake_codex reasons as a local model does when asked ("think locally"); the unit tests, a server check and a
desktop test. It ships whole at v2.67.

*102 done at v2.67.* With the stand-in Codex reasoning as a local model does (its reasoning as text, `item/reasoning/textDelta`, no summary), the message box's title says "Thinking" while it comes, with no heading made up from it, and it goes once the reasoning is done; the reasoning's text (`content`) is the thread's thought on the desktop, as a summary is. Checked against Codex 0.174.0 itself, streaming a stand-in Responses endpoint's `reasoning_text`. On the desktop (t158), in c3code-server and so the remote page and c3 tui (server check), and in the unit tests.

## Round 49: the agent's reasoning, beyond the desktop (written during v2.66's checks, before its work)

Research on 4 December 2026, from round 48's work. On the desktop an agent's reasoning is kept in the thread and shown
when "Show reasoning" is on (Ctrl+Shift+R): Claude Code's thinking blocks, Codex's reasoning summaries (and, from 102, a
local model's reasoning text), an ACP agent's thoughts. c3code-server keeps none of it: its threads' entries have no
reasoning, so the remote page and c3 tui can't show it, though a person reviewing what an agent did from a phone or a
terminal wants to see why it did it as much as one at the desktop. In the engine, a Codex summary and an ACP agent's
thought reach the front end already (`thought`, which the server doesn't take); Claude Code's thinking blocks don't (the
desktop reads them from its own log of Claude Code's lines). Considered, not in this round: thinking that Claude Code
marks redacted (encrypted, nothing to show), and those still kept for later.

**103. The agent's reasoning, beyond the desktop (M).** engine/turn says Claude Code's thinking blocks as it says
Codex's summaries and ACP thoughts (providers/claude_stream reads an assistant message's `thinking` blocks), and
c3code-server keeps each as the thread's reasoning, saved with it. The thread's markdown has it only when asked
(`/api/thread?...&reasoning=1`), as a quote under "Thinking", as the desktop's export writes it. The remote page has
"Show reasoning", remembered in that browser, as the desktop's is on that computer; c3 tui has "Show reasoning" and
"Hide reasoning" in Ctrl+K. Hidden, nothing changes. Server checks (each agent's reasoning kept; shown only when asked;
the page's choice), c3 tui's TUI check and the unit tests. It ships whole at v2.68.

*103 done at v2.68.* engine/turn says Claude Code's thinking blocks (providers/claude_stream's CS_THOUGHT; a redacted or empty one, nothing) as it says Codex's summaries and ACP thoughts, and c3code-server keeps each as the thread's reasoning (`thought`), saved with it. `/api/thread?...&reasoning=1` has it in the markdown, a quote under "Thinking"; without it nothing changes, and hidden reasoning isn't one of the last 40 entries shown. The remote page's "Show reasoning" is remembered in that browser; c3 tui's Ctrl+K has "Show or hide the agent's reasoning". Server checks (Claude Code's, Codex's and an ACP agent's reasoning; the page's choice, kept across a reload), c3 tui's TUI check and the unit tests.

## Round 50: saved prompts, beyond the desktop (written during v2.67's checks, before its work)

Research on 4 December 2026, going on through what the desktop has and c3code-server doesn't. The desktop's "/" menu
offers your saved prompts first (features/saved_prompts: `prompts.md` in c3code's data folder, a "## name" line and the
prompt below it, a starter set written on first use: review, tests, explain, commit, plan), then the agent's own
commands and skills (48). A prompt picked goes in the message box with its placeholders filled for the thread
(`{{branch}}`, `{{folder}}`, `{{date}}`, `{{changes}}`, `{{last_error}}`, `{{clipboard}}`: core/placeholders, portable).
c3code-server has none of it: the remote page's "/" menu and c3 tui's Ctrl+K list only the agent's own commands
(`/api/commands`), so a person on a phone types out the same long prompts each time, which is where typing costs most.
Considered, not in this round: the desktop's other features the server lacks that need the desktop's own windows (a
preview server's pane, the terminal), CI checks and other people's pull requests (each a feature of its own), and those
still kept for later.

**104. Saved prompts, beyond the desktop (S).** work/saved_prompts (portable) reads `prompts.md` as the desktop does and
has the same starter set. c3code-server keeps its own `prompts.md` in its data folder, written with the starter set on
first use, the owner's to edit; `/api/commands` lists them first, each with its prompt and its placeholders filled for
that thread (`{{branch}}`, `{{folder}}`, `{{date}}`, `{{changes}}`, `{{last_error}}`; `{{clipboard}}` is the person's
own and stays as written). On the remote page a prompt picked after "/" puts its text in the message box; in c3 tui,
"The agent's own commands and skills" (Ctrl+K) lists them first, and one picked goes in the message box. A file changed
is read again. Server checks, c3 tui's TUI check and the unit tests. It ships whole at v2.69.

*104 done at v2.69.* c3code-server keeps `prompts.md` in its data folder (the desktop's starter set on first use; read again each time, so the owner's edits count at once); `/api/commands` lists its prompts first, each with `saved`, its first line and its text with `{{branch}}`, `{{folder}}`, `{{date}}`, `{{changes}}` and `{{last_error}}` filled for the thread (`{{clipboard}}` as written), and not with a Codex thread's skills to turn on and off (`all=1`). The remote page's "/" menu says each as "Your saved prompt" and puts its text in the message box; c3 tui lists them first in "The agent's own commands and skills", and one picked goes in the message box. work/saved_prompts (portable) reads the file as the desktop does. Server checks, c3 tui's TUI check and the unit tests.

## Round 51: CI checks, beyond the desktop (written during v2.68's checks, before its work)

Research on 4 December 2026, from round 50's list. On the desktop, "Check CI for this branch" asks GitHub through `gh`
(`gh pr checks --json name,state,bucket,link`), says the result in the thread ("CI: 1 failing (build), 1 passed, 0
pending"), and when a check failed offers "Ask the agent to fix the failing checks": what failed and the end of each
failed run's log (`gh run view <run> --log-failed`, its last 60 lines, at most two runs) go to the agent as a message
(features/ci_checks). c3code-server pushes and opens pull requests (its commit flow, through `gh`), but nothing there
asks how their checks went: a person who pushed from the remote page on a phone, or from c3 tui, has to open GitHub to
see whether CI passed, and to copy a failing log back to the agent by hand. Considered, not in this round: the desktop's
CI watch (it fixes, commits and pushes by itself up to three times, then offers to merge: an unattended loop that needs
the review gate's and the plain-language mode's checks on the server thought through first), other people's pull
requests, and those still kept for later.

**105. CI checks, beyond the desktop (M).** work/ci_checks (portable) reads `gh pr checks`'s answer into what's said
(the desktop's words) and which runs failed, and writes the message for the agent from their logs, as the desktop does.
c3code-server asks `gh` in the thread's folder, away from the main loop (`/api/ci` {id}), says the result in the thread,
and keeps the message for a failure; `/api/ci/fix` {id} sends it to the agent (or, while it works, says to send it when
the turn ends). Where `gh` isn't there or isn't signed in, or the branch has no pull request, `gh`'s own words are said.
The remote page has "Check CI" beside the thread's other actions and, after a failure, "Ask the agent to fix the failing
checks"; c3 tui has both in Ctrl+K. Sending, as each needs the thread's control (`share`'s send). Server checks
(passing, failing with the logs to the agent, no `gh`), c3 tui's TUI check and the unit tests. It ships whole at v2.70.

*105 done at v2.70.* `/api/ci` asks `gh pr checks` in the thread's folder away from the main loop and says the result in the thread in the desktop's words (all passing; failing, with their names; still running; or gh's own words, and "gh isn't installed or isn't signed in" when it says nothing); a failure's message (what failed, the end of each failed run's log, at most two) is kept, and `/api/ci/fix` sends it to the agent (not while a turn runs; "check CI first" when there's none). The remote page has "Check CI" and, after a failure, "Ask the agent to fix the failing checks"; c3 tui has both in Ctrl+K; a teammate who may only watch can't ask. work/ci_checks (portable) reads gh's answer and writes the message. Server checks, c3 tui's TUI check and the unit tests.

## Round 52: what Auto mode couldn't check (written during v2.70's checks, before its work)

Research on 5 December 2026. Claude Code 2.1.337 is `latest` now, with its changelog: of its 120 entries, one changes
what a host such as c3code is told: "`claude -p` and SDK runs ... exit with an error when auto mode can't check an
action; can be opted out" (`CLAUDE_CODE_DISABLE_UNCHECKED_ACTIONS_ERROR`). Its build says how: a `result`'s
`permission_denials` (each `tool_name`, `tool_use_id`, `tool_input`) now carry `auto_mode_unchecked` when Auto mode
refused a call without its safety check ("It was not judged unsafe"): `no_check_in_session` (the check doesn't run for
this session) or `no_verdict` (it gave no verdict on this call, as in an outage); and such a result is `is_error: true`
though it carries the final reply, its `errors` ending "Auto mode could not check some actions Claude tried, so they did
not run: Bash (2 calls). To run them, try again or use another permission mode. [auto_mode_unchecked]". (Whether a host
reading `stream-json` gets the error or only the field depends on how it's started; the field is there either way.)
Today c3code reads neither: such a turn is said as "The turn failed:" with Claude Code's words and its tag, and its
status as stopped, though it finished and replied; or, where the result isn't marked, the steps that didn't run go
unsaid. Considered, not in this round: the changelog's other entries (Claude Code's own terminal, VS Code, plugins,
cloud and self-hosted sessions, or fixes with nothing for a host to do), and those still kept for later.

**106. What Auto mode couldn't check (S).** work/agent_say reads a result's `permission_denials` that carry
`auto_mode_unchecked` and says them once, in plain words, at the turn's end: "Auto mode couldn't check some of Claude
Code's steps, so they didn't run: Bash (2 calls). They weren't judged unsafe." and what to do: for
`no_check_in_session`, "Auto mode's check doesn't run in this session: to run them, switch this thread to another
mode."; for `no_verdict`, "Its check gave no verdict (an outage, say): try again, or switch this thread to another
mode.". A result that is an error only for that isn't said as a failed turn, and the turn ends as done. Denials without
it are as before (43). engine/turn says it, so the desktop, c3code-server, the remote page and c3 tui at once.
tests/fake_claude answers as 2.1.337 does when asked ("run the tests, unchecked"); the unit tests, a server check and a desktop test.
It ships whole at v2.71.

*106 done at v2.71.* With the stand-in Claude Code answering as 2.1.337 does (a `result` that's an error only for `permission_denials` with `auto_mode_unchecked`), work/agent_say's `as_unchecked` says which steps didn't run (each tool once, with how many calls), that they weren't judged unsafe, and what to do for `no_check_in_session` or `no_verdict`; the turn is done, not failed, and Claude Code's tag isn't shown. engine/turn says it as a notice (c3code-server, so the remote page and c3 tui); the desktop draws it with the result (ui/render) and offers no Retry. Denials without it are as before. On the desktop (t159, read through the conversation's text: tests/acc_probe reads it now), in c3code-server (server check) and in the unit tests.

## Round 53: other people's pull requests, beyond the desktop (written during v2.71's checks, before its work)

Research on 5 December 2026, from round 50's list, after CI checks (105). The desktop's "Review pull requests"
(features/ pull_requests) lists a repository's open pull requests through `gh` (`gh pr list --json
number,title,author,headRefName, isDraft,reviewDecision,url`), shows one's description and review comments (`gh pr view
N --json ...,comments,reviews`, and the comments on lines through `gh api repos/{owner}/{repo}/pulls/N/comments`) and
its diff, and starts a thread on its branch, in a worktree of its own (`gh pr checkout N --force` there): to check it
out, to have the agent review it (read-only, with the desktop's review request), or to have it address the review
comments (each one, numbered, in the message). c3code-server has worktree threads already (6c-2), and the team that
shares it is who reviews each other's pull requests, from the remote page or c3 tui as much as at a desktop; none of it
is there. Considered, not in this round: the pull request's diff on the page (the review thread shows what the agent
reads; the page has the review panel for a thread's own changes), merging (the desktop doesn't either, but from its CI
watch), and those still kept for later.

**107. Other people's pull requests, beyond the desktop (M).** work/pull_reqs (portable) reads `gh`'s list and a pull
request's view and line comments into rows and the review comments as numbered tasks, and writes the review and address
requests in the desktop's words. c3code-server asks `gh` away from the main loop: `/api/prs?id=` (the thread's
repository's open pull requests; asked again after a minute) and `/api/prs/view?id=&number=` (its description and review
comments), each answering `asking` until `gh` has; `POST /api/prs/thread` {id, number, kind: checkout, review or
address} starts a worktree thread on the pull request's branch (its title "PR #N review: ...", read-only for a review),
checks it out there and, once that's done, sends the request; what `gh` says when it can't is said. The remote page has
"Pull requests" beside "Check CI": the list, a pull request's description and review comments, and the three; c3 tui has
"Pull requests…" in Ctrl+K: the list, then the three. Server checks (with a stand-in gh), c3 tui's TUI check and the
unit tests. It ships whole at v2.72.

*107 done at v2.72.* With a stand-in gh: `/api/prs` lists the open pull requests (number, title, author, branch, draft, the review in words; gh's words when it can't), `/api/prs/view` one's description and its review comments numbered as the desktop numbers them (reviews, comments, comments on lines), each answering `asking` until gh has; `POST /api/prs/thread` starts a worktree thread on its branch ("PR #12 review: ...", read-only for a review), checks it out there and sends the desktop's request; one not in the list, an unknown kind or nothing to address is refused with why. The remote page's "Pull requests" and c3 tui's "Pull requests…" do the same. work/pull_reqs (portable). Server checks, c3 tui's TUI check and the unit tests.

## Round 54: a thread's spending limit, beyond the desktop (written during v2.72's checks, before its work)

Research on 5 December 2026. Neither agent has a release since round 52 (Claude Code 2.1.337, Codex 0.174.0). Going on
through what the desktop has and c3code-server doesn't: the desktop's spending limit per thread (features/
thread_budget, core/session.c): set in Ctrl+K in dollars, a warning in the thread at 80% ("This thread has used 80% of
its spending limit ($8.00 of $10.00)."), at the limit the turn stops and the thread says so, and a message sent after it
is refused ("Not sent: this thread has reached its spending limit ...") until the limit is raised. c3code-server keeps
each thread's cost (Claude Code's, from each turn's result) and shows it, but nothing limits it, though a shared server
is where several people spend on one account: a teammate with control of a thread, or a goal or loop left to run on it,
can spend without bound. Considered, not in this round: a limit for the whole server (the owner's plan already bounds
it), Codex's spending (it says no cost in dollars; its own goal has a token budget, 77), and those still kept for later.

**108. A thread's spending limit, beyond the desktop (S).** work/thread_budget (portable) keeps the rules and the
desktop's words: the warning once at 80%, the limit reached once, a message refused while it's reached, and what's said
when it's set. c3code-server keeps a limit per thread, saved with it; `POST /api/thread/budget` {id, budget} sets it (0:
none; only who may manage the thread), the thread's cost is checked after each turn, and a message sent at the limit is
refused with the desktop's words (409); raising it lets it go on. The remote page has "Spending limit" beside the
thread's other settings, with what's spent; c3 tui has "Limit this thread's spending…" in Ctrl+K. Server checks, c3
tui's TUI check and the unit tests. It ships whole at v2.73.

*108 done at v2.73.* c3code-server keeps a spending limit per thread, saved with it; `POST /api/thread/budget` sets it (only who may manage the thread) and the thread says it with what's spent; after each turn its cost is checked: the warning at 80% and the limit reached are each said once, and a message sent at the limit is refused with the desktop's words (409) until it's raised. The thread's JSON says what's spent and the limit. The remote page's "Spending limit" and c3 tui's "Limit this thread's spending…" set it. work/thread_budget (portable). Server checks, c3 tui's TUI check and the unit tests.

## Round 55: "Ask the agent to fix this", beyond the desktop (written after v2.73, before its work)

Research on 5 December 2026. Neither agent has a release since round 52. Going on through what the desktop has and
c3code-server doesn't: on the desktop, an error in the conversation (a step that failed, a command that exited with an
error) has "Ask the agent to fix this" (features/fix_this): the error quoted, "This error came up: ... Please find the
cause and fix it.", sent as your next message. On the remote page and in c3 tui a failed step is shown, but handing it
back means copying it out of the conversation and typing the rest, which is where a phone or a terminal costs most.
Considered, not in this round: the desktop's "Resend with another model" (the server switches a thread's model in place
already, 55b), "What happened while I was away" (the page's list says which threads need you, and each thread's
conversation is there), background processes and visual checks (the desktop's own windows and a headless browser), and
those still kept for later.

**109. Ask the agent to fix this, beyond the desktop (S).** work/agent_say writes the request in the desktop's words
(`as_fix_request`). c3code-server keeps the thread's last failed step (the agent's own tool errors) until the next
message, and says it in the thread's JSON (`fix_offer`); `POST /api/fix` {id} sends the request with that step's error
(not while a turn runs; "nothing failed" when there's none). The remote page has "Ask the agent to fix this" beside the
thread's other actions when there's one; c3 tui has "Ask the agent to fix the last error" in Ctrl+K. Server checks, c3
tui's TUI check and the unit tests. It ships whole at v2.74.

*109 done at v2.74.* c3code-server keeps the thread's last failed step (the agent's tool errors) until your next message and says it in the thread's JSON (`fix_offer`); `POST /api/fix` sends work/agent_say's `as_fix_request` ("This error came up: ... Please find the cause and fix it.", the desktop's words) as your next message, refused with why when nothing failed or a turn runs. The remote page's "Ask the agent to fix this" (named by its error) and c3 tui's "Ask the agent to fix the last error" send it. Server checks, c3 tui's TUI check and the unit tests.

## Round 56: cost and cache, beyond the desktop (written after v2.74, before its work)

Research on 5 December 2026. Neither agent has a release since round 52. Going on through what the desktop has and
c3code-server doesn't, after the spending limit (108): the desktop's "Cost and cache for this thread" (features/
insights) lists every turn's tokens (input, read from the cache, written to it, output), its cost and its model, how
much of the input came from the cache, the turns that cost more than twice the usual and the usual causes, and when the
cache or a full context is making turns dearer (work/insights_calc does the arithmetic). c3code-server records one line
per turn (`<uid>.turns.jsonl`, for its spending history) with the cost and no tokens: Claude Code's result says them
(`usage`: `input_tokens`, `cache_read_input_tokens`, `cache_creation_input_tokens`, `output_tokens`) and Codex's
`thread/tokenUsage/updated` says them as totals (`inputTokens`, `cachedInputTokens`, `cacheWriteInputTokens`,
`outputTokens`), but neither reaches the server's record. A person with a spending limit on the page or in c3 tui sees
what a thread spent and not why. Considered, not in this round: a project's daily budget (the desktop's project
settings, which the server doesn't have), and those still kept for later.

**110. Cost and cache, beyond the desktop (M).** engine/turn keeps each turn's tokens: Claude Code's from its result,
Codex's as the difference of its totals across the turn. c3code-server records them with the cost and the model in its
per-turn line (in the desktop's record's names: `in`, `cached`, `cache_write`, `out`, `model`), and `/api/insights?id=`
answers the report, written by work/insights_calc (portable) as the desktop writes it: the totals and the share read
from the cache, a row per turn, the dear turns marked and why, and the cache and context advice. The remote page has
"Cost and cache" beside the thread's other questions; c3 tui has "Cost and cache for this thread" in Ctrl+K, in its
document view. Server checks, c3 tui's TUI check and the unit tests. It ships whole at v2.75.

*110 done at v2.75.* engine/turn keeps each turn's tokens (Claude Code's result's `usage`, its cache writes too; Codex's `thread/tokenUsage/updated` `last`, summed over the turn, its own thread's alone); c3code-server records them with the cost and the model in `<uid>.turns.jsonl` (`in`, `cached`, `cache_write`, `out`, `model`); `/api/insights` answers work/insights_calc's `usage_report`, the desktop's report (totals and the share from the cache, a row a turn, the dear turns marked and why, the cache and context advice). The remote page's "Cost and cache" shows it (its Markdown now draws tables) and c3 tui's "Cost and cache for this thread" in its document view. Server checks, c3 tui's TUI check and the unit tests.

## Round 57: what to do next, beyond the desktop (written during v2.75's checks, before its work)

Research on 5 December 2026. Neither agent has a release since round 52 (Claude Code 2.1.337, Codex 0.174.0). Going on
through what the desktop has and c3code-server doesn't: after a turn the desktop suggests what to do next from what it
already knows, with no model call (features/next_steps): the failing CI checks, changes no command in the turn tested
("Run the tests (npm test)"), a risky change (the risk rules' reason), a worktree ready to commit and open a pull
request, the spec's next item. The best one is a chip ("Next: ...  (+2)"); clicking it lists them all. On the remote
page and in c3 tui each of these is there, but finding which one is due means asking for each, which on a phone is
where it costs most. Considered, not in this round: the desktop's open review comments (its review notes, which the
server doesn't have; a teammate's comment is passed on already, 3f), "Resend with another model" and "What happened
while I was away" (round 55's reasons), and those still kept for later.

**111. What to do next, beyond the desktop (M).** work/next_steps (portable) keeps the rules and the desktop's words:
which steps are due from what's known, best first, the chip's words, whether a turn's commands ran the tests, the likely
test command from the project's files, and the message that asks for the tests. c3code-server works them out after
each turn, away from its main loop (git's status, the risk rules on what changed, the spec, the last CI check, the
turn's commands), and says them in the thread's JSON (`next`) until your next message; `POST /api/next` {id, kind} does
one: the failing checks to the agent, the tests, the commit and pull request asked of the agent, the spec's next item.
The remote page shows the chip under the conversation and lists them all from it (a risky change opens the review);
c3 tui has "What to do next…" in Ctrl+K, the best first. Server checks, c3 tui's TUI check
and the unit tests. It ships whole at v2.76.

*111 done at v2.76.* After each turn c3code-server works out what to do next, away from its main loop (git's status, the risk rules on what changed, the spec, the last CI check, the turn's commands), with work/next_steps's rules and the desktop's words, and says it in the thread's JSON (`next`, `next_chip`) until your next message; `POST /api/next` {id, kind} hands the failing checks to the agent, asks for the tests, the commit and pull request or the spec's next item (a risky change is yours to review: said). The remote page's chip lists them all and a risky change opens the review; c3 tui's "What to do next…" in Ctrl+K. Unit tests, server checks, c3 tui's TUI check and the desktop suite.

## Round 58: sharpen what you typed, beyond the desktop (written during v2.76's checks, before its work)

Research on 5 December 2026. Neither agent has a release since round 52 (Claude Code 2.1.337 is still the latest; Codex
0.174.0, with 0.176.0 in alpha only). Going on through what the desktop has and c3code-server doesn't: the desktop's
prompt sharpener (features/sharpener, Ctrl+Shift+S) has a helper, read-only on the quick model, rewrite a rough request
as a clear brief (one line of goal, acceptance criteria, the likely files it checked exist, at most three open
questions), back in the message box for you to check, and "Restore my original prompt" undoes it. c3code-server already
has the same helper for the plain-language mode's tightening (26b, `/api/plain/tighten`), and c3 tui uses it; the
remote page has neither, and a request typed on a phone is where a rough one is likeliest. Considered, not in this
round: the desktop's suggested project notes (a helper proposing AGENTS.md rules after real work: the server has no
settings for it yet), saving a thread as a recipe (the server's saved prompts are the owner's file, edited there),
bookmarks (the desktop's own transcript), and those still kept for later.

**112. Sharpen what you typed, beyond the desktop (M).** work/sharpen_brief (portable) keeps the desktop's request to the
helper, and the desktop uses it from there. c3code-server's helper that tightens takes a kind: `POST /api/sharpen`
{id, text} has it write the brief (the same helper, one at a time a thread), `GET /api/sharpen?id=` answers its state and
the brief, and the plain-language tightening goes on as it is. The remote page has a button beside Send for "Sharpen:
a clear brief" and "Tighten to plain language"; what comes back goes into the message box, and "Restore my original"
puts your words back. c3 tui has "Sharpen this prompt" and "Restore my original prompt" in Ctrl+K. Server checks, c3
tui's TUI check and the unit tests. It ships whole at v2.77.

*112 done at v2.77.* work/sharpen_brief (portable) keeps the desktop's request to the helper, and the desktop's sharpener asks it from there; a reply fenced as a whole comes back without its fence. c3code-server's helper that tightens takes a kind: `POST /api/sharpen` {id, text} has it write the brief, `GET /api/sharpen?id=` answers its state and the brief, apart from the plain-language tightening's. The remote page's ✎ beside Send offers "Sharpen: a clear brief" and "Tighten to plain language"; what comes back goes into the message box, and "Restore my original" puts your words back. c3 tui has "Sharpen this prompt: a clear brief" and "Restore my original prompt" in Ctrl+K. Unit tests, server checks, c3 tui's TUI check and the desktop suite.

## Round 59: a project's test command, beyond the desktop (written during v2.76's checks, before its work)

Research on 5 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: on the desktop a project has a test command (features/test_command,
starting from a guess from the project's files), and after a turn that changed files it runs in the background where
the repository has no definition of done (.c3code/done.json), the thread saying "Tests passed (npm test, 4.2s)" or
"Tests failed (...)" with the last lines, which "Ask the agent to fix this" picks up (work/project_tests). c3code-server
runs a repository's definition of done after a turn (4) and nothing where there is none: a project worked on from the
page or c3 tui has no proof of testing unless its repository carries done.json, and "What to do next" (111) can only
guess the command. Considered, not in this round: the desktop's suggested project notes, saving a thread as a recipe
and bookmarks (round 58's reasons), and those still kept for later.

**113. A project's test command, beyond the desktop (S-M).** work/done_checks (portable) gains the desktop's single check
from a test command and its words ("Tests passed (cmd, 4.2s)", "Tests failed (cmd, exit n, 4.2s):" and the last lines),
and the desktop uses them from there. c3code-server keeps a test command per repository (the owner's, in
<data>/tests.json: by the repository's top folder), `GET /api/tests?id=` answers it (or the guess, said as one) and
`POST /api/tests` {id, command} sets it ("" none); after a turn that changed files, with no done.json, it runs as the
definition of done does, away from the main loop, and the thread says the result as the desktop does; "What to do next"
asks for that command. The remote page has "Test command" beside the thread's other settings; c3 tui has "Set the test
command…" in Ctrl+K. Server checks, c3 tui's TUI check and the unit tests. It ships whole at v2.78.

*113 done at v2.78.* work/done_checks gains the desktop's single check from a test command and its words (`done_from_command`, `done_command_words`), and the desktop uses them from there. c3code-server keeps a test command per repository (<data>/tests.json, by its top folder); `GET /api/tests?id=` answers it and the guess, `POST /api/tests` {id, command} sets it ("" none), said in the thread. After a turn that changed files, with no done.json, it runs away from the main loop and the thread says "Tests passed (cmd, 4.2s)" or "Tests failed (cmd, exit n, 4.2s):" with the last lines, which "Ask the agent to fix this" offers; "What to do next" asks for that command. The remote page's "Test command" beside the spending limit; c3 tui's "Set the test command…" in Ctrl+K. Unit tests, server checks, c3 tui's TUI check and the desktop suite.

## Round 60: scheduled automations, beyond the desktop (written during v2.77's checks, before its work)

Research on 5 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's scheduled automations (features/automations): an
automations.md of "## name" sections (folder, agent, schedule, recipe, enabled, then the prompt; work/automations_core
parses it and decides what's due: "daily 09:00", "weekdays 09:00", "every 2h", "hourly"), each run a new thread with
the prompt and a line asking for exactly NOTHING_TO_REPORT when there's nothing worth a look; a quiet result archives
itself, the rest are unread and said as needing you. They run only while the desktop is open: c3code-server, the
machine that stays on, is where a schedule belongs, and it has none. Considered, not in this round: the desktop's
Linear issues (a key sealed by Windows; the server has no secrets store of its own yet), suggested project notes,
saving a thread as a recipe and bookmarks (round 58's reasons), and those still kept for later.

**114. Scheduled automations, beyond the desktop (M).** work/automations_core (portable) gains the desktop's message to
the agent and its reading of a quiet reply (the last line exactly NOTHING_TO_REPORT), and the desktop uses them from
there. c3code-server reads its own <data>/automations.md (the desktop's format, so one can be copied over; the owner
edits it there, as prompts.md), checks each minute what's due (the last runs in <data>/automations.json; one first seen
waits for its next slot), and runs one as a new thread in its folder with its agent ("recipe" names one of the server's
saved prompts); a quiet result is set aside (said, and out of the list of threads), the rest need you, as a thread
waiting on you does. `GET /api/automations` lists them (schedule, enabled, last run and how it went, next run, what's
wrong with one that doesn't parse), `POST /api/automations/run` {name} runs one now, `POST /api/automations/enable`
{name, on} turns one off or on (in the file). The remote page has "Automations" beside the thread list's other views;
c3 tui has "Automations" in Ctrl+K: listed, one run now, one turned off or on. Server checks, c3 tui's TUI check and
the unit tests. It ships whole at v2.79.

*114 done at v2.79.* work/automations_core gains the desktop's message to the agent and its reading of a quiet reply (`automations_message`, `automations_quiet`), when a schedule next runs (`sched_next_run`) and one turned off or on in the file (`automations_set_enabled`); the desktop uses the first two from there. c3code-server reads its own <data>/automations.md (starting as the desktop's starter file), checks twice a minute what's due (the last runs in <data>/automations.json, read again each time), and runs one as a new thread in its folder with its agent ("recipe": one of the server's saved prompts; placeholders filled); a quiet result is said and set aside, out of the list of threads; the rest need you (`auto_look`) until opened. `GET /api/automations`, `POST /api/automations/run` {name}, `POST /api/automations/enable` {name, on}: the owner's. The remote page's "Automations" view; c3 tui's "Automations" in Ctrl+K. Unit tests, server checks, c3 tui's TUI check and the desktop suite.

## Round 61: phone notifications, beyond the desktop (written during v2.78's checks, before its work)

Research on 5 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop sends a push to your phone when a thread needs you,
finishes or fails (features/phone_notify): through ntfy (a topic's address) or a Telegram bot (its token sealed for
your Windows account), the requests built by work/push_req, sent away from the window, and by default only while c3code
isn't in front. c3code-server has none: the remote page's bell sounds only while the page is open. Since 114 the
server runs automations with nobody watching, and their results, like a thread waiting for an approval, matter most
when nobody has the page open. Considered, not in this round: the desktop's Linear issues (a key the server would keep
in the clear, as Telegram's would be: see below), suggested project notes, saving a thread as a recipe and bookmarks
(round 58's reasons), and those still kept for later.

**115. Phone notifications, beyond the desktop (M).** work/push_req (portable) gains the desktop's words for each push
("<agent> needs you: ...", "<agent> finished its turn.", "<agent>'s turn failed.", the title "c3code: <thread>"), and
the desktop uses them from there. c3code-server keeps the owner's settings in <data>/notify.json (written for the owner
alone, 0600: Telegram's token is kept there in the clear, said where it's set): ntfy's topic or Telegram's bot and chat,
and which of needs you, finished, failed and an automation's result. It sends away from the main loop when a thread
starts waiting for you, when a turn ends or fails, and when an automation has something to say (114); a quiet one sends
nothing. `GET /api/notify` (the token never sent back, only whether there is one), `POST /api/notify` sets them,
`POST /api/notify/test` sends one now and says how it went. The remote page has "Phone notifications" beside its bell;
c3 tui has "Phone notifications…" in Ctrl+K. Server checks (a stand-in ntfy and Telegram), c3 tui's TUI check and the
unit tests. It ships whole at v2.80.

*115 done at v2.80.* work/push_req gains the desktop's words for each push (`push_words_title`, `push_words_needs`, `push_words_turn`, the tags), and the desktop uses them from there. c3code-server keeps the owner's settings in <data>/notify.json (written 0600 from the start; Telegram's token there in the clear, never sent back: `telegram_token_set`), and sends away from the main loop when a thread starts waiting for you ("needs your approval", "has a question for you"), when a turn ends (failed: it ended on an error) and when an automation has something to say (a quiet one sends nothing). `GET /api/notify`, `POST /api/notify`, `POST /api/notify/test` (how it went in `test`): the owner's. The remote page's 📱 view; c3 tui's "Phone notifications…" in Ctrl+K (the token typed masked). Unit tests, server checks (a stand-in ntfy and Telegram), c3 tui's TUI check and the desktop suite.

## Round 62: Linear, beyond the desktop (written during v2.79's checks, before its work)

Research on 5 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's Linear (features/linear, its API in work/linear_api,
portable): connected with a personal API key (sealed by Windows), your open issues or a team's listed, a thread
started from one (the issue, its description and comments as the task; the issue moved to In Progress), the pull
request attached and the issue In Review after a push from c3code's own commit dialog, Done with a summary when the
board's card is done. Round 60 kept it for later because the server had nowhere to keep a key; round 61 settled that
(the owner's file, 0600, in the clear, said where it's set, never sent back). A task picked on a phone from Linear's
list and started on the server is the remote page's best case. Considered, not in this round: the board's import and
Done with a summary (the server's board is its own, 9b; next, if wanted), quiet hours for the server's pushes (the
desktop's digest), suggested project notes, saving a thread as a recipe and bookmarks (round 58's reasons), and those
still kept for later.

**116. Linear, beyond the desktop (M).** c3code-server keeps the owner's personal key in <data>/linear.json (0600, as
notify.json): `POST /api/linear` {key} checks it with Linear (who it is) and keeps it, "" forgets it; `GET /api/linear`
says whether it's connected and as whom. `GET /api/linear/issues` lists your open issues ({team} a team's), as the
desktop lists them; `POST /api/linear/start` {issue, folder, agent} starts a thread there with the issue as its task (the
desktop's words, work/linear_api's), moves the issue to In Progress and remembers it on the thread; when that thread's
pull request is opened from c3code-server (`/api/commit` "pr"), the pull request is attached to the issue and the issue
moved to In Review, said in the thread. The remote page has "Linear" beside Automations: connect, the issues, one
started in a folder; c3 tui has "Linear issues…" in Ctrl+K, started in the current thread's folder. Server checks (the
stand-in Linear, tests/fake_linear.py), c3 tui's TUI check and the unit tests. It ships whole at v2.81.

*116 done at v2.81.* c3code-server keeps the owner's Linear key in <data>/linear.json (0600, written through the same private write as notify.json; never sent back), checked with Linear first (`linear_viewer`, on a worker: `checking`, then connected as whom or why not). `GET /api/linear/issues` (asked again after a minute, or `refresh=1`), `POST /api/linear/start` {issue, folder, agent}: the thread at once, the issue read on a worker (`linear_task_text`: its description and comments), sent as its task, moved to In Progress, said; the thread keeps `linear`. A pull request opened from `/api/commit` "pr" on it is attached and the issue moved to In Review, said. The remote page's "Linear" view; c3 tui's "Linear issues…" in Ctrl+K (the key typed masked; an issue starts in the current thread's folder). Server checks (tests/fake_linear.py), c3 tui's TUI check and the desktop suite.

## Round 63: quiet hours for the server's pushes (written during v2.80's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on from round
61: the desktop's phone notifications have quiet hours ("22:00-08:00", work/focus's `quiet_hours_now`): what happens in
them is held, and when they end one push says it ("While you were away: 2 finished, 1 failed, 1 needs you"); a thread
that needs you still comes through unless you say otherwise. c3code-server's pushes (115) have none, and since 114 it
runs automations at night: a schedule's results arrive at 3 in the morning. Considered, not in this round: Linear's
board import and Done with a summary (round 62's reasons), suggested project notes, saving a thread as a recipe and
bookmarks (round 58's reasons), and those still kept for later.

**117. Quiet hours, beyond the desktop (S).** work/push_req (portable) gains the desktop's digest words ("While you were
away: ..."), and the desktop uses them from there. c3code-server's notify.json gains `quiet` (a range, checked with
work/focus's rules; "" none) and `quiet_urgent` (a thread that needs you still sent: on by default); in quiet hours a
push is counted instead of sent, and within 15 seconds of their end one digest goes, if anything was held. `POST
/api/notify` takes them, said back as set or why not. The remote page's 📱 view and c3 tui's "Phone notifications…" set
them. Server checks (quiet hours that cover now, then none: the digest), c3 tui's TUI check and the unit tests. It
ships whole at v2.82.

*117 done at v2.82.* work/push_req gains the desktop's digest words (`push_words_digest`, `PUSH_TAG_DIGEST`), and the desktop uses them from there. c3code-server's notify.json gains `quiet` (checked with work/focus's `quiet_hours_valid`) and `quiet_urgent` (on by default); in quiet hours a push is counted instead of sent (a thread that needs you still sent unless that's off), and within 15 seconds of their end one digest goes ("c3code: a digest"). `GET /api/notify` says `quiet_now` and how many are `held`. The remote page's 📱 view and c3 tui's "Phone notifications…" set them. Fixed with it, found by its checks: the server's sockets were inherited by the processes it starts (platform/posix: close-on-exec now), so an agent still finishing kept the port and a restarted server couldn't listen; it also says who stopped it ("stopped (SIGTERM from process n)"), and its checks say how their servers stopped when one fails. Unit tests, server checks, c3 tui's TUI check and the desktop suite.

## Round 64: project notes, beyond the desktop (written during v2.81's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's suggested project notes (features/notes_suggest): a hidden
read-only helper reads a thread's last exchange and the repository's AGENTS.md and proposes at most three new, durable
rules (one JSON object a line, or NONE); one chosen goes, edited if you like, under "## Notes" in the project's main
context file ("Remember this", features/project_context: AGENTS.md, or CLAUDE.md where that is the one there). On the
server a lesson learned in a thread worked from a phone stays in that thread. Round 58 kept it for later because the
server had no settings for the desktop's "after real work" offer; asked for, as the desktop's command is, it needs none.
Considered, not in this round: suggesting them on their own after real work (the desktop's setting; next, if wanted),
Linear's board import and Done with a summary (round 62's reasons), saving a thread as a recipe and bookmarks (round 58's
reasons), and those still kept for later.

**118. Project notes, beyond the desktop (M).** work/project_notes (portable) keeps the desktop's request to the helper,
its reading of the answer (the rules, or none) and the "## Notes" addition to a context file, and the desktop uses them
from there. c3code-server's helper (the one that sharpens and tightens, 112) takes a third kind: `POST /api/notes` {id}
asks it about the thread's last exchange (refused, said why, with no finished reply yet), `GET /api/notes?id=` answers
its state and the rules; `POST /api/notes/keep` {id, rule} adds one (edited, if you like: one line) to the project's
main context file at the repository's top, said in the thread. The remote page has "Project notes" beside the thread's
other questions: the rules, each with Keep (editable first); c3 tui has "Suggest project notes from this thread" in
Ctrl+K: the rules, one chosen kept. Server checks, c3 tui's TUI check and the unit tests. It ships whole at v2.83.

*118 done at v2.83.* work/project_notes (portable) keeps the desktop's request to the helper (`notes_prompt`), its reading of the answer (`notes_parse`: at most three, one line each), the "## Notes" addition (`notes_add`) and which file holds the context (`notes_claude_main`); the desktop's notes_suggest and "Remember this" use them from there. c3code-server's helper takes a third kind: `POST /api/notes` {id} (refused while it works, or with no finished reply yet), `GET /api/notes?id=` (the state and the rules), `POST /api/notes/keep` {id, rule} (one line, its leading dash taken off) into AGENTS.md at the repository's top, or CLAUDE.md where that's the one there, said in the thread. The remote page's "Project notes" (each rule editable, then Keep); c3 tui's "Suggest project notes from this thread" in Ctrl+K (a rule chosen opens in a box to edit, then kept). Unit tests, server checks, c3 tui's TUI check and the desktop suite. Found by the desktop suite and fixed before it shipped: tests/fake_claude's answer for the server's notes check (118's) took the place of the desktop suite's own (t20_notes, FAKE_REPLY_FILE); a reply file that holds rules answers first now, in the staged v2.84 to v2.86 trees too.

## Round 65: Linear's board, beyond the desktop (written during v2.82's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on from round
62: the desktop's board takes Linear's issues too (features/linear): "Import Linear issues to the board…" adds yours,
or a team's, as backlog cards (the issue as its task, each once: one already a card or a thread is left), a card
started is a thread on its issue (In Progress), and a card moved to Done marks the issue Done with a comment ("Done in
c3code on branch ...", and what the last answer said). c3code-server has the board (9b) and, since 116, Linear; the
two don't meet: a card from Linear would be typed in by hand, and Done on the board isn't Done in Linear. Considered,
not in this round: the desktop's GitHub issues to Linear and back (its own round, if wanted), suggesting project notes
on their own after real work (round 64's reasons), saving a thread as a recipe and bookmarks (round 58's reasons), and
those still kept for later.

**119. Linear's board, beyond the desktop (S-M).** c3code-server's `POST /api/linear/import` {folder, team} adds the
issues as backlog cards in that folder (work/linear_api's task text, the card keeping `linear` and `url`; one already a
card, or a thread's, is left: `backlog_has_linear`), said with how many; a card started from the board makes a thread
that keeps its issue and moves it to In Progress (as 116's start); a thread's card moved to Done moves its issue to
Done with the desktop's comment. The remote page's Linear view has "Import into the board"; c3 tui has "Import Linear
issues to the board…" in Ctrl+K. Server checks (the stand-in Linear), c3 tui's TUI check. It ships whole at v2.84.

*119 done at v2.84.* work/linear_api gains the desktop's Done comment (`linear_done_comment`), and the desktop uses it from there. c3code-server's `POST /api/linear/import` {folder, team} reads the issues on a worker and adds each once as a backlog card in that folder (`linear_task_text`; the card keeps `linear` and `url`; one already a card or a thread's left), said in `GET /api/linear`'s `imported`. A card from Linear started from the board keeps its issue on the thread and moves it to In Progress; a thread's card moved to Done moves its issue to Done with the comment. The remote page's "Import into the board" in its Linear view; c3 tui's "Import Linear issues to the board…" in Ctrl+K (cards in the current thread's folder). Server checks (tests/fake_linear.py), c3 tui's TUI check and the desktop suite.

## Round 66: a thread saved as a prompt, beyond the desktop (written during v2.84's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's "Save this thread as a recipe…" (features/thread_recipe)
turns a finished conversation into a template: its name asked (one not taken), the messages you sent in it as numbered
steps (eight at most, one line each) under {{task}}, "Work through it the way an earlier thread did ("...")". The
server's saved prompts (104) are its recipes: <data>/prompts.md, offered after "/" with their placeholders filled.
Round 58 kept this for later because prompts.md is the owner's file, edited there; adding one to it, as the desktop adds
to recipes.md, leaves the rest of it as it is. Considered, not in this round: the recipe's agent, model, mode and
worktree (the server's saved prompts have no settings: the thread you use one in has its own), bookmarks (the
desktop's own transcript), GitHub issues to Linear and back, project notes suggested on their own (round 64's reasons),
and those still kept for later.

**120. A thread saved as a prompt, beyond the desktop (S).** work/saved_prompts (portable) gains the desktop's steps
(`sp_steps_body`: {{task}}, the line naming the earlier thread, your messages numbered) and a name not taken
(`sp_unique_name`), and the desktop's recipes use the first from there. c3code-server's `POST /api/prompts/save`
{id, name} adds the thread as a prompt at the end of prompts.md (the starter set written first if there's none), said in
the thread; refused with no messages of yours. The remote page has "Save as a prompt…" beside the thread's other
questions; c3 tui has "Save this thread as a prompt…" in Ctrl+K. Server checks, c3 tui's TUI check and the unit tests.
It ships whole at v2.85.

*120 done at v2.85.* work/saved_prompts gains the desktop's recipe steps (`sp_steps_body`: {{task}}, the line naming the earlier thread, your messages numbered, one line each, eight at most) and a name not taken (`sp_unique_name`, case aside), and the desktop's recipes use the first from there. c3code-server's `POST /api/prompts/save` {id, name} adds the thread at the end of prompts.md (the starter set written first, where there's none), said in the thread; refused with no messages of yours. The remote page's "Save as a prompt…" (named there) and c3 tui's "Save this thread as a prompt…" in Ctrl+K (the thread's title to start). Unit tests, server checks, c3 tui's TUI check and the desktop suite.

## Round 67: bookmarks, beyond the desktop (written during v2.84's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's bookmarks (features/bookmarks): a message in a thread
marked (right-click > Bookmark; 64 at most), a marker beside it, and Ctrl+B lists them by their first line and jumps to
one. Round 58 kept them for later as the desktop's own transcript's; a long thread read on a phone is where finding
the one reply that mattered costs most. Considered, not in this round: GitHub issues to Linear and back, project notes
suggested on their own (round 64's reasons), and those still kept for later.

**121. Bookmarks, beyond the desktop (S).** c3code-server keeps a thread's bookmarks (entries, 64 at most) with the
thread; `POST /api/bookmark` {id, entry} (or {id, last: true}: the last reply) marks one or unmarks it, the thread's
JSON says them (`bookmarks`: each entry and its first line), and `GET /api/bookmark?id=&entry=` gives one whole. The
remote page draws the conversation from the server's Markdown, so it has "Bookmark the last reply" and "Bookmarks"
beside the thread's other questions: one chosen shown whole, with its mark taken off there if you like; c3 tui has
"Bookmark the last reply" and "Bookmarks…" in Ctrl+K: one chosen shown whole.
Server checks, c3 tui's TUI check. It ships whole at v2.86.

*121 done at v2.86.* c3code-server keeps a thread's bookmarks with the thread (entries, 64 at most, in index.json); `POST /api/bookmark` {id, entry} or {id, last: true} marks or unmarks one (no reply yet, or no such entry: said), the thread's JSON says them by their first line, `GET /api/bookmark?id=&entry=` gives one whole. The remote page's "Bookmark the last reply" and "Bookmarks" (one shown whole, its mark taken off there); c3 tui's "Bookmark the last reply" and "Bookmarks…" in Ctrl+K (one shown whole in the document view). Server checks, c3 tui's TUI check and the desktop suite (the desktop serves the same page). Fixed with it, found by the server deaths that remained after v2.82: tests/regress/lib.sh's finish() killed `$XPID` even when that Xvfb had exited at once, a number the system (pid_max 32768) soon gives another process, another check's server, say; it kills only its own Xvfb now (`own_xvfb`), in the staged v2.82 to v2.85 trees too. And the desktop suite's t37_remote_thread and t75_publish stopped every c3code-server on the machine (`pgrep -x`), so a server check running beside the suite lost its server ("SIGTERM from process N", which named it); each stops only its own server now, in the staged trees too. The server and TUI checks print how their servers stopped when one fails.

## Round 68: Linear and the spec, beyond the desktop (written during v2.86's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on from rounds
62 and 65: the desktop's Linear also meets the project spec and the thread itself (features/linear): "Send the spec's
open items to Linear…" makes each unticked SPEC.md item an issue in a team, once ("Linear: 3 new issues in ENG from the
spec"); "Add a Linear issue's sub-issues to the spec…" appends the ones not there yet as items ("- [ ] ENG-50: ...",
ticked when done); "Mark the issue Done" on a thread started from one, with the desktop's comment. c3code-server has
the spec (8b) and Linear (116, 119) apart: from the page, a spec's work can't reach Linear, and a thread's issue can be
Done only through the board. Considered, not in this round: GitHub issues to Linear and back (Linear's own GitHub sync
does it; next, if wanted), project notes suggested on their own (round 64's reasons), and those still kept for later.

**122. Linear and the spec, beyond the desktop (M).** work/linear_api (portable) gains the desktop's addition of
sub-issues to a spec (`linear_spec_add_children`: the ones not there yet, ticked when done; a new spec when there's
none), and the desktop uses it from there. c3code-server: `POST /api/linear/spec_send` {id, team} sends the thread's
project spec's open items to the team, once each (what's been sent kept in <data>/linear_links.json; an item that came from Linear, "ENG-50: ...", isn't sent back), said in the thread;
`POST /api/linear/spec_add` {id, issue} adds the issue's sub-issues to the spec, said; `POST /api/linear/done` {id}
marks the thread's issue Done with the comment (refused when the thread isn't on one). The remote page's Linear view
and the thread's questions have them; c3 tui has "Send the spec's open items to Linear…", "Add a Linear issue's
sub-issues to the spec…" and "Mark the Linear issue Done" in Ctrl+K. Server checks (the stand-in Linear), c3 tui's TUI
check and the unit tests. It ships whole at v2.87.

*122 done at v2.87.* work/linear_api has `linear_spec_add_children` (the desktop uses it from there) and `linear_spec_item_from_linear`. c3code-server: `POST /api/linear/spec_send` {id, team} (refused without a team or a SPEC.md with items) sends each open item not sent before on a worker, keyed by the repository's top and the item in <data>/linear_links.json, and says "Linear: N new issues in ENG from the spec" ("everything was copied before" when none); `POST /api/linear/spec_add` {id, issue} reads the issue on a worker and writes its sub-issues into SPEC.md, said; `POST /api/linear/done` {id} marks the thread's issue Done with the desktop's comment (refused when the thread isn't on one). Found and fixed with it, in the desktop too: an item added from Linear ("ENG-50: ...") was sent back as a new issue; such items stay in Linear now. The remote page's thread questions ("Mark ENG-42 Done in Linear" only on a thread on an issue); c3 tui's three in Ctrl+K. Unit tests, server checks (the stand-in Linear), c3 tui's TUI check and the desktop suite.

## Round 69: while you were away, beyond the desktop (written during v2.87's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337 of 4 December, Codex 0.174.0 of 4
December). Going on through what the desktop has and c3code-server doesn't: the desktop's "What happened while I was
away" (features/digest; shown by itself after a long absence): since then, by thread, what needs you (an approval or a
question, with what it's about), what finished (turns, the changes said, what it cost) and what went wrong (a failed
command's last line, or the error). c3code-server has only its quiet hours' push digest (117), counts and no more; a
phone opened after a meeting is where "what happened" is asked most. Considered, not in this round: GitHub issues to
Linear and back (Linear's own sync), project notes suggested on their own (round 64's reasons), the changes overview
across projects (the page's thread list and next steps cover most of it; next, if wanted), and those still kept for
later.

**123. While you were away, beyond the desktop (M).** work/away_digest (portable) builds the digest's Markdown from
what a front-end gives it (each thread's title, agent, what it waits on, its log lines since then, what it spent since),
the desktop's words and order, NULL when nothing happened; the desktop uses it from there. c3code-server keeps when each
entry happened (`c3ts` in its log; older entries have none and count as before) and gives `GET /api/away`: since the
person last looked (or the last eight hours), `peek=1` without counting as looking, `again=1` the last one's span to now
(the desktop's command), or `since=`; the Markdown and the counts (what it spent isn't known per span on the server:
left out). The remote page shows it as a card on its thread list as it opens when there's something from an hour or more
away ("Got it" counts as looking), and "Away" shows it at any time; c3 tui has "What happened while I was away" in
Ctrl+K (the document view). Unit tests, server checks, c3 tui's TUI check and the desktop suite. It ships whole at v2.88.

*123 done at v2.88.* work/away_digest (`away_digest`: AwayThread in, the Markdown and AwayCounts out; NULL when nothing happened) builds the desktop's digest now (features/digest gives it each thread's log lines and spending since). c3code-server: each entry keeps when it happened (Entry.at, `c3ts` in the thread's log, read back at load); `GET /api/away` takes each visible thread (helpers and what's set aside left out) with what waits and its done, changes and error entries since then; per person, when they last looked and that look's span (in memory: after a restart, the last eight hours again). The remote page: a card above the thread list as it opens (`peek=1`, an hour or more, something happened; "Got it" counts as looking), "Away" (`again=1`). c3 tui: "What happened while I was away" (`again=1`), the document view. Unit tests, server checks (with the page), c3 tui's TUI check and the desktop suite.

## Round 70: search inside conversations, beyond the desktop (written during v2.88's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0, both of 4 December).
Going on through what the desktop has and c3code-server doesn't: the desktop's sidebar filter, with three or more
characters, also searches inside every thread's conversation (features/search, in the background): each thread that
says it, how many times, a snippet around the first time (40 characters before it), and opening it goes to that place,
with the find bar on it. c3code-server's only search is the project memory's (`/api/memory/search`: earlier threads
ranked for a new one, 9c), and the remote page and c3 tui filter by title alone; "where did it say that" on a phone
means opening threads one by one. Considered, not in this round: the changes overview across projects (round 69's
reasons), replaying a turn step by step (the page shows each step's diff already), the agent doctor on the server (its
setup warnings, 65b, cover most of it), and those still kept for later.

**124. Search inside conversations, beyond the desktop (M).** work/convo_search (portable) finds a query in a
conversation's texts as the desktop does (case folded for ASCII, Latin, Greek and Cyrillic letters, which keeps the
byte offsets; the hits counted; the snippet around the first, 40 characters before it, one line, 110 characters), and
the desktop's search uses it from there; the thread list also tells a screen reader how often and the snippet, as it
shows them. c3code-server: `GET /api/search?q=` (three or more characters) over the threads the person can see, newest
first, each with its hits, the snippet and the entry of the first. The remote page's thread list has a search box: the
titles that say it stay listed, then the conversations that say it, with how often and the snippet; opening one scrolls
to the first place it says it and marks the words. c3 tui has "Search inside conversations…" in Ctrl+K (the threads
that say it, with the snippet and how often; one opened, the first place said). Unit tests, server checks (with the
page), c3 tui's TUI check and the desktop suite. It ships whole at v2.89.

*124 done at v2.89.* work/convo_search: `convo_find` (folded copies of text and query, byte for byte as long; not overlapping) and `convo_snippet`; features/search uses them (the query as typed; the ASCII pre-check on the raw line kept), and the thread list's accessible description says "said N times, first: …". c3code-server: `GET /api/search?q=` (three or more characters; every entry but c3code's own turn ids; helpers and what's set aside left out; what the person can see), refused under three. The remote page: the search box (titles filtered as you type; conversations asked after 300 ms), the found thread opened with the first place marked (`#srchmark`). c3 tui: "Search inside conversations…" (a modal, then the list; the thread opened and the first place said). Unit tests, server checks (with the page), c3 tui's TUI check and the desktop suite (t161).

## Round 71: the changes across projects, beyond the desktop (written during v2.89's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's "Changes across projects" (features/changes_overview):
every project folder with work not committed yet, once each, by its latest thread: the branch, how many files and lines
added and removed (git's diff against HEAD, and files not tracked yet), the spec's progress, the last CI result, and
whether it's working; open its thread from there. Rounds 69 and 70 kept it for later because the page's list and next
steps cover part of it; with search and the digest done, it's the last of the desktop's views of all your work that
the server doesn't have, and "what's left uncommitted where" is a question asked away from the desk. Considered, not in
this round: replaying a turn step by step and the agent doctor (round 70's reasons), the desktop's unresolved review
notes in the overview (the server keeps none: its review is the gate's, 26a), and those still kept for later.

**125. The changes across projects, beyond the desktop (M).** git/git_core (portable) gains the reading of git's
`--shortstat` (`git_shortstat_parse`: files, lines added and removed), and the desktop's overview uses it from there.
c3code-server: `GET /api/overview` looks at each folder of the threads the person can see, once, by its latest thread,
on a worker (`scanning` until done, then the rows: the folder, the thread, whether it's working, the branch, files,
lines added and removed, the spec's done and total, the last CI result it said), only the folders with something to
commit, most recent first; `refresh=1` looks again. The remote page has "Changes" (each folder's row; one opens its
thread); c3 tui has "Changes across projects…" in Ctrl+K (a list; one opens its thread). Unit tests, server checks
(with the page), c3 tui's TUI check and the desktop suite. It ships whole at v2.90.

*125 done at v2.90.* git/git_core has `git_shortstat_parse`; features/changes_overview uses it. c3code-server: each thread keeps the last CI result it said (`ci_last`); `GET /api/overview` looks (on a worker: is it a repository, `diff HEAD --shortstat`, the files not tracked yet, the branch, SPEC.md at its top) at each folder once, by its latest thread, at the first ask, after a minute, or with `refresh=1`; the rows the person can see, most recent first, only the folders with something to commit. The remote page's "Changes" (the rows; "Look again"; one opens its thread); c3 tui's "Changes across projects…" (the list; one opens its thread). Unit tests, server checks (with the page), c3 tui's TUI check and the desktop suite (t162).

## Round 72: a thread exported to Markdown, beyond the desktop (written during v2.90's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's "Export to Markdown" (features/export) saves a whole
conversation as one Markdown file: "# title", then "*agent · folder · exported when*", then each message under "###
You · when" or the agent's name, its steps and their output, what was said. c3code-server's page renders only the last
40 entries, and nothing on the server gives a conversation whole to keep, attach to an issue or hand on; a thread run
on the server is the one most likely to be read somewhere else. Considered, not in this round: replaying a turn step by
step and the agent doctor (round 70's reasons), a preview server per thread (the server's machine may not be the
person's: what it serves isn't theirs to open), and those still kept for later.

**126. A thread exported to Markdown, beyond the desktop (S).** c3code-server: `GET /api/export?id=` gives the whole
conversation as Markdown, in the desktop's shape (the header; each of your messages under "### You · when" with who
sent it when it was a teammate; the agent's replies under its name; steps as list items; what c3code said in italics;
errors marked; the reasoning only when asked, `thoughts=1`), and a file name made from the title, as the desktop's (the server sends JSON; the page saves the file).
The remote page has "Download as Markdown" beside the thread's other questions; c3 tui has "Export this thread to
Markdown…" in Ctrl+K (the file name asked, written where c3 tui runs, said). Server checks (with the page) and c3 tui's
TUI check. It ships whole at v2.91.

*126 done at v2.91.* c3code-server: `thread_export_md` writes every entry (bookkeeping left out) in the desktop's shape, "You" for the person asking and the teammate's name for another's; `GET /api/export?id=` (`thoughts=1`) gives {file, markdown}, the file name the desktop's (what a file name can't hold as "_", 80 bytes, no character cut). The remote page's "Download as Markdown" saves it (a Blob, the file's name), with the reasoning when it's shown; c3 tui's "Export this thread to Markdown…" asks the name (the server's offered), writes it where c3 tui runs and says where. Server checks (with the page), c3 tui's TUI check and the desktop suite (the page and the version).

## Round 73: a message that waits for another thread, beyond the desktop (written during v2.91's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's "Send this after another thread's turn…"
(features/pipeline): what's in the message box waits in this thread until another thread's turn ends well, then goes
("write the docs once the API thread is done"), said in the thread; a turn that ends with an error keeps it waiting
("Still waiting: … ended with an error"); the thread waited for deleted gives it back (in the log, and in the message
box); it can be cancelled, its text back. Kept with the thread. The rule is work/sched_core's (`sched_after_verdict`),
the one teams and batches run on, which c3code-server already has. On the server, a phone can start work in two
threads but not chain them. Considered, not in this round: replaying a turn and the agent doctor (round 70's reasons),
a terminal per thread on the server (a shell on the server's machine from a page is a different trust: not without
its own round), and those still kept for later.

**127. A message that waits for another thread, beyond the desktop (M).** c3code-server: a thread keeps one waiting
message and the thread it waits for (by uid, in index.json: kept across a restart); `POST /api/after` {id, after,
text} queues it (refused for the thread itself, one that isn't there, or with nothing to send), {id, cancel: true}
takes it back (the text in the reply); when the other thread's turn ends, `sched_after_verdict` decides: it goes (said:
"… finished its turn, so the queued message went"; if this thread is busy, it goes when this turn ends), or waits on
(said, once per failed turn); the server deletes no threads, so the desktop's "given back when that thread goes" has
nothing to do there. The thread's JSON says it
(`after`: the thread, its title, the text). The remote page's message bar has "Send after another thread…" (the
threads to pick from), and the waiting message is shown with Cancel; c3 tui has "Send this after another thread's
turn…" in Ctrl+K (the message box's text, or asked; then the thread) and "Cancel the queued message". Server checks
(with the page) and c3 tui's TUI check. It ships whole at v2.92.

*127 done at v2.92.* c3code-server: a thread keeps `after_uid`, `after_msg` and `after_go` (in index.json as `after`); `POST /api/after` queues ({id, after, text}: refused for itself, a helper, one the person can't see, nothing to send, or one already waiting) or cancels ({id, cancel}: the text back); at each turn's end `safter_turn_done` asks `sched_after_verdict`: the waiting message goes (`thread_send`), or waits on (said), and a busy thread's goes when its own turn ends. The thread's JSON says `after` (the thread, its title, the text, go). The remote page's ⏭ beside Send and the waiting message with Cancel; c3 tui's "Send this after another thread's turn…" (the message box's text; the threads) and "Cancel the queued message" (back in the box). Server checks (with the page; across a restart), c3 tui's TUI check and the desktop suite (the page and the version).

## Round 74: resend with another model, beyond the desktop (written during v2.92's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's "Resend with" (features/resend) sends one of your
messages again with another model for that turn only, then goes back to the thread's model. c3code-server switches a
thread's model for good (`/api/thread/model`, in place for Claude Code's running session, 55b), and a reply worth a
second opinion from a bigger (or cheaper) model means switching, sending, and switching back by hand. Considered, not
in this round: replaying a turn and the agent doctor (round 70's reasons), a terminal or background processes on the
server (round 73's reasons), and those still kept for later.

**128. Resend with another model, beyond the desktop (S).** c3code-server: `POST /api/resend` {id, model} sends your
last message again with that model (its name, as the thread's model picker gives them; refused while it works, with no
message of yours yet, or on a local model), the thread's model kept to come back to; when that turn ends it goes back (said: "Back to …
for your next message"). The switch and the return go the way `/api/thread/model` does (in place for Claude Code's
running session). The remote page has "Resend my last message with…" beside the thread's other questions (the models
to pick from); c3 tui has "Resend my last message with another model…" in Ctrl+K. Server checks (with the page) and c3
tui's TUI check. It ships whole at v2.93.

*128 done at v2.93.* c3code-server: `sset_model` (the agent's own model, as `/api/thread/model` sets it: in place for Claude Code's running session, else from the next message); `POST /api/resend` {id, model} (refused while it works, with no message of yours, on a local model, or past the spending limit) keeps the thread's model once (`model_back`, in index.json), switches, says so and sends your last message again; at the turn's end, after it's through (`pl_post_main`), the thread's model again, said. The remote page's "Resend my last message with…" (its models, or the name); c3 tui's "Resend my last message with another model…" (the thread's models in a list, or the name asked). Server checks (with the page), c3 tui's TUI check and the desktop suite (the page and the version).

## Round 75: the agent doctor, beyond the desktop (written during v2.93's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's agent doctor (features/doctor) checks each agent without
spending tokens: is it installed, which version, does it answer (Codex's app-server `initialize`, then whether you're
signed in, `account/read`; an ACP agent's `initialize`, signing in if it asks, and a session opened), and git, gh and the
data folder; the report is shown and kept as doctor.md. Rounds 70 to 74 kept it for later because the server's setup
warnings (65b) say what's missing as a thread starts; but when an agent won't start on the server, the question "is it
installed, and does it answer" is asked from wherever you are, and the server's machine is the one to ask. Considered,
not in this round: replaying a turn (the page shows each step's diff), a terminal or background processes on the server
(round 73's reasons), and those still kept for later.

**129. The agent doctor, beyond the desktop (M).** work/agent_doctor (portable) runs the desktop's probes on a worker:
for an agent given its command line, its `--version` and its handshake through the shared protocol cores (Codex's
app-server and ACP; Claude Code "not tried: only a real turn checks it, and that costs tokens"), each as the desktop's
Markdown lines; the desktop's doctor uses it from there (its Windows parts, the executable's path and the sandbox's
readiness, stay its own). c3code-server: `POST /api/doctor` (the owner's) runs it for the agents it's set up with
(`--claude`, `--codex`, `--grok`, `--cursor`...), and git, gh and its data folder, on a worker; `GET /api/doctor` gives
the report (`running` until it's done) and keeps it as <data>/doctor.md. The remote page has "Agent doctor" (the
owner's: the report as it comes); c3 tui has "Agent doctor" in Ctrl+K (the document view). Unit tests (the report's
lines from given answers), server checks (the stand-in agents, one missing), c3 tui's TUI check and the desktop suite.
It ships whole at v2.94.

*129 done at v2.94.* work/agent_doctor: `ad_probe` (the agent started in its agent mode; Codex's `initialize`, `account/read` and, when asked, `windowsSandbox/readiness`; ACP's `initialize`, sign-in if it asks, a session), `ad_version`, `ad_codex_account` and `ad_lines` (the desktop's words); features/doctor uses them (its executable's path, the sandbox's line and the plan stay its own). c3code-server: `POST /api/doctor` (the owner's) runs it on a worker for every agent it knows (its path as given, or found on the PATH; "Not found" names the flag to give it), then git, gh and the data folder, kept as <data>/doctor.md; `GET /api/doctor` says it (`running` until done). The remote page's 🩺 (owner's) shows the report; c3 tui's "Agent doctor" in the document view. Unit tests (the lines from given answers), server checks (the stand-in agents; those missing) with the page, c3 tui's TUI check and the desktop suite.

## Round 76: spending on the remote page (written during v2.94's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and the remote page doesn't: the desktop's spending window (features/spend_chart: the last 30
days as stacked bars, one colour per agent, a day's amounts on hover, each agent's total, where the money went by
project, and a CSV of it all, `date,agent,project,cost_usd,tokens`). c3code-server has had `/api/spending` (the
owner's: days, agents' and projects' totals) since c3 tui's Ctrl+S, but the page never showed it, and the CSV is the
desktop's alone. Considered, not in this round: replaying a turn (the page shows each step's diff), a terminal or
background processes on the server (round 73's reasons), and those still kept for later.

**130. Spending on the remote page (S).** c3code-server's `/api/spending` adds `rows`: each day, agent and project
with what it cost and its tokens, the desktop's CSV's rows. The remote page has "Spending" (the owner's): the last 30
days as stacked bars, one colour per agent (each bar says its day and amounts to a screen reader, and on hover or
focus), each agent's total, by project, and "Download CSV" (the desktop's columns and file name); c3 tui has "Export
the spending as CSV…" in Ctrl+K (the file's name asked, written where it runs). Server checks (with the page) and c3
tui's TUI check. It ships whole at v2.95.

*130 done at v2.95.* c3code-server's `/api/spending` adds `rows` (day, agent, project, cost, tokens; oldest first; they add up to the total). The remote page's "$" (owner's): 30 bars, a 2px gap between an agent's segments, the reference categorical palette by agent (fixed order: the colour follows the agent; its dark steps in dark mode), each bar focusable with its day and amounts as its label and in a status line, a legend with each agent's total, the projects as a table, and the CSV built from the rows (`c3code-spending.csv`). c3 tui's "Export the spending as CSV…" (the same columns, written where it runs). Fixed with it: the views built like Linear's left the thread list under them, and "Show reasoning" showed outside a thread (`.tvf` won over `.hide`); and the server's spending counted every project past the 16th under the 16th's name: 64 are named now, the rest "(other projects)". And c3 tui's status message went only if a tick came in its fifth second exactly (a slow call could leave it up); it goes at the first tick past it now, found by the sharing check failing twice (it waited 5 seconds for the line under it). Server checks (with the page), c3 tui's TUI check and the desktop suite.

## Round 77: cross-agent review, beyond the desktop (written during v2.95's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337 is still the latest). Going on
through what the desktop has and c3code-server doesn't: the desktop's cross-agent review (features/cross_review): from
a turn, "Ask for a review from" another agent (or the same one, a fresh session) opens a review thread beside it,
read-only where the agent has such a mode, sent the task the turn was given and the turn's diff (before it against
now, new files included, the first 60 kB) with the desktop's request ("Look for bugs, requirements it missed, risky or
unnecessary edits, and anything unfinished..."); when it's done, "Send the review back" gives its feedback to the
thread that made the changes ("Please fix the points you agree with..."). c3code-server has Codex's own review (75b)
and the review gate (26a, before a commit), but not one agent checking another's turn on request. Considered, not in
this round: replaying a turn (the page shows each step's diff), a terminal or background processes on the server
(round 73's reasons), and those still kept for later.

**131. Cross-agent review, beyond the desktop (M).** work/cross_review (portable) keeps the desktop's request to the
reviewer and the message that sends its feedback back (`xr_request`, `xr_feedback`); the desktop uses them from there.
c3code-server: `POST /api/crossreview` {id, agent} takes the thread's last turn (its checkpoint against now; refused
when nothing changed, while it works, or with no turn yet), opens "Review: …" in the same folder with that agent,
read-only (Claude Code's plan mode, Codex's read-only; an ACP agent in its own default, the server not knowing its
modes before it starts), and sends the request; the review thread says whose it is (`review_of`); `POST /api/crossreview/back` {id} sends the review's last
reply to the thread it reviewed (refused while that one works). The remote page has "Ask another agent to review the
last turn…" (the agents) and, in a review, "Send the review back"; c3 tui has both in Ctrl+K. Unit tests, server checks
(with the page), c3 tui's TUI check and the desktop suite. It ships whole at v2.96.

*131 done at v2.96.* work/cross_review: `xr_request` (the diff cut at 60 kB, no character cut) and `xr_feedback`; features/cross_review uses them. c3code-server: `POST /api/crossreview` {id, agent} (refused for an agent it doesn't know, while it works, with no turn or no checkpoint, or nothing changed) diffs the turn's checkpoint against a new one, takes the task from the user message before the turn's checkpoint, opens the review (`thread_new`, Claude Code in plan mode, Codex read-only), keeps `review_of` (index.json; the thread's JSON says the thread and its title), sends the request, names it "Review: …" and says so in the reviewed thread; `POST /api/crossreview/back` {id} sends the review's replies since its last message (refused while either works, with nothing said yet, or past the spending limit). The remote page's two buttons; c3 tui's two commands. Found and fixed with it: the page's `thread()` let a refresh of the thread left behind land after another opened (its title and questions, for a moment); an answer for a thread no longer shown is dropped now. Unit tests, server checks (with the page), c3 tui's TUI check and the desktop suite.

## Round 78: project context (AGENTS.md), beyond the desktop (written during v2.96's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
what the desktop has and c3code-server doesn't: the desktop's "Project context (AGENTS.md)…" (features/project_context)
opens the repository's AGENTS.md to read and edit, says how long it is ("short and focused: good", or that long files
are followed less reliably), saves it with CLAUDE.md importing it (`@AGENTS.md` first, what CLAUDE.md held kept after),
moves CLAUDE.md's own content into it, or has an agent draft or tighten it in a new thread. c3code-server adds one rule
at a time (118's project notes) but can't show or edit the file every agent reads. Considered, not in this round:
replaying a turn (the page shows each step's diff), a terminal or background processes on the server (round 73's
reasons), and those still kept for later.

**132. Project context (AGENTS.md), beyond the desktop (M).** work/project_notes (portable) gains the desktop's pieces:
how long the file is in words (`notes_length_words`), CLAUDE.md importing it (`notes_claude_import`: `@AGENTS.md`
first, the rest kept), and the request that has an agent draft it (`notes_draft_prompt`); the desktop uses them from
there. c3code-server: `GET /api/project_context?id=` gives the thread's repository's AGENTS.md (and whether CLAUDE.md imports
it, holds content of its own, or isn't there), with the length words; `POST /api/project_context` {id, text, import} saves it
(CLAUDE.md importing it when asked), said in the thread; {id, move: true} moves CLAUDE.md's content into AGENTS.md;
{id, draft: true} opens "Draft AGENTS.md" with the thread's agent and sends the request. Writing is the thread's
manager's (as `/api/tests`). The remote page has "Project context (AGENTS.md)" beside the thread's other questions (an
editor, its length said as you type, Save, Move CLAUDE.md here, Have the agent draft it); c3 tui has "Project context
(AGENTS.md)" in Ctrl+K (shown in the document view; drafting from there). Unit tests, server checks (with the page),
c3 tui's TUI check and the desktop suite. It ships whole at v2.97.

*132 done at v2.97.* work/project_notes: `notes_lines`, `notes_length_words`, `notes_claude_import` and `notes_draft_prompt`; features/project_context uses them. c3code-server (`/api/project_context`: `/api/context` is "What's in the context?", 59b, which a first name for it took over until the checks said so): `GET /api/project_context?id=` (the repository's top, the main working copy's for a worktree: AGENTS.md's path, whether it's there, its text, lines and length words, and CLAUDE.md `imports`, `own` or `none`); `POST /api/project_context` (the thread's manager's) saves {text (200 kB at most), import}, moves {move: CLAUDE.md's own content after what AGENTS.md has, CLAUDE.md importing it; refused when there's none}, or drafts {draft: a thread at the top, this thread's agent, "Draft AGENTS.md"}; each said in the thread. The remote page's editor (its length as you type, the import box ticked unless CLAUDE.md has its own, Move, Draft); c3 tui's document view and the draft. c3 tui's commands array grew to 140 + 40. Unit tests, server checks (with the page), c3 tui's TUI check and the desktop suite.

## Round 79: past messages, a thread like this one, a walk-through, beyond the desktop (written during v2.97's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going through the
desktop's palette for what c3code-server doesn't have, three small ones a phone misses most: "Search your past
messages…" (Ctrl+R, ui/history_search: everything you've sent in every thread, newest first, each once, 250 at most,
by its first line with its thread and when; one picked goes into the message box), "New thread like this one"
(Ctrl+Shift+N: same folder, agent, model and mode) and "Ask the agent to walk me through its changes"
(features/explain_turn: the desktop's fixed request, file by file and hunk by hunk). Considered, not in this round:
model routing and project settings (the server's are its own: next, if wanted), sharing a thread as a web page (the
remote page is the server's), GitHub issues to Linear and back (Linear's own sync), replaying a turn, and those still
kept for later.

**133. Past messages, a thread like this one, a walk-through, beyond the desktop (S).** work/explain (portable) keeps
the walk-through's request (`explain_walk_prompt`), and the desktop uses it from there. c3code-server: `GET
/api/history?q=` gives your messages across the threads you can see (yours, by who sent them), newest first, each text
once, 250 at most, filtered by q (case folded, work/convo_search's), each with its thread, title and when; `POST
/api/new_like` {id} opens a thread with its folder, agent, model and mode. The remote page has a "Past messages"
button by the message box (a search; one picked fills the box), "New thread like this one" and "Ask the agent to walk
me through its changes" beside the thread's other questions; c3 tui has "Search your past messages…", "New thread like
this one" and the walk-through in Ctrl+K. Unit tests, server checks (with the page), c3 tui's TUI check and the
desktop suite. It ships whole at v2.98.

*133 done at v2.98.* work/explain has `explain_walk_prompt` (features/explain_turn uses it). c3code-server: `GET /api/history?q=` (the user entries the person sent, in the threads they can see, helpers left out, newest by when they happened, each text once, 250 at most, `convo_find` for q), `POST /api/new_like` {id} (`thread_new` with its folder, mode and agent; its model), `POST /api/walk` {id} (refused while it works or past the spending limit). The remote page's ↺ (a search panel by the message box), "New thread like this one" and the walk-through; c3 tui's three commands (the past messages as a list, one into the message box). Unit tests, server checks (with the page), c3 tui's TUI check and the desktop suite.

## Round 80: model routing, beyond the desktop (written during v2.98's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
the desktop's palette: "Model routing…" (ui/routing_dialog, work/routing) keeps, per agent, a quick model and a deep
one, and puts a thread on the right one for the work: the deep one for a cross-agent review and the UPER loop's
understand, plan and reflect stages, the quick one for its execute stage and for triage; each switch is said in the
thread ("Model routing: … for the review."), and a thread on a local model stays on it. c3code-server has had the
reviews (131) and the UPER loops (9a) without it: every helper runs on the thread's model, often the costliest.
Considered, not in this round: project settings (the server's worktree setup and hooks are the project's files there:
next, if wanted), sharing a thread as a web page (the page is the server's), replaying a turn, and those still kept for
later.

**134. Model routing, beyond the desktop (S).** c3code-server keeps the owner's routing in <data>/routing.json (per
agent: quick, deep; empty means its own default), `GET /api/routing` and `POST /api/routing` {agent, quick, deep}
(the owner's); a cross-agent review opens on the reviewer's deep model, and a UPER loop's thread is put on the deep
model for understanding, planning and reflecting and the quick one for executing, each said ("Model routing: sonnet for
the review."), never moving a thread off a local model. The remote page's 🔀 (the owner's) sets each agent's two models
(the agent's own models offered where a session has said them); c3 tui has "Model routing…" in Ctrl+K (an agent, then
its quick and deep models asked). Server checks (with the page) and c3 tui's TUI check. It ships whole at v2.99.

*134 done at v2.99.* c3code-server: <data>/routing.json read once (`srouting`), `GET`/`POST /api/routing` (the owner's; an agent it knows, model names of 95 characters at most, empty dropping one), `sroute_apply` (the model as `/api/thread/model` sets it, `sset_model`; not on a local model; said "Model routing: … for ….") on a cross-agent review (deep) and at each UPER iteration (Execute quick, the other stages deep). The remote page's 🔀 (owner's: each agent's two fields and Save); c3 tui's "Model routing…" (an agent, then "quick, deep" as they are; empty clears). Server checks (with the page) and c3 tui's TUI check, and the desktop suite.

## Round 81: project settings, beyond the desktop, part 1 (written during v2.99's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (Claude Code 2.1.337, Codex 0.174.0). Going on through
the desktop's palette: "Project settings…" (ui/project_settings_dialog, work/project_settings) keeps, per project,
what a new worktree needs (setup commands run before the agent starts, files git doesn't carry copied from the main
copy, as .env), commands run after each turn (stopping at the first failure; only failures shown, when asked), a
command every commit from c3code must pass, a webhook for a finished turn and a daily budget. c3code-server makes
worktrees for races, board cards, plain-language trials and agent teams, and commits from the page, but with none of
these: a fresh worktree has no node_modules or .env, and nothing checks a turn's work unless a definition of done is
written. Too much for one step: part 1 here (the worktree's setup, after-turn commands, the before-commit command);
part 2 (the webhook and the daily budget) next. Considered, not in this round: sharing a thread as a web page (the page
is the server's), replaying a turn, and those still kept for later.

**135. Project settings, beyond the desktop, part 1 (M).** c3code-server keeps each project's settings (by its main
working copy) in <data>/projects.json: `setup` (commands, one a line), `copy` (files, one a line), `after_turn`
(commands), `quiet` (only failures said), `before_commit` (a command). `GET /api/project_settings?id=` and `POST
/api/project_settings` {id, ...} (the thread's manager's). A new worktree the server makes gets the files copied and
its setup commands run on a worker before the agent's first message goes (that message waits; what ran and how it went
said in the thread, a failure too: then the message that waited isn't sent but given back in the thread, as the
desktop does, since an agent in a half-set-up worktree would only trip on it); after each turn of a thread in the project, its after-turn
commands run on a worker, stopping at the first failure, and their output is said (only a failure's, when quiet); a
commit from `/api/commit` that names no before-commit command runs the project's. The remote page has "Project
settings…" beside the thread's other questions (the fields, saved); c3 tui has "Project settings…" in Ctrl+K (shown,
and one field set at a time). Server checks (with the page) and c3 tui's TUI check. It ships whole at v3.00.

*135 done at v3.00.* c3code-server: <data>/projects.json by the project's main working copy (`sprojects`, `sproj_key`, `sproj_get`); a new worktree from `/api/new` {folder, worktree} gets its files copied and setup commands run on a worker (`scmd_worker`, until the first failure, the last 60 lines kept), messages held meanwhile and sent after "Worktree ready (setup took …s).", or given back unsent on a failure; after-turn commands after each turn of a thread that isn't a helper's and didn't fail ("✓ After-turn checks passed." unless quiet; "After the turn: `…` failed (exit N)." with its output); `/api/commit` falls back to the project's before-commit command ("Not committed: the pre-commit check … failed"). `GET`/`POST /api/project_settings` (the thread's manager's). The remote page's "Project settings…" (four fields and quiet, saved); c3 tui's "Project settings…" (each with its value; one set at a time, " ;; " between lines; all shown). Server checks (with the page) and c3 tui's TUI check, and the desktop suite.

## Round 82: project settings, beyond the desktop, part 2 (written during v3.00's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). The rest of
the desktop's project settings, after part 1: a webhook (work/project_settings's `hooks_turn_end`: a Slack-style
{"text": "c3code: “title” (agent) finished a turn."}, or "stopped with an error", posted with curl off the UI thread)
and a daily budget (features/insights's `budget_check`: each turn's cost added to the project's spend for the day, and
once a day, when it passes the budget, "This project has spent $X today, over its daily budget of $Y (Project
settings). Nothing is stopped: this is a heads-up." said in the thread, with a notice). c3code-server runs turns for
the page and c3 tui with neither: nobody is told a turn ended who isn't watching, and a project's spending has a
per-thread limit only. Considered, not in this round: sharing a thread as a web page, replaying a turn.

**136. Project settings, beyond the desktop, part 2 (S).** projects.json gains `webhook` (an http(s) URL) and `budget`
(dollars a day). After each turn of a thread in the project (a helper's too, as the desktop: any thread), the server
posts the desktop's payload to the webhook on a worker (its own HTTP client, as the Linear and trace exports; 20
seconds at most; a failure in the server's log only). Each turn's cost is added to the project's spend for the day
(kept in <data>/spend_day.json, the day local); the first turn that takes it past the budget says the desktop's
heads-up in that thread as an error, and sends the phone notification if one is set; once a day. `GET`/`POST
/api/project_settings` gain both, and the reply has `spent_today`. The page's "Project settings…" gains the two fields
(and what's spent today); c3 tui's gains two items. Server checks (a local listener for the webhook; the stand-in's
turn costs against a small budget; with the page) and c3 tui's TUI check. It ships whole at v3.01.

*136 done at v3.01.* c3code-server: projects.json's `webhook` (an http(s) address, checked before anything is saved) and `budget` (dollars, kept as "%.2f"; 0 takes it off). `shook_turn_end` after every turn (any thread's): the desktop's {"text"} posted on a worker (`pl_https_request`; a failure in the server's log only). `sbudget_add` with each Claude turn's cost (the only agent that reports one): <data>/spend_day.json by project and local day; past the budget, once a day, the desktop's heads-up as an error in that thread and a phone notification (`snotify_send`). `/api/project_settings` says `webhook`, `budget` and `spent_today`. The page's "Project settings…" gains the two fields and "Spent today"; c3 tui's gains "Webhook when a turn ends" and "Daily budget" (with what's spent today), and both in "Show them all". Server checks (a stand-in listener; three turns against $0.02; with the page) and c3 tui's TUI check, and the desktop suite.

## Round 83: a thread as a web page, beyond the desktop (written during v3.01's checks, before its work)

Research on 6 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Going on
through the desktop's palette for what c3code-server still lacks: "Share this thread as a web page…" (features/
share_html: the conversation as Markdown, rendered by text/md_html, which is already portable: code coloured, raw HTML
shown but never run, unsafe links dropped; its own light and dark CSS; no scripts; only the project folder's name, not
its path), "Replay the last turn" (features/replay, over work/turn_steps), "Move this thread to another folder", the
suggested first prompts, and background processes. The web page first: it is small, its pieces are portable already
but for the page's wrapper, and a remote page has no other way to hand a conversation to someone without c3code (the
Markdown export needs a viewer). Replay next (round 84).

**137. A thread as a web page, beyond the desktop (S).** work/share_page (portable): `share_page_html(title, agent,
model, folder, markdown, date)`, the desktop's page (its CSS, its header line "agent · model · folder's name · date",
"Shared from c3code."), from the desktop's thread_to_html, which uses it after. c3code-server: `GET /api/share_page?id=`
{file, html} (from the same Markdown as `/api/export`; the file named from the title as the desktop names it, ".html").
The remote page: "Download as a web page" beside "Download as Markdown". c3 tui: "Export this thread as a web page…"
in Ctrl+K (the file's name asked, as the Markdown export). Unit tests (escaping, the folder's name only, no script, both
themes), server checks (with the page) and c3 tui's TUI check, and the desktop suite (its share test). It ships whole at
v3.02.

*137 done at v3.02.* work/share_page (portable): `share_page_html` (the desktop's CSS and header; the export's own heading and its line, which held the folder's whole path, left out: the desktop's page had it too) and `share_page_file` (the title's name, 80 characters, ".html"); features/share_html's `thread_to_html` uses it. c3code-server links text/md_html and md4c (quietly built, build/md4c_native.o): `GET /api/share_page?id=` {file, html} from `/api/export`'s Markdown. The remote page's "Download as a web page"; c3 tui's "Export this thread as a web page…" (asking_note 30, written as the Markdown export is). Unit tests, server checks (with the page: the download opened, no scripts), c3 tui's TUI check, t55 (the heading left out), and the desktop suite.

## Round 84: replay the last turn, beyond the desktop (written during v3.02's checks, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Next from round
83's list: the desktop's "Replay the last turn" (features/replay over work/turn_steps): the turn's steps in order (Read,
Edited, Wrote, Ran, Used), each with its file or command, its diff, the written file or the input, and what came back;
Previous, Next and Play (a step a second); "Undo this turn…" when the turn has a checkpoint. On c3code-server a turn's
steps are already in the thread, but as one long list among the replies; there is no way to go through them one at a
time from a phone, and undoing the turn is a separate command. Left for later still: moving a thread to another folder,
the suggested first prompts, background processes.

**138. Replay the last turn, beyond the desktop (M).** c3code-server: `GET /api/replay?id=` {title, steps: [{kind
(read, edit, write, command, other), name, path, body, lang, result}], undo (whether the turn can be undone)}: the last
turn's steps from the thread's entries (its tool calls, their diffs and their output, as the page shows them), in the
desktop's words ("No turn to replay in this thread yet", "That turn has no steps to replay: the agent only answered").
The remote page: "Replay the last turn" beside the thread's other questions: a step's line (n of N, "Edited
src/app.js"), its diff or command and output, Previous, Next and Play (a step a second, stopping at the end), and "Undo
this turn…" through the existing undo when it can. c3 tui: "Replay the last turn" in Ctrl+K: the document view, a step
at a time (← and → between them, Esc back). Server checks (with the page) and c3 tui's TUI check. It ships whole at
v3.03.

*138 done at v3.03.* c3code-server keeps each thread's last turn as work/turn_steps reads it (`rp_lines`, 8 MB a turn at most, from its first message while idle): Claude Code's tool_use and tool_result lines from its stream; Codex's and the ACP agents' steps from `sk_step` as c3's tool events (a command's text as its body, an edit's file as its path, what came back as its result). `GET /api/replay?id=` {title, steps [{kind, word, name, path, body, lang, result, subagent}], undo, busy}, in the desktop's words when there's none; after a restart, from the thread's tool lines and diffs. The page's "Replay the last turn" (Previous, Next, Play a step a second, "Undo this turn…" asked twice, through `/api/undo`); c3 tui's "Replay the last turn" (the document view; ← and →). The stand-in Claude gained a turn to replay and a turn that only answers. Server checks (Claude Code and Codex; with the page), c3 tui's TUI check, and the desktop suite.

## Round 85: background processes, beyond the desktop (written during v3.03's checks, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Of round 83's
list, "Move this thread to another folder" (97b) and the suggested first prompts are on c3code-server already. Left:
the desktop's background processes (features/processes: "Start a background process…" for a dev server, a watcher or
a long build in the thread's folder; "Background processes": each with its command, running or how it exited, its
output (the last 256 KB, following as it grows); Stop (the whole tree), Restart, and "Send output to the agent": the
last 150 lines go with your next message, "Output of the background process `cmd` (still running, last 150 lines):").
c3code-server's threads can't do that: a dev server started by the agent dies with its turn, and from a phone there's
no way to keep one running and look at it.

**139. Background processes, beyond the desktop (M).** c3code-server: up to 8 processes, each started in a thread's
folder with the shell (`POST /api/procs` {id, command}; the thread's manager's, as project settings, which also run
commands), its output kept (the last 256 KB), its end said in that thread ("`npm run dev` exited (code N)."); `GET
/api/procs` (each: its number, command, folder, thread, running, exit code, seconds, and with `?n=` its output);
`POST /api/procs/act` {n, act: stop, restart, send} (send: the last 150 lines, in the desktop's words, before your next
message in its thread, said there; stop kills the whole tree). Stopped with the server. The remote page: "Background
processes" in a thread (start one; each with Stop, Restart, Send to the agent; its output, following as it grows). c3
tui: "Start a background process…" and "Background processes" in Ctrl+K (a list; one's output in the document view;
s, r and a for stop, restart and send). Server checks (with the page) and c3 tui's TUI check. It ships whole at v3.04.

*139 done at v3.04.* c3code-server: eight slots (`SBp`: the command, the thread's folder, `pl_proc_start` through the shell, its output under a mutex, the last 256 KB kept once it passes 512); `sbp_ended` on the main loop says "`cmd` exited (code N)." (an error when not 0), or "Stopped `cmd`." when you stopped it; restart waits for the old run (its end not said) and starts afresh; send puts the desktop's "Output of the background process `cmd` (still running, last 150 lines):" in the thread's carry, before your next message (after a rewound thread's, when there's one); all stopped as the server stops. `GET /api/procs`, `POST /api/procs`, `POST /api/procs/act` (the thread's manager's). The page's "Background processes" (its output followed every 1.5 s while open); c3 tui's two commands (asking_note 31; pal_mode 60; the document view with s, r, a, l). Server checks (with the page), c3 tui's TUI check, and the desktop suite.

## Round 86: GitHub and Linear, beyond the desktop (written during v3.04's checks, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Going through
the desktop's palette again for what c3code-server lacks: its Linear commands are on the server (rounds 66 and 75)
but for two, "Copy GitHub issues to Linear…" (the repository's open issues, through gh, each into the Linear team
once, "From GitHub: <url>" under its description; for repositories without Linear's own GitHub sync) and "Copy a
Linear issue to GitHub…" (a GitHub issue titled "ENG-42: title", the Linear description and "From Linear: <url>", and
the GitHub issue attached to the Linear issue). Both are small on the server: it has Linear's API (work/linear_api)
and gh (pull requests, CI). Also not on the server, for later: the preview (a desktop pane), the terminal, recipes.

**140. GitHub and Linear, beyond the desktop (S).** c3code-server: `POST /api/linear/gh2lin` {id, team} (the thread's
repository's open issues, 50 at most, each copied once: what's copied kept in <data>/linear_links.json with the spec's
links, "gh:<url>" as the desktop keys them; said in the thread: "Copied N GitHub issues to Linear (team ENG)." or "Nothing new to copy: every open
GitHub issue is in Linear already."), `POST /api/linear/lin2gh` {id, issue} ("Copied ENG-42 to GitHub: <url>", linked
on the Linear issue). On a worker; gh's and Linear's errors said. The remote page: the two beside the spec's Linear
buttons (a team key; an issue). c3 tui: the two in Ctrl+K (asked, as the spec's). Server checks (the stand-in gh and
Linear) and c3 tui's TUI check. It ships whole at v3.05.

*140 done at v3.05.* c3code-server: SLIN_GH2LIN (gh's open issues in the thread's repository, 50 at most; each not keyed "gh:<url>" in linear_links.json created in the team with "From GitHub: <url>"; the new links kept; "Copied N GitHub issues to Linear (team ENG), each linked back." or "Nothing new to copy: every open GitHub issue is in Linear already.") and SLIN_LIN2GH (the issue read; `gh issue create` with "ENG-42: title" quoted for the shell and a body file in the data folder, removed after; the GitHub issue attached on the Linear issue; "Copied ENG-42 to GitHub: <url> (linked on the Linear issue)"). `POST /api/linear/gh2lin`, `POST /api/linear/lin2gh`. The page's two buttons (lnSpecShow, kinds 3 and 4); c3 tui's two commands (asking_note 32, 33; linear_spec's what 3 and 4). Server checks (a stand-in gh and Linear; with the page), c3 tui's TUI check (its server given a stand-in gh), and the desktop suite.

## Round 87: Ralph and triage loops, beyond the desktop (written during v3.05's checks, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). c3code-server
says so itself: "Ralph and triage loops are the desktop's, for now" (`POST /api/loops` refuses the two kinds). Both are
decided by work/loop_core already (portable): Ralph is the same prompt each iteration in a fresh session (the core's
`stop_session`, which the server's spec loops use); triage gives the agent the tickets a batch at a time and, after each
batch, collects the reply's JSON lines (work/triage_parse: id, title, type, priority, area, summary), then shows the
results. The desktop loads the tickets from what you paste, or from the repository's open GitHub issues (`gh issue list`,
40 at most), and shows the results most urgent first, with "Copy as Markdown", "Add to the board's backlog", "Fix the
selected (a task batch)" and "Label them on GitHub". Too much for one step: the loops and the results first (141); the
fix batch and the labels after (142).

**141. Ralph and triage loops, beyond the desktop (M).** c3code-server: `POST /api/loops` takes `ralph` (a prompt; fresh
sessions unless told otherwise; the core's limits) and `triage` (tickets: text, or none for the repository's open GitHub
issues; "Loaded N tickets." said, or why none). A triage's batches collected as the desktop collects them ("Triaged N of
M tickets so far."), kept with the loop; `GET /api/loops/triage?id=` (the loop's id) {results, most urgent first, and
the Markdown table}, `POST /api/loops/triage/board` {id, tickets: [ids]} (each a backlog card in the thread's folder,
"Added N tickets to the board's backlog"). The remote page: the two kinds in the loop's form (tickets pasted, or none
for GitHub's), and a finished triage's results (most urgent first; tick some, "Add to the board's backlog"; "Copy as
Markdown"). c3 tui: "Start a Ralph loop…" and "Triage tickets…" in Ctrl+K, and the results in the document view.
Server checks (the stand-in Claude answering a triage; a stand-in gh), and c3 tui's TUI check. It ships whole at v3.06.

*141 done at v3.06.* c3code-server: `POST /api/loops` takes `ralph` (a prompt; fresh sessions unless `fresh` is false) and `triage` (`tickets` split by work/triage_parse, or `gh issue list` in the thread's folder, 40 at most, as the desktop builds them; refused with why when there are none). The core's `collect` reads the last reply's JSON lines into the loop ("Triaged N of M tickets so far."); `show_results` says the desktop's Markdown table, most urgent first. `GET /api/loops/triage?id=` (the thread's last triage: its results and the table), `POST /api/loops/triage/board` (the owner's: the desktop's "Fix ticket …" cards). A new loop takes an unused slot, else the oldest finished one, one holding a triage's results last (before: the first finished one, which could wipe results). Results aren't kept across a restart. The stand-in Claude answers a triage batch. The page's three buttons; c3 tui's kinds 4 and 5 under "Start a loop", "Start a Ralph loop…", "Triage tickets…" (" ;; " between tickets) and "Ticket triage results". Server checks (with the page), c3 tui's TUI check, and the desktop suite.

## Round 88: a triage's fix batch and GitHub labels, beyond the desktop (written during v3.06's checks, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Round 87 left
two of the desktop's triage actions (ui/triage_results): "Fix the selected (a task batch)": each chosen ticket a task
("Fix ticket 12: title", its triage notes, the ticket's own text, "Fix it, add or update a test, and commit with a
message that references the ticket."), two at a time, each in its own worktree when the project is a repository; and
"Label them on GitHub…" (after a question): `gh issue edit <id> --add-label <type> --add-label <priority>` for each,
"Labelled N of M issues on GitHub." c3code-server has task batches (roadmap 3h) and gh; it needs the two actions.

**142. A triage's fix batch and GitHub labels, beyond the desktop (S).** c3code-server: `POST /api/loops/triage/fix`
{id, tickets} (the owner's, as batches are: refused while a batch runs; "Fixing N tickets: a task batch, two at a time,
each in its own worktree." said) and `POST /api/loops/triage/label` {id, tickets} (the owner's; GitHub's issue numbers
only, others counted as not labelled; on a worker; "Labelled N of M issues on GitHub." said, an error unless all).
The remote page: "Fix the selected" and "Label them on GitHub…" (asked twice) in the triage's results. c3 tui: "Fix
triaged tickets…" and "Label triaged tickets on GitHub…" in Ctrl+K (their ids, or "all"). Server checks (the stand-in
gh, its edits logged; with the page) and c3 tui's TUI check. It ships whole at v3.07.

*142 done at v3.07.* c3code-server: `POST /api/loops/triage/fix` (the desktop's task for each chosen result, with the ticket's own text found by its "#id "; a new task batch, two at a time, worktrees when the project is a repository; refused while one runs) and `POST /api/loops/triage/label` (on a worker: `gh issue edit N --add-label type --add-label priority` for each GitHub issue number, others not labelled; "Labelled N of M issues on GitHub.", an error unless all). Both the owner's. The page's "Fix the selected (a task batch)" and "Label them on GitHub…" (asked twice); c3 tui's two commands (asking_note 34, 35; ids or "all"). Server checks (the stand-in gh's edits; the batch's tasks as the agent got them) and c3 tui's TUI check, and the desktop suite.

## Round 89: reviewing the changes on the remote page (written during v3.07's checks, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Looking at
the remote page beside c3 tui this time, rather than the desktop: c3code-server has what a review needs (`/api/changes`,
`/api/diff`, `/api/explain`, `/api/revert`, `/api/commit/draft`, `/api/commit` with commit, push and pull request), and
c3 tui uses all of it (Ctrl+E), but the remote page uses none: from a phone you see what the agent said, never what it
changed, and can't commit it. The desktop's review (ui/review) and c3 tui's are the model: the files with their status
and counts, a file's diff, "What changed" (work/explain: nothing invented), Revert a file, and the commit message
(drafted) with Commit, Commit and push, and a pull request.

**143. Reviewing the changes on the remote page (M).** The page: "Review changes" in a thread: its changed files (status,
+/−, binary and new files said), one picked shows its diff (added and removed lines coloured, as the replay's); "What
changed" (the explanation, as Markdown); "Revert this file…" (asked twice; a new file's removal said as such); the
commit message (drafted on asking) and Commit, Commit and push, Open a pull request (the project's before-commit command
applies, roadmap 135). Nothing new on the server. Server checks with the page (a repository with an edit and a new file:
both listed, a diff shown, one reverted, the explanation, a commit made). It ships whole at v3.08.

*143 done at v3.08.* The remote page's "Review changes" (chShow): `/api/changes` (not a repository: said), the first file's diff from `/api/diff` (lines coloured as the replay's), "What changed" from `/api/explain` rendered as Markdown, "Revert this file…" or "Remove this new file…" asked twice through `/api/revert`, "Draft a message" from `/api/commit/draft`, and Commit, Commit and push, Open a pull request through `/api/commit`'s actions (what happens said in the thread; the project's before-commit command applies). A server check with the page, the TUI checks, and the desktop suite.

## Round 90: loops on the remote page (written during v3.08's checks, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Going on with
what c3 tui does on c3code-server that the remote page doesn't (round 89's comparison of the two clients' calls): the
board and task batches, loops, races, comments and handoffs, rewinding, project memory, plugins, agent teams and
traces. Loops first: since round 87 the page starts Ralph loops and triages, but it can't show a loop, pause it or
stop it, and can't start the other kinds, so a loop started from a phone runs out of reach. c3 tui's Loops (`GET
/api/loops`, `POST /api/loops/pause` (pause, resume, the plan approved), `POST /api/loops/stop`, a goal's report) is
the model.

**144. Loops on the remote page (S).** The page: "Loops" in a thread: its loops, newest first (kind, state, UPER's stage,
the iteration, a triage's count, why it stopped); Pause, Resume (or "Approve the plan" for UPER's plan), Stop (asked
twice), a goal's report (Markdown) and a triage's results; and "Start a loop": custom, Understand → Plan → Execute →
Reflect, QA (its test command), the spec, a goal (its name), with the iteration limit. Nothing new on the server. Server
checks with the page (a loop started, paused, resumed, stopped; a goal's report). It ships whole at v3.09.

*144 done at v3.09.* The remote page's "Loops" (loopsShow): `GET /api/loops`, this thread's, newest first; Pause and Resume through `/api/loops/pause` ("Approve the plan" when UPER waits at Plan review), Stop asked twice through `/api/loops/stop`, a goal's report from `/api/loops/report` as Markdown, a triage's results (triShow); "Start a loop" posting `/api/loops` with the kind, the goal (none for the spec), QA's check, a goal's name, the iteration limit. A server check with the page, the TUI checks, and the desktop suite.

## Round 91: the board and task batches on the remote page (written during v2.97's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Going on with
round 90's list of what c3 tui does on c3code-server that the remote page doesn't: the board and task batches next.
c3code-server has them all, owner only (`GET /api/board` with `project`, the cards by column with the batch's counts;
`POST /api/backlog`, `/api/backlog/edit`, `/api/backlog/remove`; `POST /api/board/move` {kind, index or id, col,
agent}, a backlog card moved to Working started as a thread, in its own worktree in git; `POST /api/batch`
{tasks, folder or id, agent, parallel, worktrees}, `/api/batch/stop`, `/api/batch/resume`), and c3 tui's board
(Ctrl+B) uses them, but the remote page uses none: from a phone you can't see the board, add to the backlog or start a
batch. c3 tui's board and the desktop's (ui/board) are the model.

**145. The board and task batches on the remote page (M).** The page: "Board" in the menu (owner only): its columns
(Backlog, Queued, Working, Needs you, Review, Done) with their cards, this thread's project or all projects; a backlog card
added (the task; this thread's project), edited, removed (asked twice); a card moved by picking its column (the
server's refusals said; a backlog card started: "Started: thread N", and the thread opened); a thread's card opens the
thread; "Start a task batch": the tasks (one a line), the agent, how many at a time, each in its own worktree (git);
the batch's counts (queued, running, done, failed) with Stop and Resume. Nothing new on the server. Server checks with
the page (a card added, edited, moved to Working and started, one removed; a batch of two started, its counts, stopped). It ships whole at v3.10.

*145 done at v3.10.* The remote page's "Board" (boardView, owner only): `GET /api/board` (with `project` from its picker), the six columns and their cards; a backlog card added (`POST /api/backlog`, the folder given), edited, removed asked twice; a card moved by picking its column through `/api/board/move` (a started backlog card's thread opened; the server's refusals said); "Task batch" posting `/api/batch` (tasks, agent, parallel, worktrees), its counts, Stop asked twice, Resume when held. On the way: `/api/board/move` gives the started thread's id even when it's thread 1. A server check with the page, the TUI checks, and the desktop suite.

## Round 92: races on the remote page (written during v2.98's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Going on with
round 90's list: races next. c3code-server has them, owner only (`POST /api/races` {id, task, agents}: two to
MAX_RACERS agents, each attempt a thread in its own worktree of the thread's repository; `GET /api/races`, newest first,
each attempt's agent, state, files, lines added and removed, seconds and cost, the judge's pick and why;
`POST /api/races/judge`, `/api/races/pick` {race, attempt, discard_others}, `/api/races/resume`), and c3 tui's Races
(Ctrl+K) uses them, but the remote page only resumes an interrupted race: from a phone you can't start one, see how
the attempts compare, ask the judge or keep one. c3 tui's races and the desktop's (ui/race) are the model.

**146. Races on the remote page (S).** The page (owner only): "Race agents on a task…" in a thread: the task and the
agents (two or more, ticked); "Races": each race, newest first, its task and attempts (agent, state, files and +/−,
time, cost), each attempt's thread opened; "Ask the judge" (said while it reads), its pick and why; "Keep this one"
(its worktree merged; the others discarded, or left, as ticked); Resume for an interrupted race. Nothing new on the
server. Server checks with the page (a race of two started from the page, both done, the judge asked, one kept, the
other discarded). It ships whole at v3.11.

*146 done at v3.11.* The remote page's "Race agents on a task…" (raceAsk: the task, the agents ticked, `POST /api/races` with the thread's id) and "Races" (racesShow: `GET /api/races`, refreshed while an attempt works or the judge reads, the latest answer winning; `/api/races/judge`; `/api/races/pick` asked twice with discard_others as ticked; `/api/races/resume`), both for the owner. A server check with the page (Codex's request allowed as from its thread), the TUI checks, and the desktop suite.

## Round 93: sharing and comments on the remote page (written during v2.98's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Going on with
round 90's list: comments and handoffs next, and sharing with them, since a comment needs someone to share with.
c3code-server has the team (work/share_core): `GET /api/people`, `POST /api/people/add` {name} (their token and link,
shown once), `/api/people/remove`, all owner only; `POST /api/share` {id, level} (private, watch, comment, approve,
control), the thread's owner only; `POST /api/comment` {id, text}, for whoever may comment; `POST /api/comment/send`
{id} (the last comment to the agent), for whoever may send; and each thread says who owns it, how it's shared and what
you may do (`can`). c3 tui has them all in Ctrl+K. The remote page shows the comments in the conversation but can do
none of it: a teammate sent the page's link can't comment, and the owner can't share a thread or add anyone from a
phone. Handoffs, the other half, are round 94's.

**147. Sharing and comments on the remote page (S).** The page: "Share…" in a thread (its owner): the five levels in
the desktop's words, the current one chosen; "Comment…" (whoever may comment: in the thread, not to the agent, said as
such); "Pass the last comment to the agent" (whoever may send); "People" at the top (the server's owner): who has a
link, a teammate added (their link shown once, to copy: it isn't kept anywhere you can see again), one removed (asked
twice: their link stops working). Nothing new on the server. Server checks with the page (a teammate added, a thread
shared with them to comment; they comment from their link and can't send; the owner passes it on; the teammate removed
and their link refused). It ships whole at v3.12.

*147 done at v3.12.* The remote page's "Share…" (shareShow, when `can.share`: `POST /api/share`), "Comment…" (commentShow, when `can.comment`: `POST /api/comment`), "Pass the last comment to the agent" (when `can.send`: `POST /api/comment/send`), and "People" (peopleView, owner only: `GET /api/people`, `/api/people/add` with the link built from the page's own address and shown once, `/api/people/remove` asked twice). A server check with the page and a teammate's page, the TUI checks, and the desktop suite.

## Round 94: handoffs on the remote page (written during v2.99's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Round 93's
other half: handoffs (work/handoff_core, roadmap 17). c3code-server has them: `POST /api/handoff` {id, for} (whoever
may comment: a read-only helper of the thread's agent writes its four parts, and the thread says so when it's done);
`GET /api/handoffs` (the ones you may read, newest first: title, author, for whom, when, its thread);
`/api/handoffs/get?h=` (its Markdown); `POST /api/handoffs/remove` {h} (its author or the server's owner). c3 tui has
them (Ctrl+K: "Write a handoff…", "Handoffs"); the remote page has none, so a teammate given a handoff on their link
can't read it there.

**148. Handoffs on the remote page (S).** The page: "Write a handoff…" in a thread (whoever may comment): for whom
(optional), "Being written…" said, and the thread's own line when it's done; "Handoffs" at the top, for everyone with a
link: each one you may read (title, author, for whom, the date), read as Markdown, its thread opened, taken out (its
author or the owner; asked twice). Nothing new on the server. Server checks with the page (one written for a teammate
from the page, listed and read on the teammate's link, taken out by the owner). It ships whole at v3.13.

*148 done at v3.13.* The remote page's "Write a handoff…" (hoAsk, when `can.comment`: `POST /api/handoff` with `for` when given) and "Handoffs" (hoView, for every link: `GET /api/handoffs`, `/api/handoffs/get` as Markdown, its thread opened, `/api/handoffs/remove` asked twice, offered to its author and the owner as `/api/me` says). A server check with the page and a teammate's page, the TUI checks, and the desktop suite.

## Round 95: rewind, undo and redo on the remote page (written during v2.99's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Going on with
round 90's list: rewinding next. c3code-server has it (`POST /api/rewind` {id, entry, files}: a new thread from before
that request, the files back from the checkpoint taken then, or Claude Code's own checkpoints when asked, roadmap 71b,
and the agent going on from its own session up to there, roadmap 67b; `GET /api/rewind_files` saying what happens to
the files first, Claude Code asked with a dry run; `POST /api/undo` and `/api/redo` for the last turn's files), and the
thread lists your requests. c3 tui has all of it (Ctrl+K: "Rewind to before…", Undo, Redo). The remote page only has
Undo inside the replay, and nothing says whether undo or redo is possible: the thread doesn't say.

**149. Rewind, undo and redo on the remote page (S).** The page: "Rewind to before…" in a thread (whoever may send): your
requests, newest first; one picked says what happens to the files (the server's words; Claude Code's own checkpoints
as a choice when it can); "Rewind" opens the new thread with that request back in the message box. "Undo the last
turn…" (asked twice) and "Redo" when they can be done. On the server, the thread says `undo` and `redo` when they can
(nothing else new). Server checks with the page (rewound to before the second request: the files then, a new thread,
the request in the box; another thread's turn undone and redone, the files each time). It ships whole at v3.14.

*149 done at v3.14.* The remote page's "Rewind to before…" (rwShow: the thread's `requests` newest first; `GET /api/rewind_files` asked again while Claude Code answers its dry run; `POST /api/rewind` with `files` when ticked; the new thread opened, its request in the message box), "Undo the last turn…" asked twice and "Redo" (`/api/undo`, `/api/redo`), shown from the thread's new `undo` and `redo`. The thread menu is drawn again when what you may do changes. A server check with the page, the TUI checks, and the desktop suite.

## Round 96: the spec, project memory and worktrees on the remote page (written during v2.99's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Going on with
round 90's list: project memory next, with the two other things c3 tui does in a thread that the page doesn't (round
89's comparison): the spec and a worktree's end. c3code-server has them: `GET /api/spec` (SPEC.md: there or not, done of
total, the next item), `POST /api/spec/create`, `/api/spec/next`; `POST /api/memory/search` {query} (the project's
earlier threads, best first, said in the thread) and `/api/memory/give` {from}; `POST /api/worktree/merge` and
`/api/worktree/discard`. c3 tui has all of them in Ctrl+K. The page has none, and a thread doesn't say it's in a
worktree, so the page couldn't offer the merge.

**150. The spec, project memory and worktrees on the remote page (S).** The page: "The spec" in a thread: SPEC.md's
progress (done of total, the next item) or "Create SPEC.md", and "Work on the next item"; "Search this project's past
threads…": the matches, best first, each opened, and "Give the agent what it found"; in a worktree, "Merge into the main
copy…" and "Discard this worktree…" (each asked twice; the server's words when it can't). On the server, the thread says
its worktree's `branch` (nothing else new). Server checks with the page (SPEC.md made, its next item sent; an earlier
thread found and given; a worktree thread merged, another discarded). It ships whole at v3.15.

*150 done at v3.15.* The remote page's "The spec" (specShow: `GET /api/spec`, `/api/spec/create`, `/api/spec/next`), "Search this project's past threads…" (memShow: `/api/memory/search`, each match opened or given with `/api/memory/give` {from}), and in a worktree "Merge into the main copy…" and "Discard this worktree…" (wtAct, asked twice: `/api/worktree/merge`, `/api/worktree/discard`), from the thread's new `branch`. A server check with the page, the TUI checks, and the desktop suite.

## Round 97: plugins on the remote page (written during v3.00's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Going on with
round 90's list: plugins next. c3code-server loads plugins from its data folder (work/plugins_core, roadmap 3j): `GET
/api/plugins` (each plugin, its version, whether it loaded and why not, whether it's trusted, its commands and when they
apply), `POST /api/plugins/reload` (owner only), `POST /api/plugins/run` {id, plugin, command, trust}: a plugin is code,
so its first run asks the owner for trust (409 with `needs_trust` and the question: what it runs, where), once per
version of its manifest; the output goes into the thread, or to the agent. c3 tui lists and runs them in Ctrl+K; the
remote page can't.

**151. Plugins on the remote page (S).** The page: "Plugin commands…" in a thread: each plugin with its version, its
commands (title and what it does), a broken one with why; Run; when trust is needed, its question in full with "Trust it
and run" for the server's owner (others are told the owner must trust it first); the output in the thread as before;
"Load the plugins again" for the owner. Nothing new on the server. Server checks with the page (the trust asked and
given, the output in the thread, the next command run without asking, the broken plugin's reason). It ships whole at
v3.16.

*151 done at v3.16.* The remote page's "Plugin commands…" (plugShow: `GET /api/plugins`; `POST /api/plugins/run`, its 409 with `needs_trust` shown as the question, "Trust it and run" posting `trust` for the owner as `/api/me` says; `/api/plugins/reload` for the owner). A server check with the page, the TUI checks, and the desktop suite.

## Round 98: agent teams on the remote page (written during v3.00's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Going on with
round 90's list: agent teams next (work/team_core, roadmap 18b). c3code-server has them, owner only: `POST
/api/team/plan` {goal, folder or id, agent, or your own plan} (a read-only planner writes the plan); `GET /api/team`
(the plan, or the team: each task's key, title, agent or racing agents, what it waits for, its state and thread, the
graph, a note); `POST /api/team/start` {plan, parallel}, `/stop`, `/resume`, `/finish` (merge what landed),
`/discard`. c3 tui has the team in Ctrl+K; the remote page has nothing, so a team started from c3 tui can't be watched
or stopped from a phone.

**152. Agent teams on the remote page (M).** The page: "Team" at the top (the server's owner): with none, the goal and
the repository (a thread's project picked, or a folder), "Plan it" (the planner said at work) or your own plan; a plan
read and changed in place, how many at a time, "Start the team", "Discard"; a team: its goal, status and note, the
graph, each task (key, title, agent, what it waits for, state; its thread opened), Stop, Resume, Finish (merge what
landed), Discard (asked twice), refreshed while it runs. Nothing new on the server. Server checks with the page (a goal
planned by the planner, the plan started, both tasks done and merged, the team discarded). It ships whole at v3.17.

*152 done at v3.17.* The remote page's "Team" (teamView, owner only): `POST /api/team/plan` with the goal and folder (or your own plan), `GET /api/team` refreshed while the planner works or the team runs, the plan edited and posted to `/api/team/start` with `parallel`; the tasks, the graph and the note; `/stop`, `/resume`, `/finish`, `/discard` asked twice. A server check with the page (the planner's plan, both tasks merged), the TUI checks, and the desktop suite.

## Round 99: trace settings on the remote page (written during v3.00's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). The last of
round 90's list: traces. The remote page shows the recorded turns (round 30's Traces) but none of the settings, which
c3code-server has, owner only: `GET/POST /api/traces` {record, content}; `GET/POST /api/trace_export` {folder, kind
(off, langfuse, langsmith, collector), region, url, public_key, project, headers, key (sealed with the machine's
keyring) or key_env, or inherit}, its status (sent, pending, the last error), `POST /api/trace_export/test`; `GET
/api/trace_local` (Langfuse, Jaeger, Phoenix on the server's machine: each one's guide), `POST /api/trace_local/check`
and `/use`. c3 tui has them all (Ctrl+K: Traces, Trace export, local tools); from a phone you could see that traces
weren't arriving but not change where they go.

**153. Trace settings on the remote page (S).** The page: "Trace settings…" in Traces: record turns, with their prompts
and replies; where they go, for everything or one project (its own, or as for everything), each kind with its fields
and the key (kept sealed, or an environment variable's name; never shown back), what's set now and how sending goes,
"Send a test trace"; each tracing tool on the server's machine with its guide, "Is it running?" and "Send traces there".
Nothing new on the server. Server checks with the page (content turned on; a collector set and its test said; a
project's own setting and back to everything's; Jaeger checked; everything as it was). It ships whole at v3.18.

*153 done at v3.18.* The remote page's "Trace settings…" in Traces (txShow): `/api/traces` {record, content}; `/api/trace_export` for everything or a folder (its own or `inherit`), each kind's fields only, `key` or `key_env` sent only when given; its status; `/api/trace_export/test`; `/api/trace_local` with each tool's guide, `/check` and `/use`. A server check with the page (the settings put back as they were after it), the TUI checks, and the desktop suite. Round 90's list of what c3 tui does on c3code-server that the page didn't is done.

## Round 100: local models on the remote page (written during v3.01's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Round 90's
list is done (v3.18); comparing the two clients' calls again for what's left, the biggest is local models
(work/local_models, roadmap 20b). c3code-server has them: `GET /api/local` (each endpoint, Ollama, LM Studio or
OpenAI-compatible: its address, whether it's on this network, whether it's running and the models it offers, asked
now), `POST /api/local/add` {name, kind, url, key, anthropic} and `/api/local/remove` (owner only), and `POST
/api/thread/model` {id, local, model} (a project's privacy policy can refuse a cloud model, said where you pick). c3 tui
has them all; the remote page can't see the endpoints or put a thread on one, and a thread doesn't say it's on one.
Rule packs, plain language and the rest come after, each a round of its own.

**154. Local models on the remote page (S).** The page: "Local models" at the top (the server's owner): each endpoint
(kind, address, "on this network" or not, running or not, its models); one added (name, kind, address, key, Claude
through its Anthropic-compatible API), one removed (asked twice; a default comes back as it was). In a thread: "Use a
local model…": the running endpoints' models, picked; "Back to the agent's own model"; the policy's refusal said. On
the server, the thread says its `local` endpoint (nothing else new). Server checks with the page (a stand-in Ollama
added, its models listed, a thread put on one and back, the endpoint removed). It ships whole at v3.19.

*154 done at v3.19.* The remote page's "Local" (lmView, owner only: `GET /api/local`, `/api/local/add`, `/api/local/remove` asked twice) and, in a thread, "Use a local model…" (lmUse: the running endpoints' models; `POST /api/thread/model` {local, model}, or both empty for the agent's own), from the thread's new `local`. A server check with the page and a stand-in Ollama, the TUI checks, and the desktop suite.

## Round 101: team packs on the remote page (written during v3.01's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Next in round
100's comparison: team packs (work/pack_core, roadmap 16b), a git repository with the team's rules (AGENTS.md),
plugins and MCP servers. c3code-server has them, owner only: `GET /api/packs` (each pack's version, source, what it
brings, how many projects took its rules; one fetched and waiting, with its description; the last update's message);
`POST /api/packs/fetch` {source}, `/accept`, `/reject`, `/update`, `/remove` {name}, `/rules` {id, name}. c3 tui has
them all in Ctrl+K; the remote page has none.

**155. Team packs on the remote page (S).** The page: "Packs" at the top (the server's owner): each pack (version,
source, what it brings, how many projects use its rules), "Look for newer versions" (said while it looks; what changed
said), Remove (asked twice: its rules leave the projects that took them); "Add a team pack": its git address or folder,
fetched, what it brings and its description read before "Add it" or "Don't add it". In a thread: "Take a team pack's
rules here" (the server's words). Nothing new on the server. Server checks with the page (a pack fetched, read, added;
its rules taken in a thread's project; a newer version found; removed). It ships whole at v3.20.

*155 done at v3.20.* The remote page's "Packs" (pkView, owner only: `GET /api/packs`, refreshed while it looks for newer versions; `/api/packs/fetch` then `/accept` or `/reject` with what it brings shown; `/update`; `/remove` asked twice) and, in a thread, "Take a team pack's rules here" (`/api/packs/rules`). A server check with the page, the TUI checks, and the desktop suite.

## Round 102: plain language on the remote page (written during v3.01's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Next in round
100's comparison: the plain-language mode (work/plain_lang, the checker work/ste_check, trials work/plain_trial; roadmap
27). c3code-server has it: `GET/POST /api/plain` {id, level, scope} (a thread's own level or its project's, kept in
.c3code/language.json; what's in force, its rules, the last reply's score); `POST /api/plain/check` {id} (the last
reply's score and each marked sentence with its rules); `POST /api/plain/trial` {id, text, level} and `GET
/api/plain/trial?trial=` (the same task twice, the mode off and on, in worktrees; its report); the owner's `GET/POST
/api/plain/settings` {handback, dictionary}. c3 tui has them all in Ctrl+K. The remote page has only "Sharpen" and
"Tighten to plain language" beside Send and a held trial's "Go on": it can't see or set the mode, check a reply or
start a trial.

**156. Plain language on the remote page (S).** The page: "Plain language…" in a thread: what's in force (the thread's
own level, or as its project; the project's; what the level means; the last reply's score), set for this thread (off,
light, standard, strict, or as the project) or for the project (the server's words: commit .c3code/language.json);
"Check the last reply": the score, the sentences, each marked one with what's wrong; "Try it on a task…" (the task, the
level): its two threads named, then "The trial's report" when it's done; the server's owner: "Hand back the worst
sentences" on or off, a dictionary (a file on the server, its word count; none). Nothing new on the server. Server
checks with the page (a thread's level set and back to the project's; the project's set; a reply checked; a trial
started and its threads; hand back turned on and off). It ships whole at v3.21.

*156 done at v3.21.* The remote page's "Plain language…" in a thread (plShow: `GET/POST /api/plain` for the thread's level or, with scope, the project's; `POST /api/plain/check` {id}, its marked sentences listed; `POST /api/plain/trial` then `GET /api/plain/trial?trial=`, polled while it runs, its report and a button for each side; the owner's `GET/POST /api/plain/settings`, hand back and a dictionary). Fixed with it: work/ste_check looped for ever on a hyphen or an apostrophe standing alone (a word trimmed to nothing; since v1.41), found by its server check; a unit test. A server check with the page, the TUI checks, and the desktop suite.

## Round 103: the outline and taking over on the remote page (written during v3.01's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). What's left of
round 100's comparison, checked call by call against the page (its loops' Pause, Resume and Stop are there, built from
the action's name; "/btw" and "/status" go through Send): `GET /api/outline?id=` (work/outline, roadmap 9: each
request and what came of it, as Markdown), which c3 tui shows in its document view (Ctrl+K: "Outline"), and `POST
/api/takeover` {id, folder, agent} (roadmap 18b: a desktop's published thread goes on as a thread on the server, the
agent given what happened so far; the desktop's thread says who took it and where), which c3 tui asks the folder for.
The remote page has neither: from a phone you can watch a teammate's desktop thread but not carry it on. The agents'
sign-ins and limits (`/api/agent_health`) come after, a round of their own.

**157. The outline and taking over a desktop's thread on the remote page (S).** The page: "Outline" in a thread: each
request and what came of it (the server's Markdown), closed again. In a desktop's published thread (whoever may send
in it): "Continue it here…": the project's folder on the server and the agent (Claude Code first), then the new thread
opened; the server's refusal said (not a desktop's thread; no such folder). Nothing new on the server. Server checks
with the page (an outline read; a mirror taken over into a folder, the new thread opened with what happened so far,
the mirror saying who took it; a folder that isn't there refused). It ships whole at v3.22.

*157 done at v3.22.* The remote page's "Outline" in a thread (olShow: `GET /api/outline?id=`, its Markdown) and, in a desktop's published thread, "Continue it here…" (toShow: the folder and the agent, the desktop's first; `POST /api/takeover`, its refusal said, the new thread opened). A server check with the page, the TUI checks, and the desktop suite.

## Round 104: a goal's checkpoints and the agents' limits on the remote page (written during v3.02's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Every server
call checked against the page once more; two the page doesn't make. `POST /api/loops/back` {loop, checkpoint} (roadmap
86: a goal, stopped or paused, back at one of its checkpoints, what came after dropped; the desktop has it): the page's
Loops shows a goal's report but can't go back, and the goal's JSON gives only how many checkpoints there are, not
which. `GET/POST /api/agent_health` (roadmaps 32 and 42b: Claude Code's sign-in, checked again on POST; every limit an
agent has warned of or reached): the page's home says a sign-in that is ending and a limit reached (from `/api/me`),
but not a limit an agent has warned of, and can't ask again. The desktop's and c3 tui's other commands are all on the
page now.

**158. A goal's checkpoints and the agents' limits on the remote page (S).** The server: a goal's JSON lists its
checkpoints (`checkpoint_list`: its number, the turn, the commit, the checks passed of how many, what it was). The
page: in Loops, a goal that isn't running shows its checkpoints, each with "Go back here" (asked twice: what came after
it is dropped, the goal's thread says so; then resume to go on); on the home, each limit an agent has warned of or
reached (the agent's words) and "Check the sign-in again" (the server asks Claude Code now). Server checks (the list;
with the page: a goal gone back to checkpoint 1, its list and its thread; a limit warned of shown on the home). It ships
whole at v3.23.

*158 done at v3.23.* c3code-server: a goal's JSON has `checkpoint_list` (n, turn, sha, passed, total, text). The remote page's Loops: a goal not running lists them, "Go back here" asked twice (`POST /api/loops/back`); the home: the limits warned of (`GET /api/agent_health`) and "Check the sign-in again" beside an ending sign-in (`POST /api/agent_health`, the home again after 3 s). Server checks (the list; with the page), the TUI checks, and the desktop suite.

## Round 105: c3 tui catches up with the remote page (written during v3.02's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). With the remote
page level with c3code-server (round 104), the other client: every call the server answers, against those c3 tui's
client makes (src/client/engine_http.c). What c3 tui can't do that the page can: merge a worktree thread into its
project or discard it (`/api/worktree/merge`, `/discard`; the page's since v3.15); list the server's people and remove
one (`GET /api/people`, `/api/people/remove`; v3.12); remove a handoff (`/api/handoffs/remove`; v3.13); add or remove a
local model endpoint (`/api/local/add`, `/remove`; v3.19; c3 tui's "Local models" tells you to POST it yourself); go on
with what a restart held (`/api/held`); go back to a goal's checkpoint (`/api/loops/back`); a limit an agent warned of
(`/api/agent_health`); edit a backlog card (`/api/backlog/edit`). Two steps: the first four, then the rest (round 106).

**159. c3 tui catches up (1) (M).** c3 tui's Ctrl+K: "Merge this worktree into its project" and "Discard this
worktree…" (each asked first, the server's words after); "People on this server…" (the owner's: each name; one chosen,
"Remove them? Their link stops working."); "Remove a handoff…" (the handoffs; one chosen, asked); "Local models: add an
endpoint…" (its name, kind and address on one line, a key after if it needs one) and "Local models: remove an
endpoint…" (the endpoints; one chosen, asked). The engine gets one general call (a path and its JSON, the server's
words back) and the people's names. Nothing new on the server. TUI checks (a worktree thread merged; a person added and
removed; a handoff written and removed; an endpoint added and removed). It ships whole at v3.24.

*159 done at v3.24.* c3 tui: the engine's `act` (a POST of a path and its JSON; the server's "said" or "message", or its error) and `people`; one question then one call (`yn_ask`) for "Merge this worktree into its project", "Discard this worktree…", "People on this server…" (removed), "Remove a handoff…" and "Local models: remove an endpoint…"; "Local models: add an endpoint…" asks one line. A TUI check, the server checks, and the desktop suite.

## Round 106: c3 tui catches up, the rest (written during v3.02's desktop suite, before its work)

Research on 7 December 2026. Neither agent has a new release (npm: Claude Code 2.1.337, Codex 0.174.0). Round 105's
list, the rest, looked at closer: what a restart held c3 tui already goes on with (a race's "g" in Races, a trial's
question), so `/api/held` isn't needed. Left: going back to a goal's checkpoint (`/api/loops/back`, the server's
`checkpoint_list` since v3.23); the usage limits agents have warned of and checking Claude Code's sign-in again (`GET`
and `POST /api/agent_health`; c3 tui says only `/api/me`'s notice and a limit reached); editing a backlog card
(`/api/backlog/edit`; c3 tui adds and removes).

**160. c3 tui catches up (2) (S).** c3 tui: in Loops, "b" on a goal that isn't running lists its checkpoints (the
turn, the commit, the checks, what it was); one chosen, asked ("What came after it is dropped."), then the server's
words. Ctrl+K "Usage limits and sign-in": Claude Code's sign-in as the server sees it and each limit warned of or
reached, in the document view, the sign-in checked again first. On the board, "e" on a backlog card: its text, to
change. Nothing new on the server. TUI checks (a goal back at checkpoint 1; the limits shown; a card edited). It ships
whole at v3.25.

*160 done at v3.25.* c3 tui: the engine's `goal_checkpoints` (from `/api/loops`' `checkpoint_list`) and `health` (`POST /api/agent_health`, as Markdown); Loops' "b" (a palette of the checkpoints, then asked, `/api/loops/back`); Ctrl+K "Usage limits and sign-in" in the document view; the board's "e" (`/api/backlog/edit`). A TUI check, the server checks, and the desktop suite.

## Round 107: Codex 0.175 and its -c (written during v3.02's desktop suite, before its work)

Research on 9 December 2026. Claude Code 2.1.339, 2.1.340 and 2.1.341 (npm; "latest" still 2.1.337): managed
settings (a locked effort level, Google sign-in for Vertex organizations, a gateway that refuses clients without the
organization's settings), accept-edits mode asking before every `mv`, Haiku 5.5 in `/model` on Bedrock, Vertex and
Foundry, `/background` and `/fork` in Code Mode, a prompt before a conversation goes on under another account,
`/plugin install <git address>`: nothing c3code drives changes (its approvals already take whatever Claude Code asks).
Codex 0.175.0 (9 December): `codex exec --cloud`, `/diff` across the worktree, `tui.max_conversation_width`, rate
limits of custom model providers in `/status`, plugins' hooks; the app-server streams provisional text from
`thread/sample` and reports custom providers' spending; `codex cloud` and `codex apply` removed. And: `-c` and
`--config` are deprecated and limited to legacy configuration keys; any other key is refused ("unknown configuration
field `…` for -c/--config. Use a dedicated flag or set the key in config.toml", in the release's own text). c3code
gives Codex `-c` overrides in two places: a project's sandbox policy (`sandbox_mode`,
`sandbox_workspace_write.network_access`, work/sandbox_policy) and a local model (`model_provider`,
`model_providers.c3local.*`, `model`, work/local_models). Those keys are Codex's oldest, so they should be on the
legacy list, but the list isn't published and c3code can't run Codex here to see. Its MCP servers and other
repositories already go in `thread/start`'s `config` (roadmaps 78 and 100), which isn't `-c`. So: the rest goes there
too.

**161. Codex without -c (M).** work/sandbox_policy: Codex's sandbox as `thread/start`'s `sandbox` and its network
setting in its `config`, not as arguments. work/local_models: a local model's provider and model in `thread/start`'s
`config` (and `model`), its key in the environment as before. engine/turn and the desktop's Codex provider pass them;
c3code-server too. Unit tests (the plans' JSON), the regression tests for the sandbox and local models (what Codex was
started with and what `thread/start` carried), server checks, the TUI checks and the desktop suite. It ships whole at
v3.26.

*161 done at v3.26.* work/sandbox_policy: Codex's plan is `cx_sandbox` and `cx_config` (its network), no arguments; work/local_models: Codex's provider as `cx_config` (JSON, built with cJSON: no TOML quoting) and `cx_model`. engine/agent_cmd: `codex_config_ex` (extra members merged, an object into an object) and `codex_extra_join`; engine/turn: `TurnOpts.cx_extra`. The desktop (agent_start keeps them on the thread for its Codex engine's options) and c3code-server (its turn options) pass the policy's sandbox, not over a read-only mode or Plan mode, and a local model's. tests/regress/run_all.sh: a watchdog stops a test after 20 minutes, a failure said. Unit tests, the regression tests for the sandbox and local models (thread/start's sandbox and config; nothing on the command line), server checks, the TUI checks and the desktop suite.

## Round 108: the parsers fuzzed (written during v3.02's desktop suite, before its work)

Why now: v3.21's server check found that work/ste_check, the plain-language checker, looped for ever on a hyphen or an
apostrophe standing alone ("a - b", "after: -") and had since v1.41: a word trimmed of its trailing hyphens to nothing
left the scan where it was. c3code-server, or the desktop app, stopped answering; under a full check run two such
servers, left spinning, starved the build machine so that a desktop suite waited an hour and forty minutes on a test
that passes in a minute. Nothing tested the parsers with input nobody thought of. So, a search of them all: what
reads text an agent or a person wrote (the checker, work/spec_parse, work/triage_parse, work/recipe_parse,
work/project_notes, work/race_core's verdict, text/md_html, text/lexer) and what reads the agents' streams
(providers/claude_stream, codex_rpc, acp_rpc). Run by hand first, on 80,000 random texts and 90,000 broken stream lines
under AddressSanitizer and UndefinedBehaviorSanitizer: nothing else hangs or crashes. Kept as a test, so it stays so.

**162. The parsers fuzzed (S).** tests/fuzz/fuzz_text.c: random text from tricky pieces (a lone hyphen, list marks,
fences, UTF-8 and bytes that aren't, URLs, the agents' own words) through each text parser, every level of the
checker. tests/fuzz/fuzz_stream.c: the lines the agents send (tests/fuzz/stream_lines.txt, taken from the unit tests),
each changed a few ways, through `cs_parse`, `cx_parse` and `ac_parse`. Both under the sanitizers, three fixed seeds
(a failure repeats), a call that takes 2 seconds counted as a hang and said with its input. `make fuzz`, which `make
test` runs first (about 10 seconds). It finds v3.21's bug in the checker as it was. It ships whole at v3.27.

*162 done at v3.27.* tests/fuzz/fuzz_text.c and fuzz_stream.c (with stream_lines.txt, 552 lines from the unit tests), the Makefile's `fuzz` (the sanitizers, three seeds of 3,000 each), which `test` depends on. Checked against v3.20's work/ste_check: it reports the hang with its input. Unit tests, the server and TUI checks, and the desktop suite.

## Round 109: another account's conversation (written during v3.02's desktop suite, before its work)

Research on 9 December 2026: Claude Code 2.1.340 and 2.1.341's notes in full (code.claude.com's changelog), for what
changes `claude -p`, which c3code drives. 2.1.341: "`claude -p` stops before continuing another account's or API
key's session (rolling out). Use `--allow-account-switch` or `CLAUDE_CODE_DISABLE_ACCOUNT_DIALOG=1` to let it
continue." c3code resumes a thread's conversation with `--resume` whenever Claude Code starts again (after a restart,
a mode or model that needs one, an idle exit); someone who signs in to another account (a work one and a personal one,
or an API key) and goes back to a thread gets a turn that doesn't start, and nothing tells them why or what to do. The
notes don't give the words or the reason it reports; c3code asks for start failures as results
(`CLAUDE_CODE_STARTUP_FAILURE_RESULTS`, roadmap 84), so it is known by its `startup_failure_reason` (one naming an
account) or by its words naming `--allow-account-switch`. The others in these releases that touch `-p`: an unchecked
auto-mode action ends a run with an error (c3code says those already: roadmap 106); accept-edits mode asks before
every `mv` (c3code's approvals take it); `--allowedTools` with a bare `*` refused (c3code passes none); sandboxed
commands no longer read saved SSH and cloud logins (said by Claude Code's own error).

**163. Another account's conversation (S).** work/agent_health: such a result is `AR_ACCOUNT` (and a start failure),
with the fix in c3code's words: started under another account or API key; send again to go on with it under this
one, or start a new thread. The engine's sink says it (`account_switch`); the desktop (from the result) and
c3code-server keep it on the thread, and the next start of Claude Code there passes `--allow-account-switch` once:
sending again, having read why, is the answer. engine/agent_cmd: `allow_switch` (only when resuming). The stand-in
Claude refuses to resume without the flag when its folder says so. Unit tests (the result, by its reason and by its
words; the command line), a regression test (the desktop: refused, said; sent again, gone on with it), server checks
(the same on c3code-server), the TUI checks and the desktop suite. It ships whole at v3.28.

*163 done at v3.28.* work/agent_health: `AR_ACCOUNT` (a `startup_failure_reason` naming an account, or words naming --allow-account-switch) and its fix; engine/turn: `TurnSink.account_switch`; the desktop (providers/claude.c, from the result) and c3code-server (`sk_account_switch`) keep `allow_switch` on the thread, and agent_start passes it once (engine/agent_cmd: after `--resume` only). The stand-in Claude's `account_switch` start failure. Unit tests, t163_account_switch, server checks, the TUI checks and the desktop suite.

## Round 110: the server's requests fuzzed (written during v3.05's desktop suite, before its work)

Research on 10 December 2026. Neither agent has a release since round 109's (Claude Code 2.1.341; Codex 0.175.0,
0.176.0 in alpha); what 2.1.339 to 2.1.341 and Codex 0.175.0 change for a host, rounds 107 and 109 took up. So this
round follows round 108 from the parsers to the other input c3code doesn't control: what reaches c3code-server. Its
port is open to anyone who can reach it (core/http's `http_parse` reads a request before the token is checked), and
every API call takes JSON from anyone holding a link, the owner's or a teammate's (round 11a), where one bad body that
stopped the server would stop every thread on it. Tried by hand first: `http_parse`, the query string and URL decoding
on 1.2 million random requests and their every prefix (a read can stop anywhere), each in a buffer exactly its size,
under AddressSanitizer and UndefinedBehaviorSanitizer; and, against c3code-server built with both, each of its 180 API
calls given bodies and queries of every wrong shape (no body, broken JSON, an array or a number for an object, each
field it reads as a number, a string 5,000 long, an array, an object, null, a thread that doesn't exist, a path
outside), 10,000 requests in all on two seeds. Nothing crashes, hangs or reads out of bounds. Kept as tests, so it
stays so as calls are added.

**164. The server's requests fuzzed (S).** tests/fuzz/fuzz_http.c: requests built from tricky pieces (methods, paths
and queries too long, `%` cut short, NUL bytes, header names in any case, a length that's negative, huge or past the
body, no blank line), each cut at every length, through `http_parse`, then `http_query_get`, `http_url_decode` and
`http_token_equal` on what it read, a body outside what was read counted as a failure; in `make fuzz`, three fixed
seeds. tests/server/probe_api.py: every API call the server has (read from server.c, so a new one is covered), with
bodies and queries of every wrong shape; after each, the server must still answer; a failure names the request. A
block of the server check. It ships whole at v3.29.

*164 done at v3.29.* tests/fuzz/fuzz_http.c (`http_parse` on random requests and every prefix of each, each in a buffer its own size; the query read and decoded; the token compared) in `make fuzz`, three seeds, about 1.2 million inputs in 3 seconds. tests/server/probe_api.py: the server's API calls read from server.c (178 now), each given ten bodies of the wrong shape, ten objects with the fields the server reads set to the wrong types, four queries, and 300 broken requests sent before any token, the server asked after each (about 4,600 requests, two minutes); the server check's last block. Nothing found. Unit tests, the TUI checks and the desktop suite.

## Round 111: an agent that can't be run (written during v3.27's desktop suite, before its work)

Research on 11 December 2026. Claude Code 2.1.345 and 2.1.346 (code.claude.com's changelog), Codex 0.176.1, 0.177.0
and 0.177.1 (11 December). For `claude -p`, which c3code drives: 2.1.345 gives tool, permission and Stop hooks the
model and the context window's size (c3code reads hook events, not their input); `claude login` and `logout` point to
`claude auth login` (c3code already says that one); auto mode ignores approvals from skills' hooks. 2.1.346: `-p` with
text or JSON output exits 1 when a skill or custom command can't build its prompt (c3code uses stream-json); commands
with a timeout over 10 minutes no longer stopped early; and "when npm skips Claude Code's install script, the error now
gives the command that fixes it, and `claude` exits with status 126". npm 12 skips packages' install scripts unless
they're allowed, so someone who installs or updates Claude Code with it gets a `claude` that won't start; c3code says
"Claude failed to start (exit code 126)" with Claude Code's own words, but nothing of what 126 means. A shell gives the
same status for a file it found but can't run, the other way an agent ends up there. Codex 0.177: telemetry through a
managed gateway, the "never" approval warning kept when the network is restricted, sandbox protection of workspace
metadata kept when resuming workers: nothing c3code drives changes.

**165. An agent that can't be run (S).** work/agent_health: `agent_exit_hint` knows exit code 126: the agent is
installed but couldn't run, because its install didn't finish (npm 12 can skip that step) or its file can't be run; do
what its message says (it gives the command), or install it again, then send again. The desktop and c3code-server say
it under the failure as they say the others (roadmap 32). The stand-in Claude takes the exit code of a failed start.
Unit tests (the hint, by the code; not for another code), a server check (a start that fails with 126: said, with the
fix), the TUI checks and the desktop suite. It ships whole at v3.30.

*165 done at v3.30.* work/agent_health: `agent_exit_hint` says exit code 126 (installed but couldn't run: an install npm 12 left unfinished, or a file that can't be run; do what its message says, or install it again); the desktop says it before its guesses from the words (a message naming a login), c3code-server under the failure. The stand-in Claude's `FAKE_FAIL_CODE`. Unit tests (126 with words and without; another code), a server check (a start that fails with 126), the TUI checks and the desktop suite. (In its desktop suite t143 once missed the next turn's count within its 9 seconds, the first time in 31 runs and nothing v3.30 touched; alone it passed three times of three.)

## Round 112: findings, one shape for every review (written before its work)

The first of the review and pull request rounds (the project board has them: R112 to R118, features 166 to 183).
c3code's reviews (cross-agent, the review gate, pull requests) answer in prose, which can't be sorted, fixed one at a
time or followed from one review to the next. So a finding gets a shape first, and the rest builds on it.

**166. Structured findings (M).** work/review_findings (portable): a finding (file and lines, severity, category, title,
explanation, a replacement, what to ask an agent, a state), the reviewer's prompt, its reply read into findings, saving
them. A reply that doesn't fit is kept as text, so nothing is lost; a path outside the repository isn't a finding. Unit
tests and make fuzz. The core first (166a), the desktop's list and diff next (166b), then c3code-server, the remote page
and c3 tui (166c).

*166a done at v3.31.* *166b done at v3.32.* *166c done at v3.33.*

## Rules against drift

1. The plan of record is the order. To change it, write the change and its reason here first, then start the work.
2. No step starts while what it needs is open.
3. Every release updates the status table, and its changelog entry names the step it completes.
4. "In slices" or "partly done" always lists what's left, by name.
5. Each feature ships when its tests pass, as before: unit tests for the portable parts, a regression test for each
   feature, screenshots or screen buffers for anything visual; and the whole desktop suite before every release that
   changes the desktop app. *Changed at v1.76, by the owner's decision (26 November 2026):* a release that changes
   nothing the desktop app is built from or tested with (only c3code-server, the remote page, c3 tui, their tests and
   the docs) ships on the unit tests, the layering and portability checks, the server checks and the TUI checks, with
   no desktop suite. Why: a desktop suite takes about 1.5 hours on the build machine and can't share it, and for
   such a release it tests the same desktop app as the release before. How it's decided: the release's files are
   compared with the release before's; if any file the desktop build or the desktop tests use changed (src/ outside
   src/server, src/client and src/tui; tests/regress; the fakes; the Makefile), the desktop suite runs.
