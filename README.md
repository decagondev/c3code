# c3code

A native Win32 front-end for Claude Code and Codex, written in C.

v3.33: A review's findings on the remote page and c3 tui (round 112,
feature 166 slice 166c; plan of record step 169). Feature 166 is done.
- c3code-server asks its cross-agent reviews and review gate for
  findings, keeps them with the thread, and sends feedback back as
  a list.
- The remote page's Review changes lists them, filtered, each on its
  highlighted line, with Resolve, Dismiss and Reopen.
- c3 tui: f in the review (or Ctrl+K > Review findings) lists them;
  d, s and o dismiss, resolve and reopen the one shown.
- GET and POST /api/findings; /api/diff takes &line= and says which
  row shows it.

v3.32: A review's findings on the desktop (round 112, feature 166
slice 166b; plan of record step 168). Feature 166 is in slices.
- Review changes lists a thread's findings under its files, most
  severe first. Picking one shows its file, highlights its line and
  says the finding under it. A button filters by severity, and by
  whether settled ones show; a right-click resolves, dismisses or
  reopens one. Screen readers read the list.
- A cross-agent review and the review gate now ask for findings
  and keep them with the thread. Feedback goes back to the agent as
  a list. A reply in prose is sent as it was before.
- c3code-server, the remote page and c3 tui are 166c.

v3.31: A review's findings, the core (round 112, feature 166 slice
166a; plan of record step 167). Feature 166 is in slices.
- work/review_findings (portable): one shape for what a review
  finds (file and lines, severity, category, title, explanation, a
  replacement, what to ask an agent), the reviewer's prompt, the
  reply read into findings, and saving them with their states.
- A reply that isn't only findings, or is cut off, is kept as
  text beside what could be read.
- Nothing uses it yet: the desktop is 166b; c3code-server, the
  remote page and c3 tui are 166c.

v3.30: An agent that can't be run (round 111, feature 165; plan of record step 166). Feature 165 is done.
- Claude Code 2.1.346 exits with status 126 when npm 12 skipped
  its install script (a shell gives the same status for a file
  it can't run). c3code now says what that means under the
  failure: the agent is installed but couldn't run; do what its
  message says, or install it again, then send again. On the
  desktop and on c3code-server (so the remote page and c3 tui).

v3.29: The server's requests fuzzed (round 110, feature 164; plan of record step 165). Feature 164 is done.
- `make fuzz` (and so `make test`) now also fuzzes the HTTP
  request parser, which reads what anyone reaching
  c3code-server's port sends before the access token is
  checked: random requests and every part of each, under the
  sanitizers.
- The server check now gives every one of c3code-server's API
  calls bodies and queries of every wrong shape, and sends
  broken requests before any token; the server must still
  answer after each. A new call is covered as it's added.
- Found nothing: no request of the 10,000 tried by hand (under
  the sanitizers) or the 4,500 in the check stops the server.

v3.28: Another account's conversation (round 109, feature 163; plan of record step 164). Feature 163 is done.
- Claude Code 2.1.341 stops before going on with a conversation
  that was started under another account or API key. c3code now
  says so: Claude Code's own words, and what to do (send again
  to go on with it under the account you're signed in to now,
  or start a new thread).
- Sending again then goes on with it: c3code passes
  `--allow-account-switch` that once. On the desktop and on
  c3code-server (so the remote page and c3 tui).

v3.27: The parsers fuzzed (round 108, feature 162; plan of record step 163). Feature 162 is done.
- `make test` now first runs `make fuzz`: every text parser (the
  plain-language checker, the spec, triage, recipes, project
  notes, a race's verdict, Markdown, the code colouring) on
  random text, and the agents' stream parsers (Claude Code's,
  Codex's, the ACP agents') on broken lines, under
  AddressSanitizer and UndefinedBehaviorSanitizer, with fixed
  seeds. A hang (2 seconds on one input) or a crash fails it,
  and the input is shown.
- Found nothing besides the checker's loop fixed in v3.21, which
  it catches.

v3.26: Codex without -c (round 107, feature 161; plan of record step 162). Feature 161 is done.
- Codex 0.175 deprecates its `-c` settings and refuses any but
  its oldest keys. c3code no longer gives Codex `-c` at all: a
  project's sandbox policy and a local model now go in the
  thread's own start (`thread/start`: its sandbox, its config
  and its model), as its MCP servers and other repositories
  already did. On the desktop and on c3code-server.
- A sandbox policy's "files anywhere" now takes effect for Codex
  (before, the mode's own sandbox won over it); a read-only
  mode, or Plan mode, stays read-only under any policy.
- The desktop suite stops a test that hangs after 20 minutes,
  counts it as failed and goes on (one waited 1 hour 40 minutes
  while the machine was starved by the checker bug fixed in
  v3.21).

v3.25: c3 tui catches up (2) (round 106, feature 160; plan of record step 161). Feature 160 is done.
- In c3 tui's Loops, "b" on a goal that isn't running lists its
  checkpoints (the turn, the commit, the checks, what it was).
  The one you choose is gone back to after you're asked: what
  came after it is dropped. Resume the goal to go on from there.
- Ctrl+K "Usage limits and sign-in": Claude Code's sign-in as
  the server sees it (checked again as you ask) and each usage
  limit an agent has warned of or reached.
- On the board, "e" on a backlog card changes its text.

v3.24: c3 tui catches up (1) (round 105, feature 159; plan of record step 160). Feature 159 is done.
- c3 tui's Ctrl+K now has "Merge this worktree into its
  project" and "Discard this worktree…", each asked first; the
  thread says what happened.
- "People on this server…" (the server's owner): each person;
  the one you choose is removed after you're asked, and their
  link stops working.
- "Remove a handoff…": the handoffs you may read; the one you
  choose is removed after you're asked.
- "Local models: add an endpoint…" (its name, kind and address
  on one line, its key after if it needs one) and "Local
  models: remove an endpoint…" (asked first).

v3.23: A goal's checkpoints and the agents' limits on the remote page (round 104, feature 158; plan of record step 159). Feature 158 is done.
- In Loops on the remote page, a goal that isn't running now
  lists its checkpoints (the turn, the commit, how many checks
  passed, what it was), each with "Go back here". It asks
  twice: what came after it is dropped. The goal's thread says
  so; resume the goal to go on from there.
- The home page shows each usage limit an agent has warned of
  (as well as one reached), in the agent's words.
- A sign-in that is ending has "Check the sign-in again" beside
  it, for after you've signed in.
- c3code-server: a goal's JSON lists its checkpoints
  (`checkpoint_list`).

v3.22: The outline and taking over a desktop's thread on the remote page (round 103, feature 157; plan of record step 158). Feature 157 is done.
- A thread on the remote page now has "Outline": each request
  in the thread and what came of it.
- A desktop's published thread has "Continue it here…" for
  whoever may send in it: the project's folder on the server
  and the agent (the desktop's own first). A new thread on the
  server goes on with it, its agent given what happened so
  far, and opens; the desktop's thread says who took it over.
  A folder that isn't there is refused, said why.

v3.21: Plain language on the remote page (round 102, feature 156; plan of record step 157). Feature 156 is done.
- A thread on the remote page (not a desktop's published
  thread) now has "Plain language…": the
  level in force (the thread's own, or as its project), what
  it means, the project's level and the last reply's score.
- Set the level for this thread (off, light, standard, strict,
  or as the project) or for the project (kept in
  .c3code/language.json, to commit and share).
- "Check the last reply": the score and each marked sentence
  with what's wrong in it.
- "Try it on a task…": the same task twice on the thread's
  agent, the mode off and on, each in its own worktree; the
  report when both are done, and a button for each thread.
- The server's owner also sees its settings there: hand the
  worst sentences back to the agent to rewrite (or not), and a
  dictionary (a word list on the server).
- Fixed: the plain-language checker (each reply's score in the
  mode, and "Check the last reply") looped for ever on a hyphen
  or an apostrophe standing alone ("a - b", "after: -"), and
  c3code-server or the desktop app stopped answering. It was so
  since v1.41; the remote page's new check found it.

v3.20: Team packs on the remote page (round 101, feature 155; plan of record step 156). Feature 155 is done.
- The remote page now has "Packs" at the top (the server's
  owner): each team pack (its version, where it comes from,
  what it brings, how many projects took its rules), "Look for
  newer versions" (what changed said), Remove (asked twice: its
  rules leave the projects that took them).
- "Add a team pack": its git address or a folder on the server,
  fetched, what it brings and its description read before
  "Add it" or "Don't add it".
- In a thread: "Take a team pack's rules here".
- Nothing new on c3code-server.
- Tests: server checks with the page; the TUI checks; the
  desktop suite.

v3.19: Local models on the remote page (round 100, feature 154; plan of record step 155). Feature 154 is done.
- The remote page now has "Local" at the top (the server's
  owner): each local model endpoint (Ollama, LM Studio or
  OpenAI-compatible), its address, whether it's on this
  network and running, and its models, asked as you look; one
  added (its key if it needs one; Claude Code through its
  Anthropic-compatible API), one removed (asked twice).
- In a thread: "Use a local model…": the running endpoints'
  models, one picked, from the next message; "Back to the
  agent's own model"; a project's privacy policy's refusal
  said there.
- c3code-server: a thread says the `local` endpoint it's on.
- Tests: server checks with the page (a stand-in Ollama); the
  TUI checks; the desktop suite.

v3.18: Trace settings on the remote page (round 99, feature 153; plan of record step 154). Feature 153 is done.
- The remote page's Traces now has "Trace settings…" (for the
  server's owner): record each turn, with its prompts and
  replies or not.
- Where traces go, for everything or one project (its own, or
  as for everything): Langfuse, LangSmith or an OpenTelemetry
  collector, each with only its own fields; the secret key kept
  sealed on the server or taken from an environment variable,
  never shown back; what's set now and how sending goes; "Send
  a test trace".
- A tracing tool on the server's machine (Langfuse, Jaeger,
  Phoenix): how to run it, "Is it running?" and "Send traces
  there".
- Nothing new on c3code-server.
- Tests: server checks with the page; the TUI checks; the
  desktop suite.

v3.17: Agent teams on the remote page (round 98, feature 152; plan of record step 153). Feature 152 is done.
- The remote page now has "Team" at the top (for the server's
  owner): a goal and the repository, "Plan it" (the planner
  said at work) or your own plan; the plan read and changed in
  place, how many at a time, "Start the team".
- A team: its goal, status and note, the graph, each task with
  its agent, what it waits for and its state (its thread a tap
  away), refreshed while it runs; Stop, Resume, Finish (merge
  what landed) and Discard (asked twice).
- Nothing new on c3code-server.
- Tests: server checks with the page; the TUI checks; the
  desktop suite.

v3.16: Plugins on the remote page (round 97, feature 151; plan of record step 152). Feature 151 is done.
- The remote page now has "Plugin commands…" in a thread: the
  server's plugins with their versions and commands (a broken
  one with why), each command run from there, its output in
  the thread or to the agent as before.
- A plugin's first run shows its trust question in full (what
  it runs, where) with "Trust it and run" for the server's
  owner; others are told the owner must trust it first.
- "Load the plugins again" for the owner.
- Nothing new on c3code-server.
- Tests: server checks with the page; the TUI checks; the
  desktop suite.

v3.15: The spec, project memory and worktrees on the remote page (round 96, feature 150; plan of record step 151). Feature 150 is done.
- The remote page now has "The spec" in a thread: SPEC.md's
  progress (done of total, the next item), or "Create SPEC.md";
  and "Work on the next item".
- "Search this project's past threads…": the earlier threads
  that match, best first, each opened or given to the agent
  ("Give the agent what it found").
- In a thread in its own worktree: "Merge into the main copy…"
  and "Discard this worktree…", each asked twice.
- c3code-server: a thread says its worktree's `branch`.
- Tests: server checks with the page; the TUI checks; the
  desktop suite.

v3.14: Rewind, undo and redo on the remote page (round 95, feature 149; plan of record step 150). Feature 149 is done.
- The remote page now has "Rewind to before…" in a thread, for
  whoever may send: your requests, newest first; one picked
  says first what happens to the files (Claude Code's own
  checkpoints offered when it can put its changes back), and
  Rewind opens the new thread with that request back in the
  message box.
- "Undo the last turn…" (asked twice) and "Redo", shown only
  when they can be done.
- c3code-server: a thread says `undo` and `redo` when they can
  be done.
- The page's thread menu now changes as soon as what you may do
  there changes (it waited for a mode or model change before).
- Tests: server checks with the page; the TUI checks; the
  desktop suite.

v3.13: Handoffs on the remote page (round 94, feature 148; plan of record step 149). Feature 148 is done.
- The remote page now has "Write a handoff…" in a thread, for
  whoever may comment: for whom (or no one in particular); the
  agent writes it, read-only, and the thread says when it's
  ready.
- And "Handoffs" at the top, for everyone with a link: each one
  you may read (its title, who wrote it, for whom, the date),
  read as Markdown, its thread a tap away, taken out by its
  author or the server's owner (asked twice).
- Nothing new on c3code-server.
- Tests: server checks with the page (a teammate's link in a
  second page); the TUI checks; the desktop suite.

v3.12: Sharing and comments on the remote page (round 93, feature 147; plan of record step 148). Feature 147 is done.
- The remote page now has "Share…" in a thread you own: only
  you, the team can watch, watch and comment, also answer
  approvals, or do everything but share it.
- "Comment…" for whoever may comment (in the thread, not to the
  agent), and "Pass the last comment to the agent" for whoever
  may send, as c3 tui has them.
- "People" at the top (the server's owner): who else has a
  link; a teammate added, their own link shown once to copy (it
  isn't kept anywhere you can see again); one removed (asked
  twice: their link stops working).
- Nothing new on c3code-server.
- Tests: server checks with the page (a teammate's link in a
  second page); the TUI checks; the desktop suite.

v3.11: Races on the remote page (round 92, feature 146; plan of record step 147). Feature 146 is done.
- The remote page now has "Race agents on a task…" in a thread
  (for the server's owner), as c3 tui's: the task and the
  agents, two or more, each attempt in its own worktree of the
  thread's repository.
- And "Races": each race, newest first, with its attempts (the
  agent, its state, files and lines, time, cost), each one's
  thread a tap away; "Ask the judge" (said while it reads), its
  pick and why; "Keep this one" (asked twice: its changes are
  merged; the others discarded, or left, as ticked); Resume for
  a race the server's restart interrupted.
- Nothing new on c3code-server.
- Tests: server checks with the page; the TUI checks; the
  desktop suite.

v3.10: The board and task batches on the remote page (round 91, feature 145; plan of record step 146). Feature 145 is done.
- The remote page now has "Board" at the top (for the server's
  owner), as c3 tui's board: Backlog, Queued, Working, Needs
  you, Review and Done with their cards, for one project or
  all of them. A backlog card added, edited or removed (asked
  twice); any card moved by picking its column (a backlog card
  moved to Queued or Working starts as a thread, in its own
  worktree in git, and the thread opens; the server's reason
  said when a card can't go there); a thread's card opens it.
- "Task batch" there too: the tasks, one a line, the agent, how
  many at a time, each in its own worktree; the batch's counts
  (queued, running, done, failed), Stop (asked twice) and
  Resume.
- Fixed on the way: c3code-server's `POST /api/board/move` left
  out the started thread's id when it was thread 1.
- Tests: server checks with the page; the TUI checks; the
  desktop suite.

v3.09: Loops on the remote page (round 90, feature 144; plan of record step 145). Feature 144 is done.
- The remote page now has "Loops" in a thread, as c3 tui's
  Loops: each loop (its kind, state, stage, iteration, a
  triage's count, why it stopped), Pause, Resume (or "Approve
  the plan" for a plan waiting for you), Stop (asked twice), a
  goal's report and a triage's results.
- "Start a loop" there too: custom, Understand → Plan → Execute
  → Reflect, QA (its test command), the spec, or a goal, with
  an iteration limit.
- Nothing new on c3code-server.
- Tests: server checks with the page; the TUI checks; the
  desktop suite.

v3.08: Reviewing the changes on the remote page (round 89, feature 143; plan of record step 144). Feature 143 is done.
- The remote page now has "Review changes" in a thread, as c3
  tui and the desktop do: the changed files with their counts,
  each one's diff (added and removed lines coloured), "What
  changed" (the explanation, nothing invented), a file reverted
  or a new file removed (asked twice), and the commit: a
  drafted message, Commit, Commit and push, or Open a pull
  request.
- Nothing new on c3code-server: the page uses what c3 tui
  already does.
- Tests: server checks with the page; the TUI checks; the
  desktop suite.

v3.07: A triage's tickets fixed and labelled, beyond the desktop (round 88, feature 142; plan of record step 143). Feature 142 is done, and with it the desktop's ticket triage on c3code-server.
- From a triage's results on c3code-server: "Fix the selected"
  makes the chosen tickets a task batch, as the desktop does
  (each the desktop's task with the ticket's own text, two at a
  time, each in its own worktree in a repository).
- "Label them on GitHub…" (asked twice) adds each issue's type
  and priority as labels with gh, and says how many were
  labelled.
- The remote page has both in a triage's results; c3 tui has
  "Fix triaged tickets…" and "Label triaged tickets on GitHub…"
  in Ctrl+K (their ids, or all).
- c3code-server: `POST /api/loops/triage/fix` {id, tickets},
  `POST /api/loops/triage/label` {id, tickets}; the owner's.
- Tests: server checks; a TUI check; the desktop suite.

v3.06: Ralph and triage loops, beyond the desktop (round 87, feature 141; plan of record step 142). Feature 141 is done; a triage's fix batch and GitHub labels are next.
- c3code-server now runs the desktop's last two kinds of loop.
  Ralph: the same prompt each time, in a fresh session, until
  the agent says it's done or a limit stops it.
- Ticket triage: pasted tickets, or the repository's open GitHub
  issues; ten a turn, the agent reading the code and changing
  nothing; each batch's answers collected ("Triaged 10 of 12
  tickets so far."); then the results, most urgent first, as the
  desktop's Markdown table.
- The remote page has "Start a Ralph loop…", "Triage tickets…"
  and "Ticket triage results" (tick some and add them to the
  board's backlog; copy the table). c3 tui has the same three in
  Ctrl+K, and both kinds under "Start a loop on this thread…".
- c3code-server: `POST /api/loops` takes `ralph` and `triage`
  (with `tickets`); `GET /api/loops/triage?id=`; `POST
  /api/loops/triage/board` {id, tickets}.
- Fixed on the way: a new loop could take the place of a
  finished one still holding results; finished loops are reused
  oldest first now.
- Fixed in c3 tui: a question with a three-line prompt (the
  goal, triage tickets) drew its answer field over the prompt's
  last line; the field goes under the prompt now.
- Tests: server checks; a TUI check; the desktop suite.

v3.05: GitHub and Linear, beyond the desktop (round 86, feature 140; plan of record step 141). Feature 140 is done.
- On c3code-server, a thread's repository's open GitHub issues
  can be copied into a Linear team, as the desktop's "Copy
  GitHub issues to Linear…" does: each once, "From GitHub:
  <link>" under its description (for repositories without
  Linear's own GitHub sync).
- A Linear issue can be copied to GitHub, as the desktop's "Copy
  a Linear issue to GitHub…": "ENG-42: title", its description
  and "From Linear: <link>", and the GitHub issue attached to the
  Linear issue.
- The remote page has both beside the spec's Linear buttons; c3
  tui has both in Ctrl+K.
- c3code-server: `POST /api/linear/gh2lin` {id, team}, `POST
  /api/linear/lin2gh` {id, issue}; what happens is said in the
  thread.
- Tests: server checks; a TUI check; the desktop suite.

v3.04: Background processes, beyond the desktop (round 85, feature 139; plan of record step 140). Feature 139 is done.
- A thread on c3code-server can now keep a dev server, a
  watcher or a long build running in its folder, as the
  desktop's background processes: its output is kept (the last
  256 KB), and how it ended is said in the thread.
- Stop (the whole tree), start it again, or send its output to
  the agent: the last 150 lines go with your next message, in
  the desktop's words. Up to eight at once; they stop with the
  server.
- The remote page has "Background processes" in a thread (start
  one; its output follows as it grows). c3 tui has "Start a
  background process…" and "Background processes" in Ctrl+K (s,
  r, a and l in its output).
- c3code-server: `GET /api/procs?id=` (&n= for one's output),
  `POST /api/procs` {id, command}, `POST /api/procs/act` {id, n,
  act}; the thread's manager's.
- Tests: server checks; a TUI check; the desktop suite.

v3.03: Replay the last turn, beyond the desktop (round 84, feature 138; plan of record step 139). Feature 138 is done.
- The remote page has "Replay the last turn": the turn's steps
  one at a time, as the desktop's replay shows them (Read,
  Edited, Wrote, Ran), each with its diff (coloured) or command
  and what came back; Previous, Next and Play; and "Undo this
  turn…" when the turn can be undone.
- c3 tui has "Replay the last turn" in Ctrl+K: a step at a time
  in the document view, ← and → between them.
- Claude Code's steps come from its own stream, as the desktop's
  do; Codex's and the other agents' from their steps as they
  happen. After a restart, a turn's steps come from the thread
  (without what came back).
- c3code-server: `GET /api/replay?id=`.
- Tests: server checks (Claude Code's and Codex's turns); a TUI
  check; the desktop suite.

v3.02: A thread as a web page, beyond the desktop (round 83, feature 137; plan of record step 138). Feature 137 is done.
- The remote page has "Download as a web page" beside "Download
  as Markdown": the desktop's one self-contained HTML file (code
  coloured, the agent's HTML shown but never run, no scripts,
  light and dark, only the project folder's name).
- c3 tui has "Export this thread as a web page…" in Ctrl+K (its
  file's name asked, as the Markdown export).
- The page is now built in one portable place the desktop shares
  (work/share_page). Fixed on the way, for the desktop too: the
  page no longer repeats the export's own heading, which held the
  folder's whole path.
- c3code-server: `GET /api/share_page?id=` {file, html}.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v3.01: Project settings, beyond the desktop, part 2 (round 82, feature 136; plan of record step 137). Feature 136 is done, and with it the desktop's project settings on c3code-server.
- A project's webhook: when a turn there ends, c3code-server
  posts the desktop's Slack-style message ({"text": "c3code:
  “title” (Claude) finished a turn."}, or "stopped with an
  error").
- A project's daily budget: each turn's cost adds to the
  project's spend for the day; the turn that takes it past the
  budget says the desktop's heads-up in its thread, once a day,
  and sends a phone notification if they're set. Nothing is
  stopped.
- The remote page's "Project settings…" has both, with what's
  been spent today; so has c3 tui's.
- c3code-server: `/api/project_settings` gains `webhook` and
  `budget`, and says `spent_today`; spend_day.json keeps the day.
- Tests: server checks; a TUI check; the desktop suite.

v3.00: Project settings, beyond the desktop, part 1 (round 81, feature 135; plan of record step 136). Feature 135 is done; part 2 (the webhook, the daily budget) is next.
- c3code-server now keeps the desktop's project settings for
  each project: a new worktree it makes gets the files git
  doesn't carry copied in (as .env) and its setup commands run
  before the agent's first message goes (that message waits; if
  setup fails, it comes back to you in the thread, unsent).
- After each turn, the project's after-turn commands run, one at
  a time, stopping at the first failure; how they went is said
  (only failures, when you ask for quiet).
- A commit from the page that names no check runs the project's
  before-commit command, and isn't made while it fails.
- The remote page has "Project settings…" in a thread; c3 tui
  has "Project settings…" in Ctrl+K (each shown as it is, one
  set at a time, " ;; " between commands).
- c3code-server: `GET /api/project_settings?id=`, `POST
  /api/project_settings` {id, setup, copy, after_turn,
  before_commit, quiet}; kept in projects.json.
- Tests: server checks; a TUI check; the desktop suite.

v2.99: Model routing, beyond the desktop (round 80, feature 134; plan of record step 135). Feature 134 is done.
- c3code-server now has the desktop's model routing: a quick
  and a deep model for each agent. A cross-agent review runs on
  the reviewer's deep model, and a UPER loop understands, plans
  and reflects on the deep one and executes on the quick one;
  each switch is said in the thread, and a thread on a local
  model stays on it.
- The remote page has 🔀 (the owner's) to set them; c3 tui has
  "Model routing…" in Ctrl+K.
- c3code-server: `GET /api/routing`, `POST /api/routing`
  {agent, quick, deep}; kept in routing.json.
- Tests: server checks; a TUI check; the desktop suite.

v2.98: Past messages, a thread like this one, a walk-through, beyond the desktop (round 79, feature 133; plan of record step 134). Feature 133 is done.
- Your past messages, in every thread, newest first and each
  once, as the desktop's Ctrl+R: the remote page's ↺ by the
  message box (a search; one picked goes into the box), and c3
  tui's "Search your past messages…" in Ctrl+K.
- "New thread like this one" (same folder, agent, model and
  mode) and "Ask the agent to walk me through its changes" (the
  desktop's request), on the remote page and in c3 tui.
- c3code-server: `GET /api/history?q=`, `POST /api/new_like`
  {id}, `POST /api/walk` {id}.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.97: Project context (AGENTS.md), beyond the desktop (round 78, feature 132; plan of record step 133). Feature 132 is done.
- The remote page can now open the repository's AGENTS.md, the
  instructions every agent reads, as the desktop's "Project
  context" does: edit it (its length and what that means for
  agents said as you type), save it with CLAUDE.md importing it,
  move CLAUDE.md's own content into it, or have the agent draft
  it in a thread of its own.
- c3 tui has "Project context (AGENTS.md)" (shown in the document
  view) and "Have the agent draft AGENTS.md" in Ctrl+K.
- The desktop's editor now uses the same portable pieces.
- c3code-server: `GET /api/project_context?id=`; `POST /api/project_context`
  {id, text, import}, {id, move}, {id, draft}.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.96: Cross-agent review, beyond the desktop (round 77, feature 131; plan of record step 132). Feature 131 is done.
- On c3code-server, another agent can now review a thread's
  last turn, as the desktop's "Ask for a review from" does: a
  "Review: …" thread in the same folder, read-only (Claude Code's
  plan mode, Codex's read-only), sent the task and the turn's
  diff; when it's done, "Send the review back" gives its feedback
  to the thread that made the changes, to fix.
- The remote page has "Ask another agent to review the last
  turn…" and, in a review, "Send the review back"; c3 tui has
  both in Ctrl+K.
- The desktop's review now asks in the same portable words.
- Fixed on the page: opening a thread right after another could
  show the earlier one's title and questions for a moment.
- c3code-server: `POST /api/crossreview` {id, agent},
  `POST /api/crossreview/back` {id}.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.95: Spending on the remote page (round 76, feature 130; plan of record step 131). Feature 130 is done.
- The remote page has "$" (the owner's): the last 30 days as
  stacked bars, one colour per agent (each bar says its day and
  amounts, on hover, on focus and to a screen reader), each
  agent's total, where the money went by project, and "Download
  CSV" with the desktop's columns.
- c3 tui has "Export the spending as CSV…" in Ctrl+K.
- c3code-server: `/api/spending` also gives each day's rows by
  agent and project, with tokens.
- Fixed on the page: the Linear, Changes, doctor and spending
  views no longer show the thread list under them, and "Show
  reasoning" shows only in a thread.
- Fixed on c3code-server: spending past the 16th project was
  counted under that project's name; now 64 are named, and the
  rest are "(other projects)".
- Fixed in c3 tui: a status message could stay up when the
  moment it was due to go came during a slow call.
- Tests: server checks; a TUI check; the desktop suite.

v2.94: The agent doctor, beyond the desktop (round 75, feature 129; plan of record step 130). Feature 129 is done.
- c3code-server can now check its agents as the desktop's agent
  doctor does, without spending tokens: each one installed or
  not (and where to give its path), its version, whether it
  answers (Codex's app-server and the ACP agents, with a real
  handshake) and whether you're signed in; and git, gh and its
  data folder. The report is kept as doctor.md there.
- The remote page has 🩺 (the owner's) with the report as it
  comes back; c3 tui has "Agent doctor" in Ctrl+K.
- The desktop's doctor now asks through the same portable code.
- c3code-server: `POST /api/doctor` runs it, `GET /api/doctor`
  says it (the owner's).
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.93: Resend with another model, beyond the desktop (round 74, feature 128; plan of record step 129). Feature 128 is done.
- The remote page and c3 tui can now send your last message
  again with another model, for that turn only, as the desktop's
  "Resend with" does; when the turn ends, the thread goes back to
  its own model, and says so (also after a restart).
- The remote page has "Resend my last message with…" beside the
  thread's other questions (its models to pick from, or the
  name); c3 tui has "Resend my last message with another model…"
  in Ctrl+K.
- c3code-server: `POST /api/resend` {id, model}.
- Tests: server checks; a TUI check; the desktop suite.

v2.92: A message that waits for another thread, beyond the desktop (round 73, feature 127; plan of record step 128). Feature 127 is done.
- On c3code-server, a message can now wait in one thread until
  another thread's turn ends well, as the desktop's "Send this
  after another thread's turn…" does ("write the docs once the
  API thread is done"). When that turn fails, it keeps waiting,
  and the thread says so; when this thread is busy, it goes when
  this turn ends. It's kept across a restart, and can be
  cancelled (its text comes back).
- The remote page has ⏭ beside Send (the threads to pick from),
  and shows what's waiting, with Cancel; c3 tui has "Send this
  after another thread's turn…" and "Cancel the queued message"
  in Ctrl+K.
- c3code-server: `POST /api/after` {id, after, text} or
  {id, cancel}; the thread's JSON says what waits.
- Fixed: c3 tui's "Export this thread to Markdown…" (v2.91) said
  where the file went with a call C11 doesn't declare, so its
  answer could be cut short; it now puts c3 tui's folder before a
  relative name. The portability check caught it.
- Tests: server checks; a TUI check; the desktop suite.

v2.91: A thread exported to Markdown, beyond the desktop (round 72, feature 126; plan of record step 127). Feature 126 is done.
- The remote page and c3 tui can now export a whole conversation
  as a Markdown file, as the desktop's "Export to Markdown" does:
  its title, agent, folder and when; each of your messages under
  "You" (or the teammate who sent it) and when; the agent's
  replies and steps under its name; what c3code said.
- The remote page has "Download as Markdown" beside the thread's
  other questions (the reasoning too, when it's shown); c3 tui
  has "Export this thread to Markdown…" in Ctrl+K (the file's
  name asked, written where c3 tui runs).
- c3code-server: `GET /api/export?id=` (`thoughts=1`).
- Tests: server checks; a TUI check; the desktop suite.

v2.90: The changes across projects, beyond the desktop (round 71, feature 125; plan of record step 126). Feature 125 is done.
- The remote page and c3 tui now list every project folder with
  work not committed yet, as the desktop's "Changes across your
  projects" does: by its latest thread, the branch, how many files
  (new ones too) and lines added and removed, the spec's progress
  and the last CI result; one opens its thread.
- The remote page has "Changes" (with "Look again"); c3 tui has
  "Changes across projects…" in Ctrl+K.
- c3code-server: `GET /api/overview` (`refresh=1` looks again;
  it looks on its own after a minute).
- The desktop reads git's counts with the same portable code.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.89: Search inside conversations, beyond the desktop (round 70, feature 124; plan of record step 125). Feature 124 is done.
- The remote page and c3 tui can now search inside every
  thread's conversation, as the desktop's sidebar filter does:
  each thread that says it, how many times, and a snippet around
  the first time. Case doesn't matter, in English and in other
  Latin, Greek and Cyrillic scripts.
- The remote page has a search box over the thread list: the
  titles that match stay, the conversations that say it follow;
  opening one scrolls to the place and marks the words. c3 tui
  has "Search inside conversations…" in Ctrl+K.
- The desktop's search now comes from the same portable code,
  and a screen reader now hears how often a thread says it, and
  the snippet, as the list shows them.
- c3code-server: `GET /api/search?q=`.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.88: While you were away, beyond the desktop (round 69, feature 123; plan of record step 124). Feature 123 is done.
- The remote page and c3 tui now say what happened while you
  were away, as the desktop's digest does: by thread, what needs
  you (an approval or a question, and what about), what went
  wrong, and what finished (its turns and the changes said).
- The remote page shows it as a card above the thread list when
  you open it after an hour or more and something happened
  ("Got it" puts it away); "Away" shows it any time. c3 tui has
  "What happened while I was away" in Ctrl+K.
- c3code-server now keeps when each part of a conversation
  happened; `GET /api/away` (since you last looked, or `since=`,
  `peek=1`, `again=1`).
- The desktop's digest now comes from the same portable code.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.87: Linear and the spec, beyond the desktop (round 68, feature 122; plan of record step 123). Feature 122 is done.
- c3code-server now joins the project spec and Linear, as the
  desktop does: the spec's open items sent to a team as new
  issues, each once (what's been sent is kept on the server); an
  issue's sub-issues added to SPEC.md as items, ticked when done;
  and a thread's issue marked Done with a summary comment.
- The remote page has "Send the spec's open items to Linear…",
  "Add a Linear issue's sub-issues to the spec…" and, on a thread
  started from an issue, "Mark ENG-42 Done in Linear" beside the
  thread's other questions; c3 tui has the three in Ctrl+K.
- Fixed with it, in the desktop too: an item that came from Linear
  ("- [ ] ENG-50: ...") is no longer sent back as a new issue.
- c3code-server: `POST /api/linear/spec_send` {id, team},
  `POST /api/linear/spec_add` {id, issue}, `POST /api/linear/done`
  {id}.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.86: Bookmarks, beyond the desktop (round 67, feature 121; plan of record step 122). Feature 121 is done.
- A thread's bookmarks now live on c3code-server too, as the
  desktop's Ctrl+B ones: a reply marked (64 at most), the marks
  listed by their first line, and one chosen shown whole. They're
  kept with the thread.
- The remote page has "Bookmark the last reply" and "Bookmarks"
  beside the thread's other questions (a mark can be taken off
  there); c3 tui has "Bookmark the last reply" and "Bookmarks…" in
  Ctrl+K.
- c3code-server: `POST /api/bookmark` {id, entry} or {id, last},
  `GET /api/bookmark?id=&entry=`; the thread's JSON says them.
- Fixed (tests): the desktop suite stopped its Xvfb by a process
  number that, if Xvfb had exited at once, could by then belong to
  another process (another check's server, say). It stops only its
  own now (also in the v2.82 to v2.85 trees). And two of its
  checks (a thread on a c3code server, a shared thread) stopped
  every c3code-server on the machine, another check's too; each
  stops only its own now. The server and TUI checks now say how
  their servers stopped when one fails.
- Tests: server checks; a TUI check; the desktop suite.

v2.85: A thread saved as a prompt, beyond the desktop (round 66, feature 120; plan of record step 121). Feature 120 is done.
- The remote page ("Save as a prompt…") and c3 tui ("Save this
  thread as a prompt…" in Ctrl+K) now save a thread as one of
  c3code-server's saved prompts, as the desktop saves one as a
  recipe: your messages in it become numbered steps under
  {{task}}, with a name that isn't taken.
- It's added at the end of the server's prompts.md and offered
  after "/" with the rest.
- c3code-server: `POST /api/prompts/save` {id, name}.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.84: Linear's board, beyond the desktop (round 65, feature 119; plan of record step 120). Feature 119 is done.
- c3code-server's board now takes Linear's issues, as the
  desktop's does: yours (or a team's) imported as backlog cards,
  each once (one already a card or a thread's is left).
- A card from Linear, started, is a thread on its issue (In
  Progress); moved to Done, the issue is marked Done with a
  comment ("Done in c3code on branch ...", and what the last
  answer said).
- The remote page's Linear view has "Import into the board"; c3
  tui has "Import Linear issues to the board…" in Ctrl+K.
- c3code-server: `POST /api/linear/import` {folder, team}.
- Tests: server checks (the stand-in Linear); a TUI check; the
  desktop suite.

v2.83: Project notes, beyond the desktop (round 64, feature 118; plan of record step 119). Feature 118 is done.
- The remote page and c3 tui can now ask for project notes, as
  the desktop's "Suggest project notes" does: a read-only helper
  reads a thread's last exchange and the repository's AGENTS.md
  and proposes at most three new, durable rules.
- One you keep (edited first, if you like) goes under "## Notes"
  in the project's AGENTS.md (or CLAUDE.md, where that's the one
  there), and the thread says so.
- The remote page has "Project notes" beside the thread's other
  questions; c3 tui has "Suggest project notes from this thread"
  in Ctrl+K.
- c3code-server: `POST /api/notes` {id}, `GET /api/notes?id=`,
  `POST /api/notes/keep` {id, rule}.
- Fixed (tests): the stand-in Claude's answer for the server's
  notes check took the place of the desktop suite's own answer;
  a test's own answer comes first now.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.82: Quiet hours, beyond the desktop (round 63, feature 117; plan of record step 118). Feature 117 is done.
- c3code-server's phone notifications now have quiet hours, as
  the desktop's do (as 22:00-08:00): what happens in them is held,
  and when they end one push says it ("While you were away: 2
  finished, 1 failed, 1 needs you"). A thread that needs you still
  comes through, unless you say otherwise.
- Set from the remote page's 📱 view or c3 tui's "Phone
  notifications…" in Ctrl+K.
- Fixed: c3code-server's sockets were inherited by every process
  it started. An agent still finishing as the server stopped kept
  the port, so the server couldn't start again ("port in use"),
  and the server's own checks failed now and then. Its sockets are
  its own now (close-on-exec), and the server says who stopped it.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.81: Linear, beyond the desktop (round 62, feature 116; plan of record step 117). Feature 116 is done.
- c3code-server now works with Linear, as the desktop does:
  connect with a personal API key (checked with Linear first),
  list your open issues, and start a thread from one: the issue,
  its description and comments become the agent's task, and the
  issue moves to In Progress.
- When that thread's pull request is opened from c3code-server,
  it's attached to the issue and the issue moves to In Review.
- The remote page has "Linear" beside Automations; c3 tui has
  "Linear issues…" in Ctrl+K (an issue starts in the current
  thread's folder).
- The key is the server owner's, in <data>/linear.json, readable
  by the owner alone and never sent back.
- c3code-server: `GET/POST /api/linear`, `GET
  /api/linear/issues`, `POST /api/linear/start`.
- Tests: server checks (a stand-in Linear); a TUI check; the
  desktop suite.

v2.80: Phone notifications, beyond the desktop (round 61, feature 115; plan of record step 116). Feature 115 is done.
- c3code-server now sends a push to your phone, through ntfy or a
  Telegram bot, as the desktop does: when a thread needs you,
  when a turn finishes or fails, and when an automation has
  something to say. It works with the remote page closed.
- The remote page has a 📱 button for them (which service, which
  events, a test); c3 tui has "Phone notifications…" in Ctrl+K.
- The settings are the server owner's, in <data>/notify.json,
  readable by the owner alone. Telegram's token is kept there as
  it is (the server has no store for secrets); the page and c3
  tui never get it back.
- c3code-server: `GET /api/notify`, `POST /api/notify`,
  `POST /api/notify/test`.
- Tests: unit tests; server checks (a stand-in ntfy and
  Telegram); a TUI check; the desktop suite.

v2.79: Scheduled automations, beyond the desktop (round 60, feature 114; plan of record step 115). Feature 114 is done.
- c3code-server now runs scheduled automations, on the machine
  that stays on. They live in its own automations.md, in the
  desktop's format (so you can copy yours over): a "## name"
  section each, with its folder, agent, schedule ("daily 09:00",
  "weekdays 09:00", "every 2h", "hourly") and prompt.
- Each run is a new thread. A quiet result (the agent replies
  NOTHING_TO_REPORT) is set aside; the rest are marked as needing
  you until you open them.
- The remote page has "Automations": each with when it runs next,
  how it last went and what's wrong with one that can't run; run
  one now, or turn it off or on. c3 tui has "Automations" in
  Ctrl+K.
- c3code-server: `GET /api/automations`, `POST
  /api/automations/run` {name}, `POST /api/automations/enable`
  {name, on}; the last runs in <data>/automations.json.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.78: A project's test command, beyond the desktop (round 59, feature 113; plan of record step 114). Feature 113 is done.
- c3code-server now keeps a test command per repository, as the
  desktop keeps one per project. After a turn that changed files,
  where the repository has no .c3code/done.json, it runs, and the
  thread says how it went as the desktop says it: "Tests passed
  (npm test, 4.2s)", or "Tests failed (...)" with the last lines,
  which "Ask the agent to fix this" offers to hand back.
- The remote page has "Test command" beside the thread's spending
  limit, starting from a guess from the project's files; c3 tui
  has "Set the test command…" in Ctrl+K. "What to do next" asks
  for that command.
- c3code-server: `GET /api/tests?id=` and `POST /api/tests` {id,
  command} ("" for none), kept in <data>/tests.json.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.77: Sharpen what you typed, beyond the desktop (round 58, feature 112; plan of record step 113). Feature 112 is done.
- The remote page has a ✎ button beside Send. "Sharpen: a clear
  brief" has a helper rewrite what you typed as the desktop's
  sharpener does (Ctrl+Shift+S there): the goal, acceptance
  criteria, the likely files. "Tighten to plain language" rewrites
  it to the plain-language rules. What comes back goes into the
  message box for you to check, and "Restore my original" puts
  your words back.
- c3 tui has "Sharpen this prompt: a clear brief" and "Restore my
  original prompt" in Ctrl+K.
- c3code-server: `POST /api/sharpen` {id, text} and
  `GET /api/sharpen?id=`, beside the plain-language tightening. The
  desktop and the server ask the helper in the same words
  (work/sharpen_brief), and a reply fenced as a whole comes back
  without its fence.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.76: What to do next, beyond the desktop (round 57, feature 111; plan of record step 112). Feature 111 is done.
- After a turn, c3code-server works out what to do next, as the
  desktop does, with no model call: the failing CI checks, changes
  no command in the turn tested, a risky change, a worktree ready
  to commit and open a pull request, the spec's next item. Best
  first, until your next message.
- The remote page shows the best one as a chip under the
  conversation ("Next: Run the tests (npm test)  (+2)"); it lists
  them all, and one chosen goes to the agent (a risky change opens
  the review). c3 tui has "What to do next…" in Ctrl+K.
- Tests: unit tests; server checks; a TUI check; the desktop suite.

v2.75: Cost and cache, beyond the desktop (round 56, feature 110; plan of record step 111). Feature 110 is done.
- The remote page ("Cost and cache") and c3 tui (Ctrl+K, "Cost and
  cache for this thread") now show a thread's report, as the
  desktop does: every turn's tokens (input, read from the cache,
  written to it, output), its cost and model, how much came from
  the cache, the turns that cost more than twice the usual, and
  advice when the cache or a full context makes turns dearer.
- c3code-server now records each turn's tokens (Claude Code's and
  Codex's) with its cost.
- The remote page now draws tables in Markdown as tables.
- Tests: unit tests; server checks; a TUI check.

v2.74: "Ask the agent to fix this", beyond the desktop (round 55, feature 109; plan of record step 110). Feature 109 is done.
- When one of the agent's steps fails, the remote page now offers
  "Ask the agent to fix this", and c3 tui's Ctrl+K has "Ask the
  agent to fix the last error", as the desktop does. Either sends
  the error, quoted, asking the agent to find the cause and fix
  it.
- The offer lasts until your next message.
- Tests: unit tests; server checks; a TUI check.

v2.73: A thread's spending limit, beyond the desktop (round 54, feature 108; plan of record step 109). Feature 108 is done.
- A thread on c3code-server can now have a spending limit, as a
  desktop thread can. The thread warns at 80%; at the limit,
  nothing more is sent until the limit is raised, and a message
  sent then is refused, with why.
- Set it on the remote page ("Spending limit", next to what the
  thread has spent) or with c3 tui's Ctrl+K ("Limit this thread's
  spending"). Only the thread's owner, or someone its sharing lets
  manage it, can change it.
- Tests: unit tests; server checks; a TUI check.

v2.72: Other people's pull requests, beyond the desktop (round 53, feature 107; plan of record step 108). Feature 107 is done.
- The remote page and c3 tui can now review a repository's open
  pull requests, as the desktop's "Review pull requests" can: the
  list (author, branch, draft, review state), and one's
  description and review comments, through gh.
- From one, start a thread on its branch, in a worktree of its own:
  to check it out, to have the agent review it (read-only), or to
  have it address the review comments, each one listed for it.
- On the page: "Pull requests" beside "Check CI". In c3 tui:
  "Pull requests…" in Ctrl+K.
- Tests: unit tests; server checks; a TUI check.

v2.71: What Auto mode couldn't check (round 52, feature 106; plan of record step 107). Feature 106 is done.
- Claude Code 2.1.337 reports steps that Auto mode refused without
  its safety check (the check doesn't run for the session, or gave
  no verdict, as in an outage). c3code now says which steps didn't
  run and what to do, for example "Auto mode couldn't check some
  of Claude Code's steps, so they didn't run: Bash (2 calls). They
  weren't judged unsafe." with how to run them.
- Such a turn is no longer shown as failed with Claude Code's raw
  error and its tag: it finished and replied. On the desktop, the
  remote page and in c3 tui.
- Tests: unit tests; a server check; a desktop test (t159).

v2.70: CI checks, beyond the desktop (round 51, feature 105; plan of record step 106). Feature 105 is done.
- The remote page and c3 tui can now check CI for a thread's
  branch, as the desktop can: "Check CI" on the page, "Check CI for
  this branch" in c3 tui's Ctrl+K. c3code-server asks GitHub
  through gh and says the result in the thread, for example
  "CI: 1 failing (build), 1 passed, 0 pending".
- When a check failed, "Ask the agent to fix the failing checks"
  sends the agent what failed and the end of each failed run's log.
- If gh isn't installed or signed in, or the branch has no pull
  request, the thread says so in gh's words.
- Tests: unit tests; server checks; a TUI check.

v2.69: Saved prompts, beyond the desktop (round 50, feature 104; plan of record step 105). Feature 104 is done.
- The remote page and c3 tui now offer your saved prompts, as the
  desktop's "/" menu does. c3code-server keeps its own prompts.md
  in its data folder, with the desktop's starter set (review,
  tests, explain, commit, plan) on first use. Edit it to add your
  own; changes count at once.
- On the remote page, type "/" and pick one: its text goes in the
  message box. In c3 tui they come first in Ctrl+K's "The agent's
  own commands and skills".
- Placeholders are filled for the thread: {{branch}}, {{folder}},
  {{date}}, {{changes}} and {{last_error}}. {{clipboard}} is left
  as written.
- Fixed: in c3 tui's lists, a description wider than its row (a
  saved prompt's first line, say) was drawn past the list's edge,
  over the label. It's now cut to fit.
- Tests: unit tests; server checks; a TUI check.

v2.68: The agent's reasoning, beyond the desktop (round 49, feature 103; plan of record step 104). Feature 103 is done.
- c3code-server now keeps the agent's reasoning in the thread:
  Claude Code's thinking, Codex's reasoning summaries (or a local
  model's reasoning), and other agents' thoughts. Before, it was
  dropped, so the remote page and c3 tui couldn't show it.
- The remote page has "Show reasoning", remembered in that
  browser, as the desktop's setting is on that computer. c3 tui
  has "Show or hide the agent's reasoning" in Ctrl+K. Each piece
  of reasoning shows as a quote under "Thinking". Hidden by
  default: nothing else changes.
- Tests: unit tests; server checks; a TUI check.

v2.67: Codex thinking on a local model (round 48, feature 102; plan of record step 103). Feature 102 is done.
- On a local model (gpt-oss on Ollama or LM Studio), Codex gives
  its reasoning as plain text, not as a summary. c3code now says
  "Thinking" in the message box's title while it does, on the
  desktop, the remote page and in c3 tui. Before, nothing showed
  until the model finished thinking, which can take a minute or
  more.
- When the reasoning ends, the desktop shows it with the thread's
  reasoning (if "Show reasoning" is on), as it shows a summary.
  Before, a local model's reasoning was lost.
- Tests: unit tests; a server check; a desktop test (t158).

v2.66: A thread's other repositories, beyond the desktop (round 47, feature 101; plan of record step 102). Feature 101 is done.
- A thread on c3code-server can now work in up to four other
  repositories beside its folder, as a desktop thread can. Attach
  or remove them on the remote page (under the thread's settings)
  or with c3 tui's Ctrl+K ("Work in another repository too", "Remove
  one of this thread's other repositories"). The thread says each change.
- Claude Code gets them as --add-dir. Codex may write in them in
  Auto mode and offers their skills. Other agents are told them
  with the next message.
- Changing them while Claude Code or Codex runs resumes its session
  with your next message.
- They widen what the agent can write, so only the thread's owner
  (or someone its sharing lets manage it) can change them. A folder
  that isn't on the server's computer, the thread's own folder, or
  one already attached isn't added, and the thread says why.
- Tests: unit tests; server checks; a TUI check.

v2.65: Codex in a thread's other repositories (round 46, feature 100; plan of record step 101). Feature 100 is done.
- A Codex thread that also works in other repositories (a frontend
  and a backend in one thread) now gives them to Codex as places it
  may write, as its folder is, in Auto mode. Before, Codex was only
  told about them in the first message, so it asked before each
  change there, or the change failed.
- A mode switched in place to read-only and back to Auto keeps them
  writable.
- Their skills are offered after "$" too, as the thread's folder's
  are.
- Attaching or removing a repository while Codex runs resumes its
  session with your next message, as Claude Code's does. A thread
  with no other repositories works as before.
- Tests: unit tests; a desktop test (t157).

v2.64: What an organization allows Codex (round 45, feature 99; plan of record step 100). Feature 99 is done.
- Where an organization's requirements for Codex (its
  requirements.toml) don't allow what a thread's mode asks, such as
  full access, Codex falls back to what they allow. c3code now says
  so once, in plain words ("Your organization's requirements for
  Codex (set by ...) don't allow full access or working without
  asking: Codex works read-only, asking when it needs to."), on the
  desktop, in c3code-server, on the remote page and in c3 tui. Before,
  it showed Codex's own warnings, in Rust's words, and went on showing
  the mode chosen.
- A mode switched in place to one they don't allow no longer loses
  the next message to Codex's refusal: what isn't allowed isn't sent,
  and it's said what Codex goes on with.
- With no requirements, nothing changes. c3code asks Codex for them
  (configRequirements/read) as its session starts.
- Tests: unit tests; a desktop test (t156); server checks; a TUI
  check.

v2.63: Codex's commands that outlive the turn (round 44, feature 98; plan of record step 99). Feature 98 is done.
- A command Codex starts that is still running when its turn ends (a
  dev server, a watcher) is now one of the thread's background tasks,
  as Claude Code's are: listed under the thread (desktop), in the
  thread's tasks (c3code-server, the remote page) and in c3 tui's
  count. Before, it stayed a step of the turn that never finished.
- Its end is said in the thread, with its exit code and how its
  output ends ("A background command finished: npm run serve. Exit
  code 0. Its output ends: served 1 request."); its output after the
  turn isn't added as a step.
- Stop works on it as on Claude Code's: a click on its row on the
  desktop, Stop on the remote page, "Stop a background task" in c3
  tui. c3code asks Codex to stop it (its own
  thread/backgroundTerminals/terminate) and says it was stopped.
- Tests: unit tests; a desktop test (t155); server checks, with the
  remote page; a TUI check.

v2.62: Claude Code moved to another folder (round 43, feature 97; plan of record step 98). Feature 97 is done.
- "/cd <folder>" in the message box of a Claude Code thread now asks
  the running session to move there (Claude Code's own /cd), instead
  of sending it as a message. It's also "Move this thread to another
  folder..." in the desktop's Ctrl+K and c3 tui's palette (it puts
  "/cd " in the message box), and /api/cwd in c3code-server, which
  takes "/cd" as the desktop does.
- A move is said in the thread ("Claude Code moved to X.") and is the
  thread's folder from then: saved, and what the Git panel, the
  terminal and the next session use. Claude Code moves its transcript
  with it, so the thread resumes there.
- A folder Claude Code hasn't been trusted in is asked about, naming
  exactly the folder it named: the desktop asks Yes or No, the remote
  page shows "Trust the folder", c3 tui has "Trust the folder Claude
  Code asked about". No, and nothing moves.
- The same folder is said so; a folder that isn't there, or a move
  asked while it works, is said with Claude Code's own why.
- Tests: unit tests; a desktop test (t154); server checks, with the
  remote page; a TUI check.

v2.61: Claude Code's status (round 42, feature 96; plan of record step 97). Feature 96 is done.
- "/status" in the message box of a Claude Code thread now asks the
  session for Claude Code's own /status, instead of sending it as a
  message (which Claude Code answered "/status isn't available in
  this environment"). It's also "Claude Code's status" in the
  desktop's Ctrl+K and c3 tui's palette, and /api/status in
  c3code-server, which takes "/status" as the desktop does.
- The answer is said in the thread, its lines kept: each section
  (Session, Environment) and its rows, such as the version, the
  session, the login method, a base URL or proxy, the model and the
  MCP servers, as text a screen reader reads. A thread whose session
  isn't running starts it first, resumed; one that fails is said
  with why. Claude Code's alone: Codex has no status of its own.
- Tests: unit tests; a desktop test (t153); server checks, with the
  remote page; a TUI check.

v2.60: Sent to the background (round 41, feature 95; plan of record step 96). Feature 95 is done.
- While Claude Code runs a command or a subagent in the foreground
  (the turn waits on it), it can be sent to the background, as
  Claude Code's own Ctrl+B does: "Send to background: ..." in the
  desktop's Ctrl+K, "Send to background" in c3 tui's palette, the
  remote page's "To background" button beside Stop, and
  /api/background in c3code-server (whose thread now says what runs
  in the foreground, "foreground").
- c3code asks Claude Code (background_tasks) for that command alone.
  The thread says it ("Sent to the background: Run the slow tests.
  Claude Code goes on."), and Claude Code goes on with the turn. The
  command is one of the thread's background tasks from then: listed,
  its output to hand, Stop on it, and its end said, after the turn
  too. One that had finished already is said so.
- Tests: unit tests; a desktop test (t152); server checks, with the
  remote page's button; a TUI check.

v2.59: A question on the side, to Codex too (round 40, feature 94; plan of record step 95). Feature 94 is done.
- "/btw" and a question, or "Ask on the side..." in the palette
  (Ctrl+K), now works in a Codex thread as in a Claude Code one,
  while Codex works or between turns: on the desktop, through
  c3code-server (/api/thread/side and /btw in /api/send), on the
  remote page and in c3 tui. The answer is shown set apart ("On the
  side, Codex answered"), and neither the question nor the answer
  becomes part of the conversation.
- Codex answers it on a copy of the thread that it never saves
  (thread/fork, ephemeral), read-only and asking nothing, after the
  boundary Codex's own side chats use: what came before is for
  reference, nothing in it is to be carried on or changed. The
  earlier questions on the side and their answers go with the next.
  The thread's turn goes on; the copy's steps and token use aren't
  the thread's; the copy is closed after (thread/unsubscribe).
- A Codex thread with nothing in it yet says so: "There's nothing in
  this thread to ask about yet: send Codex a message first."
- A question on the side to a thread whose session isn't running
  starts it first (resumed), then asks, Codex's as Claude Code's.
- The palette's "Ask Claude Code on the side..." is now "Ask on the
  side...", on the desktop and in c3 tui.
- Tests: unit tests; a desktop test (t151) and the desktop's side
  question test (t145, whose Codex thread is now asked); server
  checks; a TUI check.

v2.58: Codex's subagents, when you turn them on (round 39, feature 93; plan of record step 94). Feature 93 is done.
- With Codex's subagents turned on (multi_agent_v2 in your Codex
  settings), what Codex sends for a subagent's own thread stays
  apart from the thread's: its reply, its steps, its token use and
  the end of its turn are no longer taken for the thread's own.
- Each subagent is one of the thread's tasks while it runs, by its
  task name, as "Codex subagent": under the thread on the desktop,
  in c3code-server's "tasks" and the list's count, on the remote
  page and in c3 tui. Its end is said in the thread with its last
  words ("A subagent finished: check_style. Style is clean...");
  one can go on after the turn, and its end is said then.
- Stop on one (the desktop's sidebar, the remote page, c3 tui's
  "Stop a background task...", /api/stop_task) stops it alone,
  through turn/interrupt for its thread; "A subagent was stopped"
  is said. The remote page and c3 tui offer no output for it.
- The stand-in Codex now names the thread it gave in its
  notifications, as Codex does.
- Tests: unit tests; a desktop test (t150); server checks (with the
  remote page); a TUI check. t150 looks for the running subagent
  until it's listed, rather than once a second after asking (on its
  first full run it looked too soon), and the stand-in's subagent
  runs six seconds, not three.

v2.57: A hook's output as it runs (round 38, feature 92; plan of record step 93). Feature 92 is done.
- While a Claude Code hook runs, what's running now says its last
  line of output so far, as Claude Code sends it (hook_progress):
  "Running the PreToolUse hook (lint): src/net.c: 2 warnings". On
  the desktop's status line, in c3code-server's "running", on the
  remote page and in c3 tui's message box title.
- A hook Claude Code names by its event and matcher
  ("PreToolUse:Bash") is said as "the PreToolUse hook for Bash".
- Tests: unit tests; the desktop's what's-running-now test (t124),
  the server checks (with the remote page) and the TUI check each
  check the hook's output as it comes.

v2.56: What Claude Code did to the repository, followed, everywhere else (round 37, feature 91b; plan of record step 92). Feature 91 is done.
- c3code-server: what Claude Code did to the repository is said in
  the thread, once, as on the desktop; the thread's JSON gives the
  last it did ("git_did": {"words", "at"}), kept with the thread.
- The remote page shows it beneath the thread's title, with when.
- c3 tui's status line ends "last:" and what it did.
- Tests: three server checks (with the remote page), a TUI check.

v2.55: What Claude Code did to the repository, followed: the engine and the desktop (round 37, feature 91a; plan of record step 91).
- When Claude Code says it committed, pushed, merged or rebased, the
  folder's git state is looked at then, not only when the turn ends.
- What it did is said in the thread, from what Claude Code says the
  command did: "Claude Code committed fc86089 on main and pushed
  main."; an amend or cherry-pick, a merge or rebase, and a pull
  request it made with gh (its number and link, and what was done to
  it) are said the same way. A screen reader hears it in the thread
  you're in.
- A push it made is followed as one made from c3code's commit dialog
  is: CI is watched when the project asks for it, and its pull
  request goes onto the thread's Linear issue.
- Tests: unit (the words, the signal, reading both, the engine), the
  stand-in Claude commits and pushes as Claude Code says it, desktop
  t149.

v2.54: Another model when Claude's fails, everywhere else (round 36, feature 90b; plan of record step 90). Feature 90 is done.
- c3code-server: GET /api/claude/fallback gives what's set ("" for
  none), Claude Code's models to choose and what it means; POST
  {"fallback": a model, or ""} sets it (the server's owner only),
  kept with the server's settings. Each Claude Code session starts
  with it; the switch is said in the thread in Claude Code's words,
  and the turn's "Done" line ends "on" the model it ran on. With none
  set, a turn that failed because its model did says where to choose
  one.
- The remote page: "If the model fails" beside a Claude thread's
  model: None, or "Go on with" each of Claude Code's models; what it
  means is said.
- c3 tui: Ctrl+K "Another model when Claude's fails", the same
  choices, the one set marked "(now)".
- Tests: unit (the engine remembers the model a turn ran on, and gives
  the hint only for a failure another model would have taken), six
  server checks (with the remote page), a TUI check.

v2.53: Another model when Claude's fails, the engine and the desktop (round 36, feature 90a; plan of record step 89).
- Ctrl+K "Another model when Claude's fails": None (the default, as
  before) or one of Claude Code's models, kept with c3code's
  settings. Each Claude Code session is started with it
  (--fallback-model; not when it's the thread's own model), so a
  turn whose model is unavailable, not allowed or overloaded goes on
  with the other one. Claude Code's words for the switch are said in
  the thread ("Switched to Sonnet 5.5 because ... is not available"),
  for that turn only (the next message tries the thread's model
  first), and a screen reader hears it; the turn's line ends "on"
  the model it ran on.
- With none set, a turn that failed because its model did says,
  after Claude Code's words, where to choose another.
- Tests: unit (the argument, the words, which failures), the stand-in
  Claude fails a model its environment names (switching with a
  fallback, as Claude Code does), desktop t148.

v2.52: Fast, chosen for a thread, everywhere else (round 35, feature 89b; plan of record step 88). Feature 89 is done.
- c3code-server: POST /api/thread/fast {"id", "fast": true or false}
  in a Claude Code or a Codex thread; kept with the thread. Claude
  Code's session resumes with it on the next message (refused while a
  turn runs); Codex's next turn asks for its fast tier. What the
  agent then says of it comes in the thread (on, or why it isn't).
  The thread's JSON gives the choice ("fast") and whether it runs
  fast now ("fast_on"). Other agents refuse it.
- The remote page: a "Fast" button beside Compacts, shown pressed
  while Fast is on; press it again to turn it off.
- c3 tui: Ctrl+K, "Turn Fast on or off".

v2.51: Fast, chosen for a thread, on the desktop (round 35, feature 89a; plan of record step 87).
- Ctrl+K, "Turn on Fast" (and "Turn off Fast"), in a Claude Code or a
  Codex thread. The choice is kept with the thread.
- Claude Code: its fast mode. Claude Code takes it only as a session
  starts ("fastMode" in its settings), so its session resumes with it
  on your next message (or after the turn that's running). The thread
  then says it's on, and a turn's line says it ran fast; or it says
  why it isn't, in plain words (it needs usage credits on your
  account, the model doesn't have it, it isn't available through this
  provider...).
- Codex: its fast tier, offered for a model that has one, from your
  next message, in Codex's words ("1.5x speed, increased usage").
  Some models run fast by themselves; the thread says so, and "Turn
  off Fast" asks Codex for its standard speed.
- "Fast" shows beside the model while it runs fast. A screen reader
  is told each of these.

v2.50: A message sent while it works, taken back, everywhere else (round 34, feature 88b; plan of record step 86). Feature 88 is done.
- c3code-server: POST /api/thread/unsteer {"id"} takes back the last
  message sent while Claude Code works that it hasn't taken in yet.
  What happens comes in the thread: taken back (not part of the
  conversation), taken in, or too late. The thread's JSON gives how
  many wait ("steer_waiting") and the last one taken back
  ("taken_back"). Codex threads refuse it: Codex takes them in at
  once; with none waiting, it says there's nothing to take back.
- The remote page shows "Take it back" while one waits; taken back,
  its text goes back in the message box (if that's empty).
- c3 tui: Ctrl+K, "Take back the message sent while it works".
- The desktop, the server and c3 tui say it in the same words (the
  core's turn_steer_words).

v2.49: A message sent while it works, taken back while it waits, on the desktop (round 34, feature 88a; plan of record step 85).
- Each message c3code sends Claude Code while it works now carries its
  own id, and Claude Code says when it takes it in (at its next step:
  after a tool, or when a long reply ends). The thread says so:
  "Claude Code took in your message: ...".
- Until then, Ctrl+K, "Take back the message sent while it works",
  asks Claude Code to drop the last one that still waits. Taken back,
  it isn't part of the conversation, the thread says so, and its text
  is back in the message box (if that was empty) to change or send
  again. If Claude Code had just taken it in, the thread says it was
  too late. A screen reader is told each of these.
- Only offered while a Claude Code thread has one waiting: Codex
  takes a message sent while it works at once.

v2.48: A question on the side, everywhere else (round 33, feature 87b; plan of record step 84). Feature 87 is done.
- c3code-server asks Claude Code on the side: POST /api/thread/side
  {"id", "question"}, or "/btw" and the question sent as a message
  (POST /api/send), while it works or between turns. It's never sent
  as a message. Its session starts (resumed) first if it isn't
  running.
- The question and the answer come in the thread, set apart ("On the
  side"). The thread's JSON says while one is being answered
  ("side_waiting") and gives the last answer ("side_last"). The
  earlier ones (since its session started, the last ten) go with the
  next. A second waits for the first; a third is refused until then.
  An error, or no answer, is said.
- Claude Code's commands (GET /api/commands) list /btw, so the remote
  page and c3 tui offer it as you type "/". The remote page tells a
  screen reader the answer, and says while it's being answered.
- c3 tui: Ctrl+K, "Ask Claude Code on the side...", puts "/btw " in
  the message box; sent, it says it was asked on the side.
- Codex and other agents' threads refuse it: it's Claude Code's.
- The desktop and c3code-server build the history the same way, in
  the core (providers/claude_stream).

v2.47: A question on the side, on the desktop (round 33, feature 87a; plan of record step 83).
- In a Claude Code thread, "/btw" and a question in the message box
  asks Claude Code on the side, as its own /btw does: while it works
  or between turns. Ctrl+K, "Ask Claude Code on the side...", puts
  "/btw " in the message box for you.
- Claude Code answers from the conversation so far, with no tools,
  and the turn goes on. Neither the question nor the answer becomes
  part of the conversation: the thread shows them set apart, under
  "On the side", and a screen reader is told the answer.
- The earlier questions on the side and their answers (since its
  session started, the last ten) go with the next one, so you can
  follow one up. A second question while the first is answered waits
  for it. If Claude Code isn't running, its session starts (resumed)
  first. An error, or no answer, is said.
- In a Codex or other agent's thread, "/btw" says it's Claude Code's
  and sends nothing.
- Still to come (87b, v2.48): the same in c3code-server, the remote
  page and c3 tui.

v2.46: Where Claude Code compacts, chosen everywhere else (round 32, feature 86b; plan of record step 82). Feature 86 is done.
- c3code-server keeps each Claude Code thread's choice and gives it
  to Claude Code in its one --settings, with the sandbox's. The
  thread's JSON gives the choice and the choices ("compact",
  "compact_words", "compact_choices"); POST /api/thread/compact
  {"id", "compact"} sets it: "" (Claude Code's own setting), a window
  in tokens, "auto" or "off".
- Off (or back on) goes to the running session at once. A window
  ends the session between turns, and it resumes with it on your next
  message; while a turn runs, it's refused until the turn is over.
- The remote page: a "Compacts" choice beside the model and mode.
- c3 tui: Ctrl+K, "Where Claude Code compacts...".

v2.45: Where Claude Code compacts, chosen for a thread, on the desktop (round 32, feature 86a; plan of record step 81).
- Ctrl+K, "Where Claude Code compacts...", on a Claude Code thread:
  Claude Code's own setting (as before: nothing given), a window of
  the thread's own (200K, 300K, 400K or 600K), the window Claude Code
  tunes for the model, or auto-compact off. It's kept with the thread.
- Auto-compact off (or back on) goes to the running session at once,
  and the meter says "won't compact". A window is something Claude
  Code takes only as a session starts, so the session resumes with it
  on your next message (its conversation kept); the meter then says
  where it compacts.
- When it won't compact by itself and is getting full, the offer says
  so: "Context 82% full, auto-compact is off — Compact now".
- c3code gives Claude Code one --settings: Claude Code uses only the
  last one it's given, so a project's sandbox policy and where it
  compacts go in the same one. Its quotes now work on Windows as well
  as under a shell.
- Still to come (86b, v2.46): the same in c3code-server, the remote
  page and c3 tui.

v2.44: How full, by Claude Code's own measure, everywhere else (round 31, feature 85b; plan of record step 80). Feature 85 is done.
- c3code-server now asks Claude Code after each turn, as the desktop
  has since v2.43, and keeps its window and where it compacts for each
  thread (in its index, so a restart keeps them). The thread's JSON
  and the threads list give them as "context": the tokens, the window,
  the percentages, the words ("Context 85% · compacts at 92%", or
  "won't compact"), and whether it's getting full.
- The remote page says it under the thread's title, with "Claude Code
  will compact it by itself soon" near where it compacts, or "it's
  getting full, and Claude Code won't compact it by itself" at 80%
  when auto-compact is off.
- c3 tui's status line says it too ("Context 85% · compacts at 92%,
  soon"). Neither showed how full a thread was before.

v2.43: How full, by Claude Code's own measure, on the desktop (round 31, feature 85a; plan of record step 79).
- The context meter measured against the model's window, but Claude
  Code fills a window of its own: an auto-compact window (what
  /autocompact and /config's new Auto-compact row save, and since
  Claude Code 2.1.334 a default of about 400K on most 1M models)
  lowers it, and it compacts by itself before the end. With a 400K
  window the meter said 37% as Claude Code compacted, and the
  "getting full" offer never came.
- After each turn c3code now asks Claude Code (get_context_usage,
  which it answers itself, with no call to the model) for its window
  and where it compacts. The meter goes by them and says so:
  "Context 42% · compacts at 92%", or "won't compact" when
  auto-compact is off.
- The "getting full" offer comes near where it compacts ("Context 85%
  full, compacts at 92% — Compact now"), or at 80% of the window when
  it won't compact by itself. The insights page goes by the same
  numbers.
- Still to come (85b, v2.44): the same in c3code-server, the remote
  page and c3 tui, which show no fullness today.

v2.42: Why Claude Code didn't start, from Claude Code (round 30, feature 84; plan of record step 78).
- When Claude Code can't start (the thread's folder is gone, Git for
  Windows is missing, a settings file isn't valid JSON, approvals
  skipped as root, a sign-in or the updated terms to answer...), it
  says why as a reason, not only in its error output. c3code now asks
  it for that and says its own words in the thread, "Claude Code
  didn't start: ...", with the fix for the reasons a c3code user
  meets (a broken config file: the file, and the backup Claude Code
  found to check first).
- A turn that fails says Claude Code's words too, where it said only
  "Turn failed (error_during_execution)" or "Stopped in 0.0s".
- A conversation Claude Code no longer has (its file deleted or
  moved) is forgotten, and the next message starts a new one. The
  desktop used to forget it whenever Claude Code didn't start, even
  when only the folder or a file was the trouble; c3code-server never
  did, so such a thread failed on every message.
- On the desktop, c3code-server, the remote page and c3 tui.

v2.41: A rule Claude Code keeps, forgotten, from c3code-server, the remote page and c3 tui (round 29, feature 83b; plan of record step 77b).
- GET /api/permissions also lists the rules Claude Code keeps in a
  settings file (each one's kind, where it's kept, and its text), and
  how many are for this session only. POST /api/permissions/forget
  takes one of them out of its file, the rest of the file as it was;
  the server asks Claude Code again, and the thread says once it no
  longer has the rule. Only the thread's owner can do it: it changes a
  settings file on the server's computer, which may be the owner's own.
- The remote page's "What may the agent do here?" has a Forget button
  by each such rule; c3 tui has "Forget a rule Claude Code keeps...".
- The desktop says the same words as the server (they're shared now).

v2.40: A rule Claude Code keeps, forgotten, on the desktop (round 29, feature 83a; plan of record step 77a).
- "Always allow" in an approval sends Claude Code's own suggestion
  back, and most of those are kept for good in the project's
  .claude/settings.local.json. c3code showed the rules ("What may the
  agent do here?") but couldn't take one back. Now "Forget a rule
  Claude Code keeps..." in the palette lists the rules kept in a
  settings file (yours, the project's, the project's local one), what
  each does and where it's kept. One chosen is taken out of that file,
  the rest of the file as it was (indents, comments and line endings
  kept; if what's left wouldn't read as the same settings, it's left
  alone). Claude Code reads the file again within a second or two, and
  the thread says once it no longer has the rule. Rules for this
  session only end with it, and are listed, not offered.
v2.39: Claude Code's steps said by what they do (round 28, feature 82; plan of record step 76).
- A Claude step is its tool's name and one detail, found among a few
  common fields (a file, a command, a pattern, an address, a query, a
  description). Ten of the tools Claude Code 2.1.332 offers have none
  of them, so their steps were a bare name. Now each says its own:
  Skill the skill, ScheduleWakeup "in 20 min: <reason>", CronCreate
  the schedule and its prompt, SendMessage "to <who>", NotebookEdit
  the notebook, ExitWorktree "keep it" or "remove it", and so on
  (TaskCreate its subject, TaskUpdate "#3 completed", ReportFindings
  how many), everywhere: the desktop, c3code-server, the remote page,
  c3 tui, Markdown export and search.

v2.38: Codex's web searches and the images it views (round 27, feature 81; plan of record step 75).
- Codex searches the web and views images with its default settings;
  c3code-server, the remote page and c3 tui showed neither, and the
  desktop showed every web step as a search. Now each is a step
  everywhere, named as Claude's are: WebSearch with what it searched
  for, WebFetch with the page it opened (or "'<text>' in <url>" for
  text it found in one), and ViewImage with the image's path.
- On the desktop, the image's path is a link that opens it.

v2.37: Codex's Plan mode, part two (round 26, feature 80, slice 80b; plan of record step 74b).
- c3code-server: a Codex thread's modes include plan (read-only,
  its turns in Plan mode); the mode it was in before is kept for
  Implement, across restarts.
- Codex's questions say "Codex asks you", and /api/thread's question
  has kind "codex"; answers say "Sent your answers to Codex.".
- Codex's plan comes in the thread as "Codex's plan, for you to
  approve"; the approval carries "codex_plan" and the mode Implement
  goes back to ("plan_mode"). Implement (choice 0) goes back to it
  and sends "Implement the plan."; Keep planning (choice 2) sends
  your words ("message"), still in Plan mode.
- The remote page: "Codex's plan, for you to approve", with
  "Implement, back to <mode> mode" and Keep planning with your words;
  its question window says "Codex asks you".
- c3 tui: "Codex's plan, for you to approve", with "Implement (<mode>
  mode)" and Keep planning (what's in the message box); "Codex asks
  you" and "Sent to Codex.".

v2.36: Codex's Plan mode, part one (round 26, feature 80, slice 80a; plan of record step 74a).
- A Codex thread has a fifth mode, plan: Codex explores, asks, and
  gives a plan, changing nothing. Its turns say Plan mode to Codex
  (collaborationMode), with a read-only sandbox: Codex's Plan mode
  alone doesn't stop changes (it wrote a file when tried).
- Codex's own questions (one to three, each a choice with what it
  means, and your own words too) come in the window Claude's do,
  "Codex asks"; before, c3code refused them.
- Its plan comes in the thread in full, to approve: Implement goes
  back to the mode you were in before Plan (auto if none) and sends
  "Implement the plan.", in Default mode; Keep planning sends what's
  in the message box, still in Plan mode. As Codex's own app does.
- The core's, so c3code-server gets it too; its checks, the remote
  page and c3 tui come in 80b.

v2.35: When an MCP server asks, under Codex, part two (round 25, feature 79, slice 79b; plan of record step 73b).
- c3code-server: Codex's ask to run an MCP tool says what it is
  ("Waiting for approval to run an MCP tool: asker's tool deploy:
  target web-1"); the approval in /api/thread carries "mcp" and
  "always_label" ("Allow for this thread"), and "always" only when
  Codex offers the thread. Choosing it says "Codex won't ask again for
  this tool in this thread". When Codex takes an approval back, it says
  Codex (it used to say Claude).
- The remote page: "Allow this MCP tool?", with Allow, "Allow for this
  thread" and Deny.
- c3 tui: "Wants to run an MCP tool", with Yes, For this thread and No.
- An MCP server's own question, under Codex, already worked on all
  three (it's the same question that waits as Claude Code's); now
  checked there.
- Round 25 is done.

v2.34: When an MCP server asks, under Codex, part one (round 25, feature 79, slice 79a; plan of record step 73a).
- Codex asks before it runs an MCP tool, and c3code used to say no for
  you: the tool never ran (the model was told "user rejected MCP tool
  call"). Now it's an approval like a command's: "Waiting for approval
  to run: asker's tool deploy: target web-1", with Allow, "Allow for
  this thread" (Codex doesn't ask again for that tool in the thread),
  and Deny. The project's rules for commands don't apply to it.
- An MCP server's own question, under Codex (a few values to fill in,
  or a link to open), is the same form Claude Code's are shown in;
  before, it was declined for you.
- When Codex takes back what it asked (the turn interrupted, say), the
  approval or the question goes.
- The core's, so c3code-server gets it too; its checks come in 79b.
- Round 25 (when an MCP server asks, under Codex) is researched and
  written into ROADMAP: found by running Codex 0.172.0 itself against a
  stand-in for the model.

v2.33: A project's MCP servers for Codex, whole (round 24, feature 78; plan of record step 72).
- Codex gets the project's MCP servers (and the team packs') whole:
  each server's environment (where its API key usually is) and servers
  reached by a URL, with their headers. Before, it got only each
  server's command and arguments, so one that needed its environment
  failed under Codex, and one reached by a URL wasn't there at all.
- They go to Codex over its connection (in its thread's settings), not
  on its command line, where other users of the machine could read
  them. On the desktop and c3code-server alike.
- Round 24 is done.

v2.32: Codex's own goal, part two (round 23, feature 77, slice 77b; plan of record step 71b).
- c3code-server: POST /api/codex_goal gives a Codex thread a goal (with
  a token budget if you give one), or pauses, resumes or clears it; the
  thread's JSON has it ("codex_goal": its status, its use, in words),
  its status is said in the thread as it changes, and its turns show as
  the thread working.
- The remote page: "Codex's goal..." under a Codex thread: give it one
  (from the message box), or how it stands, with Pause, Resume, Clear.
- c3 tui: "Give Codex a goal..." (from the message box) and "Pause,
  resume or clear Codex's goal..." in the palette.
- Round 23 is done. Round 24 (a project's MCP servers for Codex, whole and
  off the command line) is researched and written into ROADMAP.

v2.31: Codex's own goal, part one (round 23, feature 77, slice 77a; plan of record step 71a).
- "Give Codex a goal..." on a Codex thread: type the goal in the
  message box, pick a token budget (or none), and Codex works toward
  it by itself, turn after turn. Its turns show as the thread working;
  what's running now says the goal's use so far ("Codex's goal: 8,400
  tokens of 100,000, 4 s so far").
- The thread says when its status changes: complete, paused, blocked
  (it needs something from you), out of budget or usage.
- "Pause Codex's goal", "Resume Codex's goal", "Clear Codex's goal".
  c3code's own goals ("Work toward a goal...") are unchanged.
- Also: a turn Codex starts by itself is taken as the thread's turn.

v2.30: A turn's changes without git, part two (round 22, feature 76, slice 76b; plan of record step 70b).
- c3code-server: in a folder that isn't a git repository, the change
  summary after a turn comes from the agent, as on the desktop, with
  the files ("1 file changed, +2 −1 (app.js)"). The remote page and
  c3 tui show it in the conversation, where they show git's.
- Round 22 is done. Round 23 (Codex's own goal) is researched and
  written into ROADMAP.

v2.29: A turn's changes without git, part one (round 22, feature 76, slice 76a; plan of record step 70a).
- In a folder that isn't a git repository, the change summary after a
  turn ("1 file changed, +2 −1", with the files) now comes from the
  agent: Codex's diff of the turn, counted; Claude Code's own account
  of the files it changed in that turn (asked as the turn ends).
  Before, it said nothing there. In a repository, git's stays.
- It isn't a link there, as there's no git diff to open.

v2.28: Codex reviews the changes, part two (round 21, feature 75, slice 75b; plan of record step 69b).
- c3code-server: GET /api/review lists what Codex can review on a Codex
  thread (what's not committed, this branch against the default one,
  the last commit); POST /api/review starts one, as the thread's turn,
  and its review comes as its reply. In a folder that isn't a
  repository, Codex says why it can't.
- The remote page: "Have Codex review the changes..." under a Codex
  thread, with those choices.
- c3 tui: "Have Codex review the changes..." in the palette.
- Round 21 is done. Round 22 (a turn's changes where there's no git) is
  researched and written into ROADMAP.

v2.27: Codex reviews the changes, part one (round 21, feature 75, slice 75a; plan of record step 69a).
- "Have Codex review the changes..." in the command palette, on a
  Codex thread: what's not committed, this branch against the default
  one, or the last commit. Codex's own review (review/start, on the
  thread); in a folder that isn't a repository, Codex says why it
  can't.
- While it runs, the status line says Codex is reviewing (or the step it
  runs); its review comes as its reply, under a heading ("Codex's
  review of what's not committed"), and the thread goes on as before.
  If Codex can't (nothing to review), it says why.

v2.26: What Codex says while it works, part two (round 20, feature 74, slice 74b; plan of record step 68b).
- c3code-server says an MCP tool's progress and a held reply in what's
  running now, as the desktop does, and the faster-model note in the
  thread; the remote page under the thread, c3 tui in the message
  box's title (they say what's running now from the same words).
- Round 20 is done. Round 21 (Codex reviews the changes) is researched
  and written into ROADMAP.

v2.25: What Codex says while it works, part one (round 20, feature 74, slice 74a; plan of record step 68a).
- An MCP tool's progress is said with the step, in what's running now
  ("Running MCP github.search_issues: Fetched 80 of 120 issues").
- While Codex holds a reply for a safety check, the status line says
  so ("Codex is checking the reply before it shows it (cyber)"), until
  the reply comes; before, the turn looked stuck. If Codex names a
  faster model whose replies aren't held, the thread says so once.

v2.24: Thinking as it goes, part two (round 19, feature 73, slice 73b; plan of record step 67b).
- c3code-server says the model's thinking in what's running now (the
  threads' JSON and their events), as the desktop does; the remote page
  under the thread, c3 tui in the message box's title.
- Round 19 is done. Round 20 (what Codex says while it works) is
  researched and written into ROADMAP.

v2.23: Thinking as it goes, part one (round 19, feature 73, slice 73a; plan of record step 67a).
- While the model thinks, the status line says so, where it says
  what's running now: Claude Code with about how much so far
  ("Thinking, about 5,100 tokens so far"), Codex with the heading of
  its summary as it comes ("Thinking: Checking the build script").
- It goes once the model replies, starts a step, or the turn ends.
  A screen reader reads it through the status bar, as before.
- Also: the unit checks that start a fake server wait until it answers,
  not a fixed 0.7 s (a busy machine could outlast it; ROADMAP).

v2.22: A declined request, part two (round 19, feature 72, slice 72b; plan of record step 66b).
- c3code-server: a request the model declined, no other model taking
  it, is said in the thread as an error; the thread's JSON (and the
  list's) has it as "declined" until your next message.
- The remote page and c3 tui put it back in the message box (if it's
  empty), to change and send again.
- A fallback's taken-back reply is said the same way as on the desktop.

v2.21: A declined request, part one (round 19, feature 72, slice 72a; plan of record step 66a).
- When the model declines your request and no other model takes it,
  Claude Code says so, and so does c3code now (before, the turn just
  ended): in the thread, as an error, with why if it gave it, and your
  request back in the message box to change and send again.
- When another model does take it, the reply the first one began is
  taken back; c3code says so where it switched models, so the
  half-reply above isn't read as the answer.
- Also: the unit checks of the traces' export use ports nothing else
  uses (they could reach a desktop test's fake server; ROADMAP).

v2.20: A rewind's files without git, part two (round 18, feature 71, slice 71b; plan of record step 65b).
- c3code-server starts Claude Code with its own file checkpoints on.
- GET /api/rewind_files says which files a rewind there puts back:
  c3code's checkpoint, or, where there's none, Claude Code is asked (a
  dry run) and its answer follows shortly. POST /api/rewind with
  "files": true has Claude Code put them back, and the new thread
  says which went back.
- c3 tui: the rewind question says which files go back.
- The remote page has no rewind, so nothing changed there (ROADMAP,
  step 65b).
- Also: the question says "This file goes back as it was then" for
  one file, not "These 1 file go back".
- Also: c3 tui's dialogs are as tall as their words, wrapped: a long
  question (a rewind's, now that it lists files) lost its last line.
- Round 18 is done. Round 19 (a declined request; thinking as it goes)
  is researched and written into ROADMAP.

v2.19: A rewind's files without git, part one (round 18, feature 71, slice 71a; plan of record step 65a).
- c3code starts Claude Code with its own file checkpoints on.
- A rewind where c3code took no checkpoint (no git) asks Claude Code
  first, as a dry run, which files it would put back: the question
  lists them, with the lines undone, and says only the files Claude
  Code changed itself go back. If it can't, it says why, and only the
  conversation is rewound, as before.
- Once you say yes, Claude Code puts them back, and the new thread
  says which went back. (Its session is started again, resumed, to
  ask, if it isn't running.)

v2.18: A Codex skill turned off or on, part two (round 17, feature 70, slice 70b; plan of record step 64b).
- c3code-server: GET /api/commands?all=1 lists a Codex thread's skills,
  on and off; POST /api/skill turns one off or on, and what took
  effect is said in the thread.
- The remote page: "Turn a Codex skill off or on..." under a Codex
  thread: each skill, on or off, with a button to turn it the other way.
- c3 tui: "Turn a Codex skill off or on..." in the palette.
- Round 17 is done.

v2.17: A Codex skill turned off or on (round 17, feature 70, slice 70a; plan of record step 64a).
- Ctrl+K, "Turn a Codex skill off or on..." lists the thread's Codex
  skills, with a check by the ones that are on; one chosen is turned
  the other way (skills/config/write), and what took effect is said in
  the thread.
- A skill that's off isn't offered in the "/" menu (as before), but it
  stays in this list, to turn on again.

v2.16: Codex takes on Claude Code's setup, part two (round 17, feature 69, slice 69b; plan of record step 63b).
- c3code-server: GET /api/setup_from_claude asks a Codex thread what it
  finds, and a moment later says its items; POST with the chosen ones
  brings them over, and how it went is said in the thread.
- The remote page: "Set Codex up like Claude Code..." under a Codex
  thread: a checklist, then "Bring them over".
- c3 tui: "Set Codex up like Claude Code..." in the palette: what it
  found, then all but past conversations, everything, or only one.

v2.15: Codex takes on Claude Code's setup (round 17, feature 69, slice 69a; plan of record step 63a).
- Ctrl+K, "Set Codex up like Claude Code..." in a Codex thread asks
  Codex what it finds of Claude Code's setup, in this project and your
  home (externalAgentConfig/detect): CLAUDE.md (as AGENTS.md), skills,
  MCP servers, hooks, commands, subagents, memory, past conversations.
- It's listed with what each is and where, all chosen but past
  conversations; Space chooses or leaves one, Enter brings the chosen
  ones over (externalAgentConfig/import). How it went is said in the
  thread, kind by kind, with why what didn't come over didn't.
- Nothing is brought over unasked.

v2.14: A rewind the agent remembers, part two (round 16, feature 67, slice 67b; plan of record step 62b).
- c3code-server: each turn's own ids are kept with the thread (out of
  sight); POST /api/rewind forks the agent's own session up to there,
  as the desktop does, and says which in the new thread. If the agent
  refuses, the thread starts afresh with the conversation so far, said,
  and the message goes again.
- The remote page and c3 tui: their rewinds say how the agent goes on.
- Round 16 is done.

v2.13: A rewind the agent remembers (round 16, feature 67, slice 67a; plan of record step 62a).
- A rewind's "Rewound:" thread now goes on from the agent's own session,
  up to there, instead of starting afresh with an account of the
  conversation. Claude Code resumes its session as a fork, up to the
  last entry before that turn (--resume-session-at), and checks that
  it drops only that turn (--resume-drops-turn). Codex forks its thread
  and cuts the fork before that turn (thread/revert).
- c3code keeps each turn's own ids for this: Claude Code's last entry
  before it, and the turn's prompt (each message c3code sends now has
  its own uuid); Codex's turn id.
- The thread says which: "goes on from its own session, up to there",
  then that it took. If the agent refuses, or the turn is from before
  this release, it starts afresh with the conversation so far, as
  before, and says why.

v2.12: Claude Code's own model list, part two (round 16, feature 68, slice 68b; plan of record step 61b).
- c3code-server keeps Claude Code's own model list (claude_models.json
  in its data folder); a Claude thread's JSON lists the models to pick
  from ("models").
- The remote page: a Model picker under the thread.
- c3 tui: "Use another model on this thread..." lists them, each with
  what it's for; or type a model's id, as before.

v2.11: Claude Code's own model list (round 16, feature 68, slice 68a; plan of record step 61a).
- The model picker for a Claude thread lists the models Claude Code
  itself offers (from its initialize answer), each with its name and
  what it's for, so a new model shows up without a new c3code. Kept in
  index.json; until a session has said, the list c3code had.
- The effort picker lists only the levels that model takes; choosing a
  model drops an effort it doesn't.
- A thread's model is shown by its name ("Opus 5.5").

v2.10: What's running now, part two (round 15, feature 66, slice 66b; plan of record step 60b).
- c3code-server: a thread's JSON and its events say what's running now
  ("running"), each second a step's time goes on.
- The remote page: under the thread, with the turn's other news.
- c3 tui: in the message box's title while the agent works.
- Round 15 is done.

v2.09: What's running now (round 15, feature 66, slice 66a; plan of record step 60a).
- While the agent works, the status line says what's running, after the
  turn's time: a hook while it runs ("Running the PreToolUse hook
  (lint)"); then the step, with how long so far once it's been 3
  seconds (Claude Code's own count, tool_progress), or a Codex command's
  last line of output as it comes. Nothing once it's done; its whole
  output is in the thread, as before.
- The status line is now a status bar for a screen reader: its "read
  the status bar" command reads it.

v2.08: What the agent may do here, part two (round 15, feature 65, slice 65b; plan of record step 59b).
- c3code-server: GET /api/permissions asks the thread's agent, and a
  moment later says its answer (for Codex, the thread's own mode first).
- The remote page: "What may the agent do here?" under the thread.
- c3 tui: "What may the agent do here?" in the palette.

v2.07: What the agent may do here (round 15, feature 65, slice 65a; plan of record step 59a).
- Ctrl+K, "What may the agent do here?" asks the thread's agent and
  says the answer in the thread. Claude Code (list_permission_rules):
  its rules by allowed without asking, asks you first and never
  allowed, each with its reading and where it's set; the extra folders
  it may use; any settings file it skipped, and why.
- For Codex (config/read): the thread's own mode first (c3code's mode
  wins over Codex's settings), then what Codex's settings say: when it
  asks, its sandbox, the extra folders it may write in, network, and
  the file each is set in.
- Fixed: "Which hooks run here?" showed its list under the heading
  "Context"; it's "Hooks here" now.

v2.06: Codex's sandbox on Windows (round 15, feature 64, slice 64a; plan of record step 58a).
- When a Codex thread's session opens, c3code asks Codex whether its
  sandbox on Windows is set up. If it isn't (or needs setting up again
  after an update), the thread says so once, with what it's for and how
  to set it up.
- Ctrl+K, "Set up Codex's sandbox as an administrator" (Windows asks
  first; the stronger one) or "Set up Codex's sandbox as you" (for when
  an administrator's setup is blocked). The thread says how it went.
- The agent doctor says whether Codex's sandbox is set up.
- This is the whole of feature 64: c3code-server and c3 tui run on
  Linux and macOS, where Codex has no Windows sandbox.

v2.05: A message while it works, part two (round 14, feature 61, slice 61b; plan of record step 57b).
- c3code-server: a message sent while a Claude or Codex thread works
  goes into the running turn (POST /api/send answers
  "while_working": true), and the thread says "Sent while it works: it
  takes it at its next step." If Codex's turn had just ended, it goes
  as the next message, said.
- The remote page: while the agent works, the message box says
  "Message while it works: it takes it at its next step".
- c3 tui: while the agent works, the message box's title says "Enter
  sends it in now".
- Round 14 is done.

v2.04: A message while it works (round 14, feature 61, slice 61a; plan of record step 57a).
- While a Claude or Codex thread works, Enter now sends your message
  into the running turn, instead of queueing it for after: Claude Code
  takes it at its next step (priority "next"), Codex by turn/steer.
  The thread says so: "Sent while it works: it takes it at its next
  step."
- If Codex's turn had just ended, the message goes as your next one.
- ACP agents, and messages with images or a command's output, queue
  as before.
- Fixed: when Codex refused "Which hooks run here?", the thread didn't
  say why.

v2.03: Which hooks run, part two (round 14, feature 62, slice 62b; plan of record step 56b).
- c3code-server: GET /api/hooks asks the thread's agent, and a moment
  later says its list.
- The remote page: "Which hooks run here?" under the thread.
- c3 tui: "Which hooks run here?" in the palette.

v2.02: Which hooks run (round 14, feature 62, slice 62a; plan of record step 56a).
- Ctrl+K, "Which hooks run here?" asks the thread's agent (Claude Code's
  get_hooks_listing, Codex's hooks/list) and says its list in the
  thread: each hook's event, matcher, what it runs and where it's set;
  those turned off; Codex's hooks not trusted yet; a hooks file it
  couldn't read.

v2.01: The agents' warnings about their own setup, part two (round 14, feature 63, slice 63b; plan of record step 55b).
- c3code-server says them in the thread, as the desktop does (the same
  core), and the remote page and c3 tui show them in the conversation.
  This release adds the checks for that; the code came with v2.00.

v2.00: The agents' warnings about their own setup (round 14, feature 63, slice 63a; plan of record step 55a).
- Codex's warnings are said in the thread as they come: a settings file
  it couldn't read (which file, which line, and its advice), folders
  that anyone on the computer can write to (its sandbox can't protect
  them), and its safety checks' warnings.
- Claude Code's own notices are said too; its high-priority ones as
  warnings, announced for a screen reader.

v1.99: How much of your plan is used, part two (round 13, feature 58, slice 58b; plan of record step 54b). Round 13 is done.
- c3code-server: GET /api/plans (the owner's) asks Claude Code and
  Codex, each in a short process of its own, and says each once it
  answers.
- The remote page: "Your plans" on its home view, with "How much is
  used?".
- c3 tui: the spending view (Ctrl+S) ends with your plans.
- Round 14 is planned in ROADMAP: the agents' warnings about their own
  setup, which hooks run, and a message while it works.

v1.98: How much of your plan is used (round 13, feature 58, slice 58a; plan of record step 54a).
- Usage (in the command palette) now ends with "Your plans": for
  Claude Code and Codex, each window (five hours, the week, per model),
  how much is used and when it resets. c3code asks the agents
  themselves (Claude Code's get_usage, Codex's account/rateLimits/read),
  each in a short process of its own: no session needed, no tokens.
- The agent doctor says the same under each agent.
- An API key, or a cloud provider: "no plan limits apply here".

v1.97: What's in the context, from Claude Code, part two (round 13, feature 59, slice 59b; plan of record step 53b).
- c3code-server: GET /api/context, for a Claude thread whose session
  runs, asks Claude Code: it answers "asking" with c3code's estimate,
  and asked again a moment later, Claude Code's own count ("own").
- The remote page: "What's in the context?" under the thread.
- c3 tui: "What's in the context?" waits a moment for Claude Code's own
  count.

v1.96: What's in the context, from Claude Code (round 13, feature 59, slice 59a; plan of record step 53a).
- In a Claude thread whose session runs, Ctrl+K, "What's in the
  agent's context?" now says Claude Code's own count
  (get_context_usage): how much of its window is in use, on which
  model; each part (system prompt, tools, memory files, messages...);
  what loads only when it's used; what's kept free for compacting; the
  room left; the memory files; the MCP tools by server.
- Otherwise (no session yet, or Codex) it's c3code's estimate, as
  before. If Claude Code can't say, the estimate says why.

v1.95: A background task's output, part two (round 13, feature 60, slice 60b; plan of record step 52b).
- c3code-server: POST /api/task_output asks Claude Code for a
  background task's output; the thread's "task_output" has the answer.
- The remote page: Output beside each background task's Stop. Its
  output shows under the thread, asked again every three seconds while
  the task runs, and once more when it ends.
- c3 tui: Ctrl+K, "Show a background task's output..." lists them; the
  one chosen shows its last lines in a box, asked again as it runs. Esc
  closes it.

v1.94: A background task's output (round 13, feature 60, slice 60a; plan of record step 52a).
- While one of Claude Code's background tasks runs in a thread, Ctrl+K,
  "Show the output of Run the full test suite" opens a window with the
  end of what it wrote (get_task_output: the last 8 KB). c3code asks
  again every three seconds while it runs, and once more when it ends.
- Escape closes it. Its text box is named for a screen reader.

v1.93: The mode switched in place, part two (round 13, feature 57, slice 57b; plan of record step 51b).
- c3code-server: POST /api/thread/mode switches a thread's mode, in
  place when its session runs (Claude Code: set_permission_mode; Codex:
  with your next message), else from its next message. The thread says
  its mode and the modes to switch to.
- The remote page: a Mode picker under the thread.
- c3 tui: Ctrl+K, "Switch this thread's mode..." lists the modes, the
  current one marked; Enter switches.

v1.92: The mode switched in place (round 13, feature 57, slice 57a; plan of record step 51a).
- The mode picker isn't locked while an agent runs. In a Claude
  thread, a new mode goes to the running session (set_permission_mode)
  and is said, with no restart; during a turn, it's sent when the turn
  ends. If Claude Code refuses it, that's said and the picker goes back.
- In a Codex thread, the new mode's approval and sandbox go with your
  next message (turn/start takes them), said at once.

v1.91: MCP servers fixed from c3code, part two (round 12, feature 54, slice 54b; plan of record step 50b). Round 12 is done.
- c3code-server: the thread says which MCP servers are in trouble and
  how to fix each; /api/mcp_fix signs one in, starts it again, or turns
  it off for the session. The sign-in's link is shown, not opened, as
  the browser is on another machine.
- Signing in on another machine: open the link and sign in; your
  browser ends on a localhost page that doesn't load. Paste that page's
  address back, and c3code-server hands it to the agent
  (`mcp_oauth_callback_url`), which finishes the sign-in.
- The remote page: under the thread, each server in trouble with Sign
  in, Start it again and Turn it off; the link, and a box for the
  address it ended on.
- c3 tui: Ctrl+K, "Fix an MCP server..." lists the fixes for each; a
  sign-in shows its link and asks for the address it ended on.
- Round 13 is planned in ROADMAP: the mode switched in place, a
  background task's output, Claude Code's own account of its context,
  and how much of your plan is used.

v1.90: MCP servers fixed from c3code, part one (round 12, feature 54, slice 54a; plan of record step 50a).
- Where a thread says an MCP server needs signing in or didn't start,
  it says how to fix it there and then: Ctrl+K, then "Sign in to the
  MCP server github", "Start the MCP server db again", or "Turn the MCP
  server github off for this session".
- Signing in opens the server's page in your browser. c3code asks the
  agent every few seconds until it's connected (ten minutes at most),
  then says so; what needs you lets it go.
- Claude Code does all three. Codex signs a server in and reloads its
  servers; it can't turn one off for a session.
- The desktop first; c3code-server, its page and c3 tui are next
  (v1.91, slice 54b).

v1.89: A model switched in place, part two (round 12, feature 55, slice 55b; plan of record step 49b).
- c3code-server switches the model of a Claude thread whose session is
  running in that session, with no restart (/api/thread/model), and
  says how it went in the thread. A model it refuses is said with why,
  and the thread stays on the model it had. During a turn it waits for
  the turn to end, where it used to refuse.
- In c3 tui: Ctrl+K, then "Use another model on this thread...", asks
  for the model's id (opus, sonnet, haiku, a full id, or empty for the
  agent's default).
- That finishes feature 55.

v1.88: A model or an effort switched in place, part one (round 12, feature 55, slice 55a; plan of record step 49a).
- In a Claude thread whose session is running, a model or an effort
  chosen (Ctrl+M) switches in that session, with no restart: Claude
  Code takes it and goes on. It's said in the thread ("Claude Code
  switched to sonnet in place").
- During a turn, the switch waits for the turn to end.
- Model routing in a staged loop (the quick model for Execute, the deep
  one around it) switches the same way, where it used to start the
  session again.
- A model Claude Code refuses is said with why (no such model, not for
  this account, signed out...), and the thread stays on the model it had.
- Back to the default effort, Ultra Code, or a local model still start
  the session again, as before.
- The desktop first; c3code-server and c3 tui are next (v1.89, slice
  55b).

v1.87: One background task stopped, part two (round 12, feature 56, slice 56b; plan of record step 48b).
- c3code-server stops one of Claude Code's background tasks
  (/api/stop_task); a task says "stopping" until it has.
- On the remote page, each background task under a thread has a Stop
  button. In c3 tui: Ctrl+K, then "Stop a background task...", lists
  them; Enter stops the one chosen.
- Fixed in c3 tui: typing a command's own name in Ctrl+K picks that
  command. It used to be read as a request from its first word, so
  typing "stop a background task" stopped the turn.
- That finishes feature 56.

v1.86: One background task stopped, part one (round 12, feature 56, slice 56a; plan of record step 48a).
- Each of Claude Code's background tasks listed under its thread can be
  stopped on its own: click it (it says Stop when the pointer is on it;
  a screen reader's default action is Stop). It says "stopping..."
  until Claude Code says it ended, and then the thread says it was
  stopped.
- Stop (the turn's) now ends only the turn: background tasks go on,
  to be stopped one at a time, as Claude Code does for a client that
  offers this.
- The desktop first; c3code-server, its page and c3 tui are next
  (v1.87, slice 56b).

v1.85: Signing in from c3code, part two (round 11, feature 52, slice 52b; plan of record step 47b).
- c3code-server signs its own agents in, though no browser opens where
  they run. For Claude Code it shows its sign-in link; sign in on any
  device, then paste back the code the page shows. For Codex it shows a
  link and a code to type there. It says when it's done, with the
  account.
- On the remote page, Sign in: Claude Code or Codex; the link, the code
  and a box for Claude Code's code show there. In c3 tui: Ctrl+K, then
  "Sign in to Claude Code (on the server)" or "... Codex ...".
- Only the server's owner can sign its agents in (/api/signin).
- That finishes feature 52, and round 11.

v1.84: Signing in from c3code, part one (round 11, feature 52, slice 52a; plan of record step 47a).
- Ctrl+K, then "Sign in to Claude Code" or "Sign in to Codex": c3code
  opens the agent's sign-in page in your browser, waits for it to
  finish (ten minutes at most), and says when it's done, with the
  account ("Claude Code is signed in as me@example.com (Claude Max)."),
  or why it didn't finish. No terminal is needed.
- In what needs you, Enter on Claude Code's sign-in now signs in (it
  used to copy claude auth login).
- After a thread says an agent is signed out, it offers this; the agent
  doctor does too.
- The other agents (Grok, OpenCode and the rest): "Sign in to <agent>"
  opens a terminal running the agent's own sign-in command.
- The desktop first; c3code-server, its page and c3 tui are next
  (v1.85, slice 52b).

v1.83: Why Claude Code failed, and which account, part two (round 11, feature 53, slice 53b; plan of record step 46b).
- c3code-server says each thread's account when its session starts,
  and why Claude Code couldn't answer from its error code, with the
  fix, as the desktop does since v1.82.
- Its sign-in warning (/api/agent_health, /api/me, the remote page and
  c3 tui) reads when Claude Code's sign-in ends from every turn too, and
  a turn that answers clears a "signed out".
- That finishes feature 53.

v1.82: Why Claude Code failed, and which account, part one (round 11, feature 53, slice 53a; plan of record step 46a).
- When Claude Code can't answer, c3code says why from its own error
  code, with what fixes it: signed out, billing, an account on hold or
  needing verification, an organization that isn't allowed, a model
  that isn't there, or a cloud provider's sign-in. Claude Code's own
  words for it are quoted in that line rather than shown as a reply.
- When Claude Code's sign-in ends is read from every turn, so the
  warning in what needs you works for any install, not only when
  `claude auth status` gives a date. A turn that answers clears a
  "signed out".
- Each thread says which account its agent is signed in as when its
  session starts ("Claude Code is signed in as me@example.com (Claude
  Max, Acme)"; Codex's too), and the agent doctor names Claude Code's
  account.
- The desktop first; c3code-server, its page and c3 tui are next
  (v1.83, slice 53b).

v1.81: A conversation that starts again, what Claude recalled, and sign-ins that finished, part two (round 10, features 49 and 50, slices 49b and 50b; plan of record step 45b).
- c3code-server says when Claude Code's context was cleared, with why,
  and follows the new conversation, so the next start resumes it.
- It says the memories Claude Code brought into a turn (which, and
  whose), and closes an MCP server's link question when the server says
  it's done, answered for you.
- The remote page and c3 tui show all of these in the conversation.
- That finishes features 49 and 50, and round 10.

v1.80: A conversation that starts again, what Claude recalled, and sign-ins that finished, part one (round 10, features 49 and 50, slices 49a and 50a; plan of record step 45a).
- When Claude Code's context is cleared (/clear) the thread says so,
  with why ("it starts again from here, without what came before"),
  and follows the new conversation, so the next start resumes it and
  not the one before. Typing a command the "/" menu doesn't list and
  pressing Enter sends it.
- The memories Claude Code brought into a turn are said in the thread:
  which, and whose ("style.md (yours), review-rules.md (your team's)").
- When an MCP server says what its sign-in link asked for is done, the
  link question closes by itself, answered for you, and the thread
  says so.
- The desktop app first; c3code-server, its page and c3 tui are next
  (v1.81, slices 49b and 50b).

v1.79: Agents that are signed out, and agents installed with npm (a fix, feature 51; plan of record step 44c).
- Claude Code installed with npm is found: npm's own claude.exe, or
  any agent's npm .cmd file (run through cmd.exe). Before, the agent
  doctor said "Not found" and the daily sign-in check never ran, though
  c3code could start it.
- The agent doctor asks Codex whether it is signed in (and with which
  account), not only whether it answers. This costs no tokens.
- A turn that fails because the agent is signed out says so, with how
  to sign in again: "Claude Code is signed out ... Sign in again:
  claude auth login", "Codex is signed out ... codex logout, then codex
  login". The same goes for c3code-server, its page and c3 tui.

v1.78: The agents' own commands and skills, part two (round 10, feature 48 slice 48b; plan of record step 44b).
- c3code-server gives a thread's own commands (Claude) or skills
  (Codex) at GET /api/commands?id=N: each name, what it does, its
  argument, and what to type before it ("/" or "$"). A command Claude
  Code answers itself (`/usage`...) has its answer in the thread, and a
  Codex skill named in a message ("$pdf-reader ...") goes as the skill.
- The remote page offers them as you type "/" in the message box, each
  with what it does; tapping one puts it in the box.
- c3 tui: Ctrl+K, "The agent's own commands and skills", lists them
  with what each does; choosing one puts it in the message box.
- That finishes feature 48 on every front end.

v1.77: The agents' own commands and skills, part one (round 10, feature 48 slice 48a; plan of record step 44a).
- The "/" menu now lists the agent's own commands after your saved
  prompts: Claude Code's built-in commands, your skills and plugins'
  commands, each with what it does and its argument ("/review-pr
  <number>"), kept up to date as Claude Code finds more. Codex's skills
  (the ones that are on) are there for a Codex thread ("$pdf-reader").
- Choosing one puts it in the message box for you to finish. A Codex
  skill goes to Codex as the skill, as Codex's own front end sends it.
- A command Claude Code answers itself (`/usage`, `/cost`, `/context`)
  now shows its answer in the thread ("What the command said"). Before,
  it seemed to do nothing.
- c3code now starts each Claude Code session with the Agent SDK's
  handshake (`initialize`), whose reply lists the commands.
- Read by one portable module (work/agent_commands).
- Tests: the fake Claude keeps a usage limit's reset time fixed, as
  Claude Code does, so a warning isn't said twice when a run crosses a
  ten-minute boundary.
- ROADMAP: at the owner's decision, a release that changes nothing the
  desktop app is built from or tested with now ships on the server and
  TUI checks, without the desktop suite (rule 5). Round 10, the agents'
  own commands and what they recall, is written.
- c3code-server, the remote page and c3 tui get this in the next
  release (48b).

v1.76: Hooks that failed or blocked, part two (round 9, feature 47 slice 47b; plan of record step 43b).
- c3code-server says a hook that blocked a step or failed in the thread
  as an error, as the desktop does; the remote page and c3 tui show it
  with the conversation.
- That finishes feature 47, and round 9.

v1.75: Hooks that failed or blocked, part one (round 9, feature 47 slice 47a; plan of record step 43a).
- c3code starts Claude Code with `--include-hook-events`, so it says how
  each of its hooks ended.
- When a hook (yours, a plugin's, a project's) blocks a step or fails,
  the thread says so, with which hook, on what event, and what it said:
  "A PreToolUse hook (check-secrets) blocked a step: Refusing: .env
  would be committed." One that succeeds isn't said.
- Codex's hooks too (`hook/completed`, failed or blocked).
- Read by work/agent_say, with round 8's other notices.
- Tests: t97 (an MCP server's question) waits for the withdrawn
  question's outcome instead of a fixed 7 seconds, since a full run under
  load can take longer.
- c3code-server, the remote page and c3 tui get this in the next
  release (47b).

v1.74: Codex's plan, part two (round 9, feature 46 slice 46b; plan of record step 42b).
- c3code-server shows Codex's plan in the thread as the checklist (done,
  now, to do) the other agents' plans use, once as the turn ends, and
  why it last changed; the remote page and c3 tui show it with the
  conversation.
- That finishes feature 46 on every front end.

v1.73: Codex's plan, part one (round 9, feature 46 slice 46a; plan of record step 42a).
- Codex's plan is shown in the thread as the checklist the other agents'
  plans use (done, now, to do), as it stands when the turn ends, and
  why it last changed ("Why Codex changed its plan: ..."). Before, it
  wasn't read at all.
- Read from Codex's `turn/plan/updated`; the turn engine keeps the
  latest and passes it on once, so a plan that changes often isn't a
  new checklist each time.
- c3code-server, the remote page and c3 tui get this in the next
  release (46b).

v1.72: MCP servers that didn't start, part two (round 9, feature 45 slice 45b; plan of record step 41b).
- c3code-server says an MCP server that didn't start, or needs signing
  in, in the thread as the desktop does, and the thread has
  `mcp_trouble` (in /api/thread, /api/threads and its events) until a
  new session starts or it's fine again.
- The remote page lists that thread as needing you ("an MCP server
  didn't start"); c3 tui's list says "MCP failed", and Alt+N goes to it.
- That finishes feature 45 on every front end.

v1.71: MCP servers that didn't start, part one (round 9, feature 45 slice 45a; plan of record step 41a).
- When an MCP server you gave an agent didn't start, the thread says so
  once a session, with its error: "The MCP server db didn't start, so
  Claude can't use its tools: spawn psql-mcp ENOENT." Before, its tools
  were simply missing.
- When one needs signing in, the thread says what to run: "run claude
  mcp login github" (or codex mcp login, for Codex).
- Either way the thread is in everything that needs you ("an MCP server
  didn't start") until a new session starts, or Codex says it's ready.
- Read from Claude Code's `init` message (each server's status) and
  Codex's `mcpServer/startupStatus/updated` by one portable module
  (work/mcp_status).
- c3code-server, the remote page and c3 tui get this in the next
  release (45b).

v1.70: Work that outlives the turn, part two (round 8, feature 44 slice 44b; plan of record step 40b).
- c3code-server follows Claude's background tasks across turns: the
  thread's `tasks` (each one still running: its description, kind and
  steps), the list's `background` count, each end said in the thread
  as on the desktop, and `task_failed` (it needs you until your next
  message).
- The remote page lists a thread's background tasks above the
  conversation, the count in the thread list, and a failed one as
  needing you.
- c3 tui's message box says how many tasks run in the background; its
  list says "task failed", and Alt+N goes to it.
- The turn engine keeps the tasks (engine/turn's `tasks`), so every
  front end reads them the same way.
- That finishes feature 44, and round 8. Round 9, what the agents set up
  and what they plan (MCP servers that didn't start; Codex's plan; hooks
  that failed or blocked), is written in ROADMAP.

v1.69: Work that outlives the turn, part one (round 8, feature 44 slice 44a; plan of record step 40a).
- When Claude sends a subagent or a long command to the background, the
  sidebar lists it under the thread while it runs ("Run the full test
  suite · in the background"), across turns. Claude Code's own
  housekeeping isn't listed.
- When it ends, even after the turn is over, the thread says so, with
  Claude Code's summary and where its output is: "A background task
  finished: Run the full test suite. 212 tests passed. Its output: ..."
  Between turns, a screen reader is told too.
- One that failed is said as an error, and is in everything that needs
  you ("a background task failed") until your next message.
- Read from Claude Code's `task_started`, `task_progress`,
  `task_updated`, `task_notification` and `background_tasks_changed` by
  one portable module (work/agent_tasks). Checked against Claude Code
  2.1.332 first: these arrive as they happen, between turns too.
- c3code-server, the remote page and c3 tui get this in the next
  release (44b).

v1.68: What was refused or switched, said, part two (round 8, feature 43 slice 43b; plan of record step 39b).
- c3code-server says what was refused or switched in the thread, as
  the desktop does: a step auto mode, a rule, the mode or a hook
  stopped, with why; a change of model; the agents' warnings and
  notices; and a session that couldn't be saved.
- A thread whose session can't be resumed has `lost` in /api/thread,
  /api/threads and its events.
- The remote page lists that thread as needing you ("it can't be
  resumed"); c3 tui's list says "can't resume", and Alt+N goes to it.
- That finishes feature 43 on every front end.

v1.67: What was refused or switched, said, part one (round 8, feature 43 slice 43a; plan of record step 39a).
- When auto mode, a permission rule, the thread's mode or a hook stops
  one of Claude's steps, the thread says so, with why: "Auto mode
  didn't allow Bash: It deletes a folder outside the project." The
  step is marked failed in the turn's trace.
- When an agent changes model (Claude after a model declined a request;
  Codex when its safety checks reroute a request), the thread says
  which, and why.
- Claude Code's and Codex's warnings and notices are said in the
  thread ("Claude warns: ..."; "Codex says this is going away: ...").
- When Claude Code can't save the session (a full disk), the thread
  says it can't be resumed, and it's in everything that needs you.
- Read from Claude Code's `permission_denied`, `model_refusal_fallback`,
  `informational` and `session_writes_lost`, and Codex's
  `model/rerouted`, `warning` and `deprecationNotice`, by one portable
  module (work/agent_say).
- c3code-server, the remote page and c3 tui get this in the next
  release (43b).

v1.66: Limits and retries, said, part two (round 8, feature 42 slice 42b; plan of record step 38b).
- c3code-server says an agent's usage limits in the thread they came
  in, as the desktop does: a warning once per limit and window, a limit
  reached as an error with when it resets.
- GET /api/me gives `limit`, what to say about a limit reached that
  hasn't reset yet; GET /api/agent_health gives `limits`, each one an
  agent has warned of or reached (which, how much used, when it resets,
  and the words).
- While an agent retries an API error, the thread's `retrying` says so,
  in /api/thread, /api/threads and the thread's events.
- The remote page shows a limit reached above the threads, and the
  retry above the conversation while it lasts ("retrying" in the list).
- c3 tui's message box says the retry while it lasts, and Alt+N says a
  limit reached when nothing else needs you.
- The desktop and the server keep each agent's limits the same way
  (work/agent_limits' `al_keep` and `al_reached`).
- c3 tui reconnects to a restarted server within a second again: the
  pause between tries grew with each drop and never came back down.
- That finishes feature 42 on every front end.

v1.65: Limits and retries, said, part one (round 8, feature 42 slice 42a; plan of record step 38a).
- When Claude Code or Codex says you're close to a usage limit (Claude's
  5-hour or weekly limits; Codex's windows, from 80% used), the thread
  says so once per limit and window: "Claude has used 86% of its 5-hour
  limit. It resets at 18:10 (in 2 h 10 min)."
- When a limit is reached, the thread says so as an error, with when it
  resets, and it's first in everything that needs you (Ctrl+Shift+A)
  until then. Past the limit on extra usage, it says that it costs.
- While an agent retries an API error, the status bar's working line
  says so ("Retrying, 2 of 10, in 8s: the API is overloaded (529).")
  instead of sitting silent, and a screen reader is told when it starts.
  A Codex error it will retry is no longer shown as "Codex error".
- Read from Claude Code's `rate_limit_event` and `api_retry`, and
  Codex's `account/rateLimits/updated` and `error` with `willRetry`, by
  one portable module (work/agent_limits).
- c3code-server, the remote page and c3 tui get this in the next
  release (42b).

v1.64: The desktop's traces say how an agent ended (round 7, feature 41; plan of record step 37).
- When an agent's process ends in the middle of a turn, the desktop now
  writes that turn's trace. Before, such a turn wasn't recorded at all.
  The span is marked failed, and its error is how the agent ended, as
  the thread says it ("Claude stopped (exit code 1): write failed:
  ENOSPC: ..."), or "the agent stopped" when there's no error to say.
  c3code-server's traces have done this since v1.51. What fixes it
  stays in the thread.
- Tests: t30 (watching CI) waits for its fix to be pushed instead of a
  fixed 22 seconds, since Wine's git can be slow in a full run.
- That finishes round 7 (features 39, 40 and 41). Round 8, what the
  agents say while they work (their limits and retries; what was
  refused or switched; work that outlives the turn), is written in
  ROADMAP.

v1.63: Claude's plan, to approve, part two (round 7, feature 40 slice 40b; plan of record step 36b).
- c3code-server shows Claude's plan in the thread in full ("Claude's
  plan, for you to approve"), as its own entry (role `plan_review`) so
  it reads as the plan rather than one italic line. The thread's
  `approval` says it's a plan (`plan`) and which mode Claude Code
  suggests working in afterwards (`plan_mode`).
- POST /api/approve takes `message` with Keep planning (choice 2): your
  words go to Claude with the plan sent back.
- When Claude Code says its mode has changed, the thread's mode follows
  (and /api/threads gives each thread's `mode`).
- The remote page shows the plan in a box of its own: Approve, "Approve,
  then accept edits" (or the mode Claude Code suggests), and a box for
  what you'd change with Keep planning. What you type there stays while
  the page refreshes.
- c3 tui shows "Claude's plan, for you to approve" with Approve, Approve
  then the suggested mode, and Keep planning, which sends what's in the
  message box (Esc to write it, Ctrl+Y to come back to the plan).
- That finishes feature 40 on every front end.

v1.62: Claude's plan, to approve, part one (round 7, feature 40 slice 40a; plan of record step 36a).
- In plan mode, when Claude finishes planning, c3code now shows its
  plan in full in the thread ("Claude's plan, for you to approve")
  instead of an approval for "ExitPlanMode" with nothing to read.
- The approval bar says "Claude wants you to approve a plan" and
  offers Approve; "Approve, then accept edits" (or whichever mode
  Claude Code suggests working in afterwards); and Keep planning.
  Keep planning sends Claude what you've written in the message box,
  so it knows what to change, and empties the box.
- When Claude Code says its mode has changed (as it does after a plan
  is approved with a mode), the thread's mode picker follows, and the
  thread resumes in that mode next time.
- Everything that needs you says "has a plan for you to approve".
- c3code-server, the remote page and c3 tui get this in the next
  release (40b).

v1.61: Claude's questions, part two (round 7, feature 39 slice 39b; plan of record step 35b).
- c3code-server says Claude's questions as Claude's ("Claude asks you")
  and gives their kind in the thread's `ask` ("claude" or "mcp"). A
  field that takes your own words says so ("other"), and one where you
  choose several has the type "choices" (with how many, when the form
  says).
- POST /api/ask/answer takes several choices as a list, and your own
  words in place of a choice; it checks them before they're sent.
- The remote page shows a choice that takes your own words as a box
  you can type in or choose from, and several choices as boxes to
  tick, with a box for your own words. What each choice means is shown
  with it, and each field shows its question.
- c3 tui shows Claude's questions as Claude's. For several choices you
  type their numbers with commas between, and your own words after
  them; for one choice, its number or your own words.
- MCP servers' forms that ask for several choices from a list work the
  same way everywhere.

v1.60: Claude's questions, part one (round 7, feature 39 slice 39a; plan of record step 35a). Round 7 is written into ROADMAP.
- When Claude asks you to choose (AskUserQuestion, most often in plan
  mode), c3code shows it as a question, not as an approval you couldn't
  answer: a window with each question (up to four), its choices and
  what each one means, and room for your own words. Some questions
  take several choices: Space chooses them in the list.
- Your answers go back as Claude Code takes them. Decline or Esc tells
  Claude you didn't answer; a question Claude withdraws goes away.
- Everything that needs you (Ctrl+Shift+A) now lists questions, Claude's
  and an MCP server's (the open item from v1.58); Enter, or Ctrl+J,
  brings the question's window back with the keyboard where it was.
  The sidebar marks the thread "answer" and counts it as needing you.
- c3code's own shortcuts work in a question's window too, apart from
  the editing keys.
- MCP servers' forms can now ask for several choices from a list
  (an array of choices, as the MCP specification allows).
- On c3code-server, the remote page and c3 tui, Claude's questions
  arrive for now as if an MCP server asked, without the choosing of
  several; the next release (39b) does them properly there.

v1.59: when an MCP server asks you, part two (round 6, feature 38 slice 38b; plan of record step 34b). Round 6 is complete.
- On c3code-server, an MCP server's question waits as something that
  needs you, with its form (each field labelled, in the server's
  order) or its link; answered with POST /api/ask/answer (accept with
  the values, decline, cancel), checked there before it's sent.
- The remote page shows it as a form (it keeps what you type while the
  page refreshes) or a link.
- c3 tui shows the question, then asks the form's fields one after
  another: a choice by its number, yes or no by y and n.

v1.58: when an MCP server asks you, part one (round 6, feature 38 slice 38a; plan of record step 34a).
- An MCP server can ask you something in the middle of a tool call: a
  few values, or a link to open. Claude Code now passes the question to
  c3code, and the desktop shows it, in a window of its own, saying which
  server asks.
- A form: text, numbers (with their range), yes or no, a choice from a
  list; what's required is marked, and a wrong value is said (to a
  screen reader too) before anything is sent. Tab moves through it,
  Enter sends, Esc cancels; Decline says no.
- A link: shown and copied for you to open; c3code never opens it.
- A question Claude withdraws closes by itself.

v1.57: auto mode for Claude (round 6, feature 37; plan of record step 33).
- The mode picker offers auto: Claude Code's classifier reviews each
  action, and asks you only when it should. When it does, the request
  says "auto mode's classifier asks you", with its reason.
- c3code-server takes "mode": "auto" for a new thread.
- The default mode's description now says what it does since v1.55:
  Claude asks you before edits and commands.

v1.56: Claude asks you, part two (round 6, feature 36 slice 36b; plan of record step 32b). Feature 36 is done.
- On c3code-server, Claude's requests are approvals like any agent's:
  listed as needing you, answered over the API and on the remote page
  (Always only when Claude suggests a rule), with why it asks; a
  request Claude withdraws is said and goes.
- In c3 tui, the approval box shows Yes and No only when Claude offers
  no rule for "always".

v1.55: Claude asks you, part one (round 6, feature 36 slice 36a; plan of record step 32a). Round 6 is written in ROADMAP.
- Claude Code in its default mode now asks before running a command or
  editing a file it isn't allowed to, the way Codex does, instead of
  being refused without a word (as `claude -p` does since Claude Code
  2.1.302 when nobody is there to ask). c3code starts it with
  `--permission-prompt-tool stdio` and answers.
- On the desktop: the approval bar shows what Claude wants and why it
  asks; Allow (Alt+A), Always (Alt+Y: Claude Code's own suggested rule,
  shown only when it suggests one) and Deny (Alt+D); in everything that
  needs you, and to a screen reader. A request Claude withdraws goes.
- Fixed: quitting c3code reported the agents it stopped as having
  failed (since v1.51).

v1.54: screen readers, on Windows (round 5, feature 35; plan of record step 31). Round 5 is complete.
- What c3code gives Narrator, NVDA and JAWS, checked on Windows 11, not
  only Wine: the terminal read through UI Automation from another
  process (its lines, from the cursor, by word), and the main window's
  UI Automation tree (the threads, the tabs, every control named).
- Fixed from that check: Narrator would have called the conversation
  "RichEdit Control"; it's "Conversation" now.
- C3CODE_DATA_DIR: run c3code with a data folder of its own (the check
  uses it, beside your own c3code).
- tests/sr_check.c: the check, one double-click on a Windows machine;
  its results are kept in tests/windows/. It also runs in the suite.

v1.53: screen readers, the terminal (round 5, feature 34; plan of record step 30).
- The terminal's full-screen grid is now a document to Narrator, NVDA
  and JAWS, through UI Automation's text pattern: its history and screen
  read line by line, by word and by character, from the caret (where
  the program's cursor is); new output said as it arrives. Its name is
  "Terminal" (and the program's title, when it sets one).
- The simple mode's output and command line are named for them too.
- Tested from another process (the terminal's element, its name and
  type) and, because Wine's UI Automation client can't read the text
  pattern across processes, in-process over the same code. Reading it
  across processes on Windows is the next step (feature 35).

v1.52: the remote page goes on with what a restart held (round 5, feature 33; plan of record step 29).
- c3code-server's remote page lists what a restart held, above the
  threads: races whose attempts were cut off ("Go on"), for the
  server's owner, and plain trials ("Go on" or "The report now"), in
  threads you can send in. Until now only the API and c3 tui could.
- GET /api/held: the same list, for any client (the API had no list of
  trials, only one by its number).
- The page shows the agent's sign-in notice too (feature 32), from a
  week before it ends.

v1.51: when an agent fails, say why (round 5, feature 32; plan of record step 28). Round 5 is written in ROADMAP.
- A turn whose agent stops by itself now says how: "Claude stopped (exit
  code 1): write failed: ENOSPC: no space left on device", the error
  line from what it wrote to stderr, not the stack, then what fixes it
  (sign in again, free some space, check the account's credit, wait for
  a busy service, install the agent). One that fails to start says that.
  On the desktop, c3code-server (and the turn's trace there) and so in
  c3 tui. The desktop now keeps Claude Code's stderr too, as it did for
  Codex and the ACP agents.
- Claude Code's sign-in: c3code asks `claude auth status` (Claude Code
  2.1.318 and later say when a claude.ai sign-in ends) at start and once
  a day. From a week before, it's first in everything that needs you on
  the desktop (Enter copies `claude auth login`), said to a screen
  reader, and in the agent doctor; on c3code-server, in /api/me's
  "notice", /api/agent_health and its output; in c3 tui, when it starts
  and from Alt+N when no thread needs you.

v1.50: the rewind check, settled (round 4, feature 31; plan of record step 27). Round 4 is complete.
- The TUI test's rewind check, which failed now and then before v1.11,
  was run 100 times in a row: all 78 checks passed every time. It's
  closed as not reproducible. The evidence trap stays in the test: on a
  failure it keeps the raw bytes, where each process waits, and what was
  written and received.
- No change to the programs.

v1.49: screen readers, part two: c3code's other windows (round 4, feature 30 slice 30b; plan of record step 26b). Feature 30 is done, but for the terminal.
- The board: a list named Board: the project filter, "Add a card" and
  "Import issues", then the cards, each saying its column ("Working,
  2 of 3; ..."); the arrows move the focus and a screen reader says the
  card; opening a card as its default action.
- The trace viewer: the totals, the turns (the chosen one has the focus;
  Up and Down move it), then the chosen turn's timeline as text.
- The spending chart, read as a list: the 30 days' total, each day with
  what each agent spent, each agent's total, each project's.
- The slash-command popup (saved prompts, or files after "@"): the one
  Enter picks has the focus while you type.
- Twelve owner-drawn lists, answered from the list box itself (items,
  where they are, which is chosen, the caret) with what each row shows:
  loops, batch tasks, the inbox, the review panel's changed files,
  races, pull requests, processes, replay, the outline, the changes
  overview, automations, triage results. Their default action is a
  double-click's.
- Left out: the terminal's grid (a screen reader reads a terminal as a
  document, which needs a text provider; a known open item).
- t91_screen_readers_more checks the board, the review panel, the
  outline, the loops board, the spending chart, the trace viewer and the
  slash popup (the other lists share the list box code). Desktop suite:
  91 tests.

v1.48: screen readers, part one: the main window (round 4, feature 30 slice 30a; plan of record step 26a).
- ui/accessible.c: one IAccessible, in plain C, answered on WM_GETOBJECT
  (Active Accessibility, which Windows' UI Automation passes on to
  Narrator, NVDA and JAWS). A window c3code draws describes its items;
  a standard control can be given a name of its own.
- The thread list: an outline named Threads (its projects or sections,
  expanded or collapsed; its threads, with what they're doing, the agent
  and the folder; the current one selected; a running thread's
  subagents); opening, expanding and collapsing as default actions.
- The tabs: a page tab list, the current tab selected, then New thread.
- The palette: a list of what matches; the one Enter runs has the focus,
  and the arrows move it (a screen reader says each); its box named.
- Named: the conversation, the message box, the folder, the filter, the
  agent, model and mode pickers ("Agent: Claude").
- An announcer (a polite live region): what the status bar says, a turn
  that ended or failed, and a thread that needs you, said where you are.
- tests/acc_probe.c reads all this from another process, as a screen
  reader does; t90_screen_readers checks it, and t02 the announcement of
  an approval. Desktop suite: 90 tests.

v1.47: nothing lost on a restart, on c3code-server (round 4, feature 29; plan of record step 25). Feature 29 is done.
- Saved as they change, in <data>/index.json, and back after a restart,
  held where they were: nothing starts an agent by itself (a goal still
  goes on by itself, as since v1.27). Each says so in its thread.
- The custom, UPER, QA and spec loops: one that was running comes back
  paused at its iteration, with the same number; resume it to go on
  (POST /api/loops/pause, as before; c3 tui's Loops view, p).
- Races: the attempts' threads and worktrees as they were; one cut off
  mid-turn is "interrupted" (its time stops), a judge's reading is lost
  ("ask it again"). POST /api/races/resume {"race"}: the interrupted
  attempts are told to go on where they left off; or judge them as they
  stand. In c3 tui, the Races view's g.
- Plain trials: a report is kept; one not yet made comes back "held".
  POST /api/plain/trial/resume {"trial", "how": "go_on" or "report"}:
  both sides carry on and the report comes when they've settled, or the
  report as things stand. In c3 tui, the trial's report command asks.
- The review gate's question still waits after a restart, with the
  commit it holds; a review that was under way is lost, and said so.
- Server checks: 10 more (a server stopped mid-turn, started again).
  TUI checks: 78 (1 more: a trial cut off by a restart, reported).

v1.46: the review gate on c3code-server, on its remote page and in c3 tui (round 4, feature 28 slice 28b; plan of record step 24b). Feature 28 is done: every desktop workflow is in c3 tui now.
- c3code-server: GET /api/review_gate?id=N (on or off for the thread's
  project; "none", "reviewing" or "waiting", the verdict, the findings);
  POST {"id", "on"} switches it, the server's owner's
  (<data>/review_gate.json, by the project's main working copy). With it
  on, a commit (POST /api/commit, the flow's or the review panel's)
  waits while another agent reviews the diff, read-only (Claude when
  it's there and the project isn't local-only, else the thread's agent
  on its model): approved, it goes on; changes asked for, or no verdict,
  it waits for you, listed as needing you: POST /api/review_gate/answer
  {"id", "choice": "commit", "send" or "neither"} (who may answer
  approvals may answer it). A second commit while it waits is refused.
- The remote page: the question, the findings and three buttons, as an
  approval's.
- c3 tui: Review gate: on or off for this project; Review gate: answer
  it... (and Answer the approval opens it when that's what waits).
- Server checks: 15 more. TUI checks: 77 (1 more).

v1.45: the review gate's core, portable, and the desktop's gate on it (round 4, feature 28 slice 28a; plan of record step 24a). Round 4 ("closing what's open") is written into ROADMAP.md: features 28-31, steps 24a-27.
- work/review_gate (portable, for the desktop and c3code-server): the
  reviewer's prompt (AGENTS.md, the new files, the diff, each capped; it
  says when the diff was cut), the verdict (the first line that is
  APPROVE, APPROVED or CHANGES, after any narration, markdown around it
  allowed; findings may start on the verdict's own line), the findings
  counted, what goes in the thread, the message that sends them to the
  agent, and your choices (commit anyway, send, neither).
- The desktop's gate runs on it, as before to you; when changes are
  asked for, the thread says how many problems, and what you chose.
- Unit checks: 1100 (16 more). Desktop suite: t22_review_gate also
  checks changes asked for (the findings, No sends them, no commit).

v1.44: does plain language help? The trial on c3code-server and in c3 tui (round 3, stage P, feature 27 slice 27b; plan of record step 23b). Feature 27 is done, and with it stage P and the plan of record.
- c3code-server: POST /api/plain/trial {"id", "text", "level"} (a git
  repository's thread: the task twice on its agent and model, in two
  worktrees, the mode off and at the level); when both sides have
  settled, the report (GET /api/plain/trial[?trial=N]: "running" or
  "done", and the report), and a line in the thread it came from. The
  sides aren't offered related earlier threads.
- c3 tui: Plain language: does it help? Try what you typed both ways (the
  level asked), and Plain language: the trial's report (or that it's
  still running).
- Server checks: 4 more. TUI checks: 76 (1 more).

v1.43: does plain language help? The trial, on the desktop (round 3, stage P, feature 27 slice 27a; plan of record step 23a).
- Plain language: does it help? Try a task both ways... : the task goes
  to the thread's agent twice, each in its own worktree: one side with
  the mode off, the other at the level you pick. When both have settled
  (their turns over, nothing handed back still going, a few seconds
  quiet), the report goes into the thread you started from: the
  definition of done (met or not, and its hand-backs), the turns and the
  cost each took, the risk rules' flags on each change, the checker's
  score of each last reply (at the trial's level, both sides), its
  length, the change's size; then what was better with the mode, worse,
  or about the same (within 10%, or 5 points of the score), and how far
  to trust it: one run of each. Plain language: compare the trial now
  gives the report as things stand.
- The sides aren't offered related earlier threads (each other).
- work/plain_trial (portable): the comparison and the report.
- Unit checks: 1084 (5 more). Desktop suite: 89 tests (t89_plain_trial).

v1.42: the plain-language checker on c3code-server and in c3 tui (round 3, stage P, feature 26 slice 26b; plan of record step 22b). Feature 26 is done.
- c3code-server: after each turn in the mode, the reply's score (GET
  /api/plain?id=N: "last_reply"); GET /api/plain/check?id=N (the last
  reply's marks, as JSON and as a report), or POST /api/plain/check
  {"text", "level"} for text you give it. The owner's settings, POST
  /api/plain/settings {"handback", "dictionary"} (<data>/plain.json):
  the worst sentences handed back to the agent, as on the desktop (off
  unless turned on; standard or strict; at most twice a request; said in
  the thread; not in races or running loops), and a dictionary (a path
  on the server).
- c3 tui: Plain language: check the last reply (the report in the
  document view), and hand back the worst sentences (or not).
- Server checks: 7 more. TUI checks: 75 (1 more).

v1.41: the plain-language checker, on the desktop (round 3, stage P, feature 26 slice 26a; plan of record step 22a).
- work/ste_check (portable, no model): code left out (fenced blocks,
  `spans`, indented lines, URLs, paths, file names); prose split into
  paragraphs and sentences (a list item is one; "e.g." and app.js don't
  end one); marked: a sentence too long for its kind (an instruction 20
  words, a description 25), more than one instruction in a sentence, the
  passive, more than 3 nouns together, a paragraph's 7th sentence, vague
  words and phrases (c3code's own list), contractions (strict), and,
  with a copy of the ASD-STE100 dictionary you provide (a word a line;
  its -s, -ed, -ing forms), words outside it (names and numbers left
  alone). A score: the sentences that keep to the rules, of 100. They're
  heuristics, and it says so.
- After each turn in the mode, the score in the status bar. Plain
  language: check the last reply puts the marks in the thread, the words
  marked in bold. Plain language: hand back the worst sentences (off
  unless you turn it on; standard or strict): up to three go back to the
  agent to rewrite, at most twice a request, and the thread says so.
  Plain language: use your STE dictionary...
- Unit checks: 1079 (17 more). Desktop suite: 88 tests (t88_plain_check).

v1.40: the plain-language mode on c3code-server and in c3 tui (round 3, stage P, feature 25 slice 25b; plan of record step 21b). Feature 25 is done.
- c3code-server: GET /api/plain?id=N (the thread's own level or
  "project", the project's, the one it's at, and what that means), POST
  /api/plain {"id", "level": "off" | "light" | "standard" | "strict" |
  "project", "scope": "project" for the project's own, in
  .c3code/language.json}. What c3code sends a thread's agent gets the
  rules, then a reminder, as on the desktop; its hidden helpers don't;
  the thread shows what you typed. A thread's level is kept.
- Tighten: POST /api/plain/tighten {"id", "text"} starts a read-only
  helper (Claude when it's there, unless the thread is on a local model
  or the project keeps to them); GET /api/plain/tighten?id=N says how
  it's going, and gives the rewritten request when it's done.
- c3 tui: Plain language: for this thread... / for this project... (the
  levels, and "As the project"), and Tighten this to plain language: what
  you typed comes back into the box, rewritten, for you to check.
- Server checks: 10 more. TUI checks: 74 (1 more).

v1.39: the plain-language mode, on the desktop (round 3, stage P, feature 25 slice 25a; plan of record step 21a).
- Plain language: for this project... / for this thread...: off, light
  (4 rules: short sentences, one instruction each, the active voice, one
  word for one thing), standard (10 rules, about 80% of ASD-STE100
  Simplified Technical English) or strict (14). A project's level is in
  .c3code/language.json, to commit and share; a thread's own is over it
  ("As the project" puts it back).
- What it does: the rules (c3code's own paraphrase; the standard's text
  and dictionary aren't shipped) go before what c3code sends a thread's
  agent, your messages and c3code's own (a definition of done's failures,
  a review request, a rewind's context...): the full block the first
  time an agent gets it, and when the level changes; a one-line
  reminder after. They're for the prose the agent writes back (plans,
  summaries, explanations, commit messages), never for code. c3code's
  hidden helpers (judges, planners...), whose answers it reads, don't
  get them. The thread shows what you typed.
- Tighten this to plain language (STE): what you've typed, rewritten to
  the rules by a helper (as Sharpen does), for you to check before it
  goes; Restore my original prompt undoes it.
- work/plain_lang (portable): the levels, the rules, the block and the
  reminder, the project's file, the tightening prompt.
- Unit checks: 1062 (12 more). Desktop suite: 87 tests (t87_plain_mode).

v1.38: running a tracing tool locally (round 3, stage O, feature 24; plan of record step 20). Feature 24 is done, and with it stage O.
- Traces: run a tracing tool locally... : Langfuse (its Docker Compose
  setup), Jaeger (all-in-one) or Arize Phoenix. For each: What it takes
  (what it needs, the commands to start it, how you know it's up, what's
  left to do in its UI: in the thread, where the commands can be
  copied; c3code doesn't install anything), Check it's running (its
  health check, then whether it takes OTLP; if nothing answers, said,
  with how long it takes to start), and Use it for traces (its address,
  Langfuse's keys from its project settings, then the export preset for
  everything and the check).
- c3code-server (the owner's): GET /api/trace_local (the tools and their
  guides), POST /api/trace_local/check and /use ({"tool", "url",
  "public_key", "key" or "key_env", "folder"}): on the server's machine.
- c3 tui: Traces: run a tracing tool locally... (what it takes in the
  document view; check; use it, its address and keys asked in turn).
- work/trace_local (portable): the tools, their guides, the check, the
  presets.
- Unit checks: 1050 (10 more). Server checks: 7 more. TUI checks: 73
  (1 more). Desktop suite: 86 tests (t86_trace_local).

v1.37: the trace viewer on c3code-server, its remote page, and in c3 tui (round 3, stage O, feature 23 slice 23b; plan of record step 19b). Feature 23 is done.
- c3code-server (the owner's): GET /api/trace_view (the recorded turns,
  newest first: ?agent, ?project (it or inside it), ?day, ?failed=1,
  ?limit; the totals; the agents, projects and days there are to filter
  by) and GET /api/trace_view/turn?trace=...&day=... (a turn with its
  steps, its timeline, and its prompt and reply if they were recorded).
- The remote page: a Traces button (shown only where the turns are
  served, to the owner): the turns with their totals, filters for agent,
  project, day and only what failed, and a turn's timeline as bars when
  you tap it. Nothing leaves the server.
- c3 tui: Traces: the viewer: the turns and their totals; a, p and d go
  round the agents, projects and days, f shows only what failed, r
  refreshes; Enter shows a turn's timeline.
- Turns are listed by when they started (they're recorded as they end).
- Server checks: 5 more (one drives the page in a browser). TUI checks:
  72 (1 more).

v1.36: a built-in trace viewer, on the desktop (round 3, stage O, feature 23 slice 23a; plan of record step 19a).
- Traces: open the viewer (also Settings > Traces...): every recorded
  turn, newest first, with when, the agent, the project, how long, the
  tokens, the cost, its steps, and whether it failed and why; the turn
  you choose as a timeline: the turn, then each step where it fell, how
  long it took, the failed ones in red; its prompt and reply when those
  were recorded. The totals of what's shown above.
- Filtered by agent, project or day (a menu of what there is; A, P and
  D go round them), or only what failed (F, a failed turn or a turn
  with a failed step); R refreshes. Traces: export the turns shown as
  CSV... Nothing here leaves the machine.
- work/trace_view (portable): the turns read back from the trace files,
  the filters, the totals, a timeline as text, JSON for an API (for
  c3code-server and c3 tui, next).
- Unit checks: 1040 (20 more). Desktop suite: 85 tests (t85_trace_viewer).

v1.35: trace export on c3code-server and in c3 tui (round 3, stage O, feature 22 slice 22b; plan of record step 18b). Feature 22 is done.
- c3code-server (the owner's): GET /api/trace_export[?folder=...] (where
  traces go, for everything or a project; what happened last, how many
  sent and waiting), POST /api/trace_export {"kind": "langfuse" |
  "langsmith" | "collector" | "off", "region", "url", "public_key",
  "project", "headers", "key" or "key_env", "folder", "inherit"}, and
  POST /api/trace_export/test (whether it arrived, in words). Kept in
  <data>/trace_export.json; sent in the background from the trace files,
  as on the desktop (work/trace_export).
- Keys: sealed in the system's keyring (secret-tool, the macOS Keychain);
  on a machine without one, c3code says so and takes the name of an
  environment variable the server starts with ("key_env"); never plain.
  The API shows only how a key is kept ("sealed", "env:NAME").
- c3 tui: Trace export: send them to... (for everything, or this
  thread's project): Langfuse or LangSmith and a region, a collector, off,
  as for everything, Send a test trace; what each needs is asked in turn,
  keys not shown as they're typed ("env:NAME" for an environment
  variable).
- Server checks: 12 more. TUI checks: 71 (1 more).

v1.34: export traces to the tools you use, on the desktop (round 3, stage O, feature 22 slice 22a; plan of record step 18a).
- Traces: send them to... (also Settings > Trace export...): Langfuse
  (EU, US, Japan, HIPAA, or your own), LangSmith (US, EU, APAC, AWS US,
  or your own; a project), any OpenTelemetry collector (its address and
  headers), or off. For everything, or for a project only (the
  repository, its worktrees included); "As for everything" puts it back.
- Keys are sealed for your Windows account (as c3code's other secrets
  are), typed where they aren't shown, and never kept plain.
- Send a test trace says plainly whether it arrived ("It arrived: ...
  took the test trace", "refused the keys", "couldn't reach", a 404 at
  the address...), in the thread and the status bar.
- How (work/trace_export, portable): the turns recorded since export was
  turned on are read from the trace files where the last batch ended,
  batched by destination, encoded as OTLP protobuf (every OTLP/HTTP
  receiver takes it), and posted in the background; what isn't sent
  waits on disk, retried with backoff (2 s, doubling, to 5 minutes);
  refused keys wait for new ones; what a receiver won't take is skipped
  and said. Langfuse also gets the session and cost it reads.
- Fixed: a menu opened from the palette closed at once (the Enter that
  ran it reached the menu). The palette holds up to 256 commands.
- Unit checks: 1020 (46 more). Desktop suite: 84 tests (t84_trace_export).

v1.33: traces from what c3code knows (round 3, stage O, feature 21; plan of record step 17). Feature 21 is done.
- Each turn becomes an OpenTelemetry span, `invoke_agent <agent>` (the
  agent, its provider, the model, input, output and cache-read tokens,
  cost, how it ended), with an `execute_tool <tool>` child for each tool
  step (its name, the agent's id for it, its kind, status, how long it
  took), following the GenAI semantic conventions (gen_ai.*; c3code's own
  as c3code.*: cost, thread, project).
- Built by the turn engine (engine/turn, work/trace, portable) from the
  events it already sees, for Claude, Codex and the ACP agents alike, so
  the desktop and c3code-server record the same: a line of OTLP/JSON per
  turn in the data folder's traces/YYYY-MM-DD.jsonl.
- On unless you turn it off; prompts, replies and tool arguments are left
  out unless you turn them on (they can hold code and secrets). Desktop:
  Traces: record each turn / include prompts and outputs / open the
  folder. c3code-server: GET and POST /api/traces (the owner's; kept in
  <data>/traces.json). c3 tui: Traces... .
- Claude's result line now gives its tokens to the engine, and its init
  line the model.
- Unit checks: 974 (28 more). Server checks: 6 more. TUI checks: 70
  (1 more). Desktop suite: 83 tests (t83_traces).

v1.32: local models and the privacy policy on c3code-server and in c3 tui (round 3, stage N, feature 20 slice 20b; plan of record step 16b). Feature 20 is done.
- c3code-server: GET /api/local (the endpoints, and what each offers,
  asked as you look); POST /api/local/add and /remove (the owner's; kept
  in <data>/local_models.json; Ollama and LM Studio on this machine to
  start with). A thread's model: POST /api/thread/model {"local", "model"}
  (or "local" and "model" with /api/new); the thread list says which. A
  thread on one starts as on the desktop (work/local_models): Claude Code
  through the endpoint's Anthropic-compatible API with its calls home
  turned off, Codex with a provider of its own, Qwen Code and Goose
  through their environment. A Claude thread's chosen model now reaches
  its command line on the server too.
- The project's .c3code/privacy.json is held where every agent starts on
  the server (goals', teams' and helpers' threads among them), and said
  where you pick a model (a cloud one, or an agent that can't run locally,
  refused, with why); "use" puts a thread on its local model by itself.
- c3 tui: Local models: use one on this thread... (what each endpoint
  offers, or the agent's own models); the status bar shows a thread's
  local model.
- Server checks: 9 more. TUI checks: 69 (1 more).

v1.31: local and private models on the desktop (round 3, stage N, feature 20 slice 20a; plan of record step 16a).
- Local models: use one on this thread... lists what each endpoint offers
  (Ollama on 11434 and LM Studio on 1234 to start with; asked for their
  models) and puts the thread on endpoint/model; nothing for the agent's
  own models again. Local models: add an endpoint... (any OpenAI-compatible
  server, vLLM, llama.cpp, LiteLLM..., its key, and whether it speaks
  Anthropic's API too), remove one.
- How each agent is pointed at it (work/local_models, portable): Claude
  Code through the endpoint's Anthropic-compatible API (ANTHROPIC_BASE_URL,
  its model, and its other calls home turned off); Codex as a model
  provider of its own (-c overrides, its key in an environment variable);
  Qwen Code and Goose through their environment. OpenCode chooses its own
  providers; Gemini CLI, Cursor, Copilot and Grok can't use one: said so.
- The privacy policy, .c3code/privacy.json: {"models": "local-only"} keeps
  the project away from cloud models; "use": "ollama/<model>" puts every
  thread there on it by itself (helpers too); "allow_hosts" names hosts of
  yours beyond this machine and the private network. Held where an agent
  starts (a cloud model, or an endpoint that isn't local, is refused, with
  what to do); a helper runs on its thread's model; and said where you pick
  one (the model menu refuses a cloud model in a local-only project).
  Model routing leaves a thread on a local model alone.
- Unit checks: 946 (31 more). Desktop: t82_local_models (a stand-in Ollama).
- Next: 20b (c3code-server and c3 tui).

v1.30: goals on c3code-server and in c3 tui (round 3, stage N, feature 19 slice 19b; plan of record step 15b). Feature 19 is done.
- c3code-server: POST /api/loops with "kind": "goal" (its "goal", a
  "name", "done_when", and the caps: max_cost, max_minutes,
  max_iterations) starts a goal in its own worktree, from the thread's
  project, a fresh session each turn: the same core as the desktop's
  (work/goal_core): the journal in every prompt, the definition of done
  after every turn, a checkpoint per turn, the report. GET /api/loops says
  where each goal stands (its checks, milestones, checkpoints, spent of its
  budget); GET /api/loops/report (the Markdown report, in <data>/goals);
  POST /api/loops/back (to a checkpoint, when it's paused or over: for who
  can send in its thread). Goals are saved in the index; a running one goes
  on by itself after a restart (the server's other loops still live while
  it runs).
- c3 tui: Work toward a goal... (its objective); the Loops view shows a
  goal's name, turn, checks, spent and milestones; r opens its report.
- Server checks: 6 more. TUI checks: 68 (2 more). The stand-in Codex gives
  a canned reply when asked (FAKE_CODEX_REPLY_FILE).

v1.29: goals on the desktop (round 3, stage N, feature 19 slice 19a; plan of record step 15a).
- Work toward a goal...: a long-running objective (hours or days), its name,
  "done when" in your words, a budget, a time and a number of turns. It
  runs as a loop (a new kind, work/loop_core) in its own worktree, a fresh
  session each turn.
- work/goal_core (portable): each turn's PROGRESS and MILESTONE lines go
  into the goal's journal, which every prompt carries (a fresh session
  knows where things stand); the project's definition of done
  (.c3code/done.json) is its check after every turn, and what failed goes
  into the next prompt; it's done when the agent says GOAL DONE and the
  checks agree. A checkpoint (a commit on the goal's branch) after each turn
  that changed something, and going back to one. The milestone report
  (Markdown: where it stands, the checks, milestones, checkpoints, the
  journal), rewritten after every turn, in the data folder's goals.
- A goal that was running goes on by itself after a restart (other loops
  come back paused, as before). Goal: open its report; Goal: back to a
  checkpoint... (named so the palette's "go back" doesn't take it for
  Rewind). A milestone tells the desktop's notifications.
- Fixed: a loop's thread title was cut to its first letters ("Loop: x").
- Unit checks: 915 (22 more). Desktop: t80_goal, t81_goal_restart.
- Next: 19b (goals on c3code-server and in c3 tui).

v1.28: one scheduler, and race steps in agent teams (round 3, stage N, feature 18 slice 18c; plan of record step 14c). Feature 18 is done.
- work/sched_core (portable): the rules of work that waits for other work,
  in one place: what may start (all it waits for is done), whether there's
  room (so many at a time; nothing while held), what a failure stops (what
  waits for it, and what waits for that), when it's all settled, the plan's
  check (names, what they wait for, loops), and what a message queued
  behind a thread does when that turn ends (goes, waits for a better one,
  or comes back). The agent team's tasks and the task batch's are its
  nodes (each task struct starts with the scheduler's fields); the
  desktop's "Send this after another thread's turn" asks it.
- A race can be a team's step: "agent: claude, codex" in the plan. Each
  agent tries it in its own worktree; when they're done, a hidden read-only
  judge compares them (the race's question) and the pick lands on the
  team's branch; the others' worktrees go. One that finished alone lands
  without a judge; an unclear judge: the first that finished well. The
  tasks after it start from the winner's work. The graph shows each
  attempt, then who won and why. On the desktop and c3code-server (and in
  c3 tui's team view); the planner may suggest one for a hard task.
- Unit checks: 893 (38 more). Server checks: 2 more. Desktop: t79_team_race.

v1.27: agent teams on c3code-server and in c3 tui (round 3, stage N, feature 18 slice 18b; plan of record step 14b).
- c3code-server: an agent team, the owner's, one at a time. POST
  /api/team/plan (a goal, in a thread's project or a folder: a hidden
  read-only planner, Claude when it's there, writes the plan; or send your
  own "plan"), GET /api/team (the plan, or the planner at work; the team:
  its tasks, each with its thread, the graph, running, held or finished),
  POST /api/team/start (the plan as it is, or a changed one; how many at a
  time), /stop, /resume, /finish (merge what landed), /discard. Tasks run
  in their own worktrees and land on the team's branch, as on the desktop;
  saved in the index, back held after a restart. The agents a plan can use
  are the ones this server can run.
- c3 tui: Agent team: split a goal across agents... (the goal, then the
  plan; s starts it), the team's view (the graph, live; s stop, r resume,
  m merge what landed, x clear).
- Server checks: 7 more. TUI checks: 66 (2 more). The stand-in agents
  write a file of their own in a worktree when asked (FAKE_WRITE).
- Next: 18c (the task batch, "after" and races on the team's scheduler).

v1.26: agent teams on the desktop (round 3, stage N, feature 18 slice 18a; plan of record step 14a).
- Agent team: split a goal across agents... A hidden read-only planner (the
  thread's agent) splits the goal into tasks, each with an agent (among the
  ones installed here) and the tasks it waits for. You review the plan in a
  dialog, change it or write your own (Ctrl+Enter starts it), and choose how
  many run at a time.
- Each task runs in its own worktree, as its own thread. When it's done, its
  work is committed and lands on the team's branch (in the team's own
  worktree); the tasks after it start from there, with that work in their
  folder. A task that fails, or whose work conflicts, stops the tasks after
  it (their branches stay, with their work). At the end the team's branch
  merges into the project, and the worktrees go.
- The agent team window: the live graph (each task, its agent, what it
  waits for, its state), Stop starting new tasks, Resume, Merge what landed.
  Saved, and back held after a restart (Resume the agent team).
- work/team_core (portable): the plan (its format, checked for unknown tasks,
  loops, agents that aren't here), which task starts next, landing, what a
  failure stops, the graph, saving it. git core: a worktree from a given
  branch.
- Unit checks: 855 (35 more). Desktop: t78_agent_team (Claude and Codex).
- Next: 18b (the server and c3 tui), then 18c (the batch, "after" and races
  on the one scheduler).

v1.25: handoff notes (round 3, stage M, feature 17; plan of record step 13). Feature 17 is done.
- One action writes a handoff of a thread for a teammate (or yourself next
  week): what was done, the decisions, the open questions and the next
  steps, then links to the thread (and the one it went on from) and its
  commits (its branch's own, or the ones since it started). A hidden
  read-only helper writes the four parts; when it leaves one out or doesn't
  answer, the handoff says so (and lists the commits as what was done).
- work/handoff_core (portable): the helper's prompt, the commits (git), the
  handoff itself and its file name; shared by the desktop and the server.
- Desktop: Write a handoff... (who it's for, or nobody: whoever picks it up).
  Saved in the data folder's handoffs, on the clipboard, said in the thread
  with a chip to open it; a thread shared with the team sends it to the team
  server too. Open the handoffs folder.
- c3code-server: POST /api/handoff (a thread you may comment on; written in
  the background, said in the thread; the thread's link is how you reached
  the server), GET /api/handoffs (the ones you may read: yours, the ones for
  you, and those of threads shared with you), /api/handoffs/get, /add (a
  desktop's), /remove (its author or the owner). Kept in <data>/handoffs.
  core/http: a request's Host header.
- c3 tui: Write a handoff of this thread..., Handoffs (pick one to read it).
  The document view (the context, the outline, a handoff) now covers the
  whole screen: the thread list showed through it before.
- Unit checks: 820 (19 more). Server checks: 9 more. TUI checks: 64 (2
  more). Desktop: t77_handoff.

v1.24: team packs on the server and in c3 tui (round 3, stage M, feature 16 slice 16b; plan of record step 12b). Feature 16 is done.
- c3code-server: team packs are its owner's, in <data>/packs. POST
  /api/packs/fetch (the clone runs on the request's own thread, not the
  server's), then what it brings in GET /api/packs ("pending") until POST
  /api/packs/accept or /reject; POST /api/packs/update (in the background,
  and once a day), /rules (its rules in a thread's project), /remove. A
  pack's plugins load from its folder; its MCP servers reach the server's
  agents with the project's (Claude gets a merged file).
- work/pack_core: a pack's rules in a project (AGENTS.md, CLAUDE.md
  importing it) and removing a pack's folder, now shared by the desktop and
  the server. platform: pl_remove_dir.
- c3 tui: Add a team pack... (what it brings, then yes or no), Team packs,
  Update team packs, Use the team's rules in this project, Remove a team
  pack...
- Unit checks: 801 (5 more). Server checks: 11 more. TUI checks: 62.

v1.23: team packs on the desktop (round 3, stage M, feature 16 slice 16a; plan of record step 12a).
- A team pack is a git repository with pack.json (name, version,
  description) and any of AGENTS.md (the team's rules), recipes.md,
  plugins/, routing.json and mcp.json.
- Ctrl+K > Add a team pack...: fetched, then what it brings is shown before
  you add it. Its recipes become a part of your recipes.md; its plugins
  load from its folder (they still ask before they first run); its routing
  fills the agents you hadn't set; its MCP servers join every project's
  (the project's own win on a name). Use the team's rules in this project
  puts its AGENTS.md into the project's (between markers; CLAUDE.md imports
  it). Team packs lists them; Update team packs looks now (and once a day
  at start-up): a newer version is fetched and applied again, the projects'
  rules too. Remove a team pack takes its parts out.
- work/pack_core (portable): pack.json, what a pack brings, versions, a
  pack's part of a Markdown file, merging MCP servers and routing, fetching
  and updating with git.
- New desktop test t76: a pack from a git repository, its rules in a
  project, a newer version picked up and applied. Unit checks: 796 (22
  more, a real clone and update among them).

v1.22: a thread shared with the team (round 3, stage M, feature 15 slice 15b; plan of record step 11b). Feature 15 is done.
- work/mirror_core: what the desktop pulls from a team server (comments,
  messages to send, stop, an approval's answer, a take-over), the words it
  writes into its conversation, and a take-over's first prompt.
- The desktop: Share this thread with the team... (your link to the team
  server, and how they can join in: watch, comment, approve or control);
  Stop sharing this thread with the team. It runs on the desktop; every 2
  seconds the desktop sends its conversation (when it changed), whether
  it's working and the approval it waits for, then takes in what the team
  did: their comments go into the conversation, a message from someone with
  control is sent (or queued), stop stops, an approval's answer answers it,
  a take-over is said. Shared threads go on being sent after a restart.
- c3code-server: POST /api/mirror/new, /api/mirror/push, GET
  /api/mirror/pull (the desktop's own: a teammate can't empty its queue). A
  desktop's thread shows its conversation, then what the team did since;
  sending, stopping and answering go to the desktop; what only an agent on
  the server could do (loops, the spec, commits...) is refused, with why.
  POST /api/takeover continues it on the server as your thread, from the
  conversation so far; the desktop is told who and where.
- c3 tui: Take over this thread here...
- New desktop test t75: sharing a thread with the team on a real
  c3code-server, a teammate's comment coming back. Unit checks: 774 (7
  more). Server checks: 11 more. TUI checks: 60.

v1.21: the team server (round 3, stage M, feature 15 slice 15a; plan of record step 11a).
- work/share_core: the people a server knows (a name and a token each;
  the server's own token is its owner's), each thread's sharing (private,
  or the team can watch, comment, answer approvals, take control) and why
  a request isn't allowed.
- c3code-server: --name (the owner's name, as the team sees it). POST
  /api/people/add (the owner: a teammate's token, shown once),
  /api/people/remove, GET /api/people, /api/me. Each thread has an owner
  (whoever started it) and a sharing level (POST /api/share, its owner's):
  a private thread isn't listed or there for others, and every request on
  a thread is checked against it; the board, batches, races, plugins,
  spending and people are the server's owner's. Every entry says who sent,
  commented or answered; the conversation shows their names. POST
  /api/comment (a teammate's comment, in the thread), POST
  /api/comment/send (passed to the agent, with whose it is). The live
  events go only to the people who may see them. A new plugin can only be
  trusted by the server's owner.
- c3 tui: Share this thread..., Comment on this thread..., Pass the last
  comment to the agent, Add a teammate to this server...; the status bar
  says whose a thread is and how it's shared.
- Unit checks: 767 (14 more). Server checks: 15 more. TUI checks: 59.

v1.20: plugins in the engine; stage J done (round 3, stage J, feature 3 slice 3j and TUI slice 1e-iii; plan of record step 10).
- work/plugins_core: the plugins folder read (a folder each, with a
  plugin.json), trust (the manifest's SHA-256: a changed plugin asks
  again), a command's C3_* environment, running it, and where its output
  goes, in the desktop's words. The desktop's plugins run on it.
  platform: pl_list_dir, pl_make_dir; pl_run_shell takes an environment.
- c3code-server: plugins in <data>/plugins. GET /api/plugins (what's
  loaded, and what isn't and why), POST /api/plugins/reload, POST
  /api/plugins/run (the first run of a plugin answers 409 with the
  question; again with "trust": true). The output goes into the thread or
  to the agent; "composer" output goes into the thread to send yourself.
  A thread's C3_THREAD_TITLE is its title as shown ("New thread" until
  it's named).
- c3 tui: each plugin's command in Ctrl+K, the trust question first;
  Plugins... and Reload plugins.
- Features 1 (the TUI) and 3 (one engine) are done: every workflow runs
  on the shared engine, and c3 tui has them all over c3code-server (the
  review gate stays the desktop's, for now).
- Unit checks: 753 (11 more). Server checks: 7 more. TUI checks: 56.

v1.19: the git workflow in the engine (round 3, stage J, feature 3 slice 3i; plan of record step 9).
- git/git_core: the commit message's first draft, and committing, pushing
  and a pull request (the GitHub CLI, or GitHub's compare page), with the
  project's pre-commit check first; the desktop's commits run on it (its
  commit code is under half the size). platform: pl_run_shell runs a
  command line in the system's shell (cmd.exe on Windows, /bin/sh
  elsewhere).
- c3code-server: GET /api/commit/draft; POST /api/commit with "action"
  (commit, push or pr; "message" or the draft; "before_commit") runs in the
  background, and what happened goes into the thread, with the pull
  request's link. (POST /api/commit without "action" commits as before.)
- c3 tui: Commit and push..., Commit, push and open a pull request... (the
  drafted message to change first; nothing to commit: the branch as it is).
- Server checks: 5 more (with a stand-in GitHub CLI and a local remote).
  TUI checks: 55.

v1.18: the spec and memory on the server and in c3 tui (round 3, stage J, feature 3 slice 3h; plan of record step 8).
- work/spec_parse: the spec's prompts (the next item; a spec loop's goal).
  work/memory_rank: the best matches, and the words the agent is given
  about an earlier thread. The desktop's spec and memory use them.
- c3code-server: GET /api/spec (how far, the next item), POST
  /api/spec/create (from the template, at the repository's top), POST
  /api/spec/next; a spec loop (POST /api/loops with "spec": true or kind
  "spec"), done when every item is ticked. POST /api/memory/search lists
  the project's earlier threads about it in the thread; POST
  /api/memory/give gives the agent what one found; after a thread's first
  turn, a related earlier thread is suggested (and in its JSON).
- c3 tui: Project spec, Work on the next spec item, Work through the spec,
  Search this project's past threads, Give the agent what the related
  thread found. The command palette has room for all of them (it had a
  fixed limit of 24, which hid the plain-words request).
- Server checks: 11 more. TUI checks: 54. Unit checks: 742.

v1.17: the board and batches on the server and in c3 tui (round 3, stage J, feature 3 slice 3g-2; plan of record step 7b).
- c3code-server: GET /api/board (the cards by column, one project or all,
  and the batch); POST /api/backlog, /api/backlog/edit, /api/backlog/remove;
  POST /api/board/move (a backlog card starts, in its own worktree in git;
  a thread goes to Review or Done; a refused move says why, as the desktop
  does); POST /api/batch, /api/batch/stop, /api/batch/resume (N tasks at a
  time). The backlog, each thread's stage and the batch are saved; a batch
  comes back held after a restart.
- work/board_core: the move rules (what a move does, or why not) and the
  column names, shared by the desktop and the server.
- c3 tui: the Board view (six columns; 1-6 move a card, Enter opens or
  starts it, a adds a card, d removes one, b runs a task batch, s and r stop
  and resume it).
- New desktop test t74: moving cards on the board. Server checks: 13 more.
  TUI checks: 52 (4 more). Unit checks: 737.

v1.16: the board's core, portable (round 3, stage J, feature 3 slice 3g-1; plan of record step 7a).
- work/board_core: the backlog (add, edit, remove, start a card; an
  imported GitHub or Linear issue isn't added twice), which threads the
  board shows (newest first; Done ones from the last week, at most 30), and
  the task batch (which task starts next with N at a time, when it's
  finished, saving it, coming back held after a restart).
- The desktop's board, task batches, and the GitHub, Linear and triage
  imports run on it; the batch's folder is kept in UTF-8 like a thread's.
- Unit checks: 730 (14 more).

v1.15: races on the server and in c3 tui (round 3, stage J, feature 3 slice 3f-2b-2; plan of record step 6c-2b).
- c3code-server: POST /api/races races agents on a task from a thread's
  repository: one worktree thread per agent, named as the desktop names
  them. GET /api/races lists each attempt's state, files changed, lines
  added and removed, time and cost. POST /api/races/judge asks a read-only
  judge (work/race_core's prompt and verdict); its pick goes into each
  attempt. POST /api/races/pick commits the winner, merges it back and can
  discard the others' worktrees.
- c3 tui: the Races view (tick the agents, the task, then each attempt
  live; j asks a judge, w picks the winner, Enter opens its thread). This
  finishes 1e-i: loops and races in the TUI.
- Server checks: 8 more. TUI checks: 48 (3 more).
- Test machine: Wine 9 aborts at start without /run/user/<uid>; the setup
  script and the test helpers make it.

v1.14: worktrees, portable (round 3, stage J, feature 3 slice 3f-2b-1; plan of record step 6c-2a).
- git/git_core: a worktree made (beside the repository, branch c3/<name>,
  numbered when taken), merged back (in the desktop's words), and removed;
  the branch, and whether there are uncommitted changes. The desktop's
  worktrees use them (git/worktrees.c: 216 lines to 169).
- c3code-server: POST /api/new with a "worktree" name makes the thread in
  its own worktree (kept in the index); /api/worktree/merge (refused while
  there are uncommitted changes) and /api/worktree/discard.
- 716 unit checks; server checks: 4 more.

v1.13: bugs from real use (plan of record step B1).
- The top bar and the status bar no longer leave old pixels behind when the
  window is resized (each control's old edges stacked beside it; the status
  bar's old shortcut text under "Context 3%"). The main window now repaints
  all of itself on a resize, not just the newly uncovered strip: everything
  in those bars is aligned to the right, so all of it moves. (Real Windows
  only; Wine repaints everything, which is why the tests never caught it.)
- The agent dropdown is wide enough for "OpenCode" and "Qwen Code".
- Checked and not reproduced on v1.12: Markdown tables shown raw (they render
  both while streaming and when finished); Codex not found after its new
  installer (v1.12 looks in the installer's folders).
- A regression test widens the window step by step (t73).
- A unit test no longer depends on how a particular version of less draws
  (some don't move to the top of the screen first).

v1.12: races' core, portable (round 3, stage J, feature 3 slice 3f-2a; plan of record step 6c-1).
- work/race_core: how much each attempt changed (new files count too), what
  the judge is asked (word for word), reading its verdict (the first
  "WINNER: n", even after narration), and the winner's commit message. The
  desktop's races use it (features/race.c: 353 lines to 333); c3code-server
  and c3 tui are next (3f-2b).
- 707 unit checks.

v1.11: loops on the server (round 3, stage J, feature 3 slice 3f-1b; plan of record step 6b).
- c3code-server runs loops on the same core as the desktop (work/loop_core):
  custom, Understand -> Plan -> Execute -> Reflect, and QA. POST /api/loops
  starts one on a thread (its goal, the check, the limits, fresh sessions);
  GET /api/loops lists them; /api/loops/pause pauses and resumes (approving
  the plan, for Understand -> Plan -> Execute -> Reflect); /api/loops/stop.
  Every message as the desktop says it. Ralph and triage loops stay the
  desktop's for now (their files and ticket sources are its own).
- c3 tui: Ctrl+K > Loops (every loop: its kind, state, iteration, stage and
  why; p pauses or resumes, s stops, n starts one) and Start a loop on this
  thread... (the kind, then the goal, or for QA the test command).
- git_fingerprint: "did anything change?", in the git core; the desktop's
  loops and the server's both use it.
- Two ways output could silently go missing on Linux and macOS, fixed: the
  terminal's writer dropped the rest of a frame on some write errors (the
  screen then out of step with every frame after it), and a pseudo-
  terminal's writer dropped keystrokes on an interrupted write. Both now
  wait or retry instead.
- Diagnostics: C3_HTTP_TRACE (each request c3 tui makes, and how long it
  took) and C3_IO_TRACE (failed writes, and what the terminal was sent).
- Known, open: one TUI check (rewind) failed intermittently while this was
  built. Investigated at length (not the server, not the kernel's pseudo-
  terminals, not the test's terminal emulator); it hasn't recurred in 18
  runs since. The test now keeps full evidence when any check fails (the
  raw bytes, where each process is waiting, what was written and received).
- 701 unit checks; server checks: 4 more; TUI checks: 45.

v1.10: loops' core, portable (round 3, stage J, feature 3 slice 3f-1a; plan of record step 6a).
- work/loop_core: what each kind of loop sends (custom, Ralph, Understand ->
  Plan -> Execute -> Reflect, QA, ticket triage: every prompt word for word)
  and what happens after an iteration (the check, "did anything change?",
  QA's pre-check and re-runs against flaky tests, the stages and the plan's
  review, triage's batches, the limits), as a pure function: it decides and
  says what to show; the front end sends, runs the check, shows. The
  desktop's loops run on it (work/loops.c: 630 lines to 502); c3code-server
  is next (3f-1b).
- tools/cedit.py: the helper the refactors use to remove a function's
  definition safely (never its prototype).
- 696 unit checks.

v1.09: undo and redo, everywhere (round 3, stage J, feature 3 slice 3e; plan of record step 5).
- Mapping 3e showed checkpoints are already one implementation (git/git_core,
  which the desktop wraps and the server calls); what differed was what's
  built on them. So: a turn's change summary is portable (git_turn_summary:
  the tree's checkpoint at the turn's end against its start, new files
  included), and c3code-server records it as the desktop does ("1 file
  changed, +1 −0"); POST /api/undo and /api/redo put a turn's files back,
  and back again, in the desktop's words.
- tools/setup_test_env.sh: the desktop's test environment from nothing (the
  cross-compiler, Wine, the tools the tests drive the app with, and Git for
  Windows inside Wine, with the fix it needs there).
- c3 tui: Ctrl+K > Undo the last turn... (it asks first, as the desktop
  does) and Redo the undo.
- 683 unit checks; server checks: 4 more; TUI checks: 44.
- Known: one TUI check failed once in nine runs while this was released, and
  couldn't be reproduced; which one wasn't kept. make tui-test now keeps the
  whole run in build/tui-test.log, so the next time says which and shows the
  screen.

v1.08: one turn engine for every agent (round 3, stage J, feature 3 slice 3d-3b; plan of record step 4c-2; slice 3d done).
- The desktop's Claude runs on engine/turn too. Claude's protocol is thin, so
  the engine sends (images included) and interrupts; everything else is the
  desktop's and unchanged (its log of Claude's lines, which the history is
  replayed from; live streaming; accounting; compactions).
- With that, slice 3d is done: Claude, Codex and the seven ACP agents run on
  one turn engine, on the desktop and c3code-server alike, and the desktop's
  old protocol code is gone (the provider table: 78 lines to 11).
- A replay test (t48) that failed now and then when the machine was busy now
  waits for its window instead of a fixed pause.
- 675 unit checks.

v1.07: each agent's command line, built in one place (round 3, stage J, feature 3 slice 3d-3a; plan of record step 4c-1).
- engine/agent_cmd builds Claude's command line (its mode, a resume or a
  fork, the model, the effort, other folders, the project's MCP servers, the
  sandbox) and Codex's (the project's MCP servers as -c overrides, the
  sandbox, app-server), from one set of options, for the desktop and
  c3code-server alike. The server's Claude agents now get the project's MCP
  servers, and its Codex agents too.
- A command line that wouldn't fit is refused, with why, not cut short (a
  cut could drop the MCP servers or the sandbox).
- 674 unit checks.

v1.06: the ACP agents on the turn engine (round 3, stage J, feature 3 slice 3d-2c; plan of record step 4b-3).
- Grok, OpenCode, Cursor, Gemini, Qwen Code, Goose and Copilot run on
  engine/turn on the desktop, as on c3code-server: the engine owns the
  protocol; the desktop keeps how it all looks (the same code as before), its
  permission UI, Cursor's questions, and applying your model and mode. Their
  old protocol code is gone (providers/acp.c: 581 lines to 355).
- The engine gained what the desktop always did, so c3code-server has it
  too: an agent's request is always answered (Cursor asking a question on the
  server no longer waits for ever); a reopened session's history isn't shown
  twice; a start, a sign-in or a reopen that fails says so and recovers or
  stops waiting; the agent's own reason a turn ended ("Stopped at the token
  limit"); images; and the project's MCP servers (.mcp.json) go to the
  agent's session (the server never sent them).
- 667 unit checks; server checks: 1 more.

v1.05: Codex on the turn engine (round 3, stage J, feature 3 slice 3d-2b; plan of record step 4b-2).
- The desktop's Codex runs on engine/turn, as c3code-server does: the engine
  owns the protocol (opening, resuming or forking the thread, requests and
  their answers, approvals, interrupting, a turn's end); the desktop keeps
  how it all looks (the same code as before), its approvals' look, and its
  follow-ups. Its old protocol code is gone (providers/codex.c: 611 lines to
  363).
- The engine gained what the desktop always did, so the server has it too:
  a resume or a fork that fails starts a new thread and says so; a start or
  a turn that fails says so and stops waiting; an approval that names only
  its item is described by that item (so the allow list matches it, and the
  server's approvals say what they're for); an interrupt that's taken is
  known (the desktop then ends the turn gently, not the session).
- Stages O (visibility: traces to LangSmith, Langfuse or any OpenTelemetry
  tool, or a viewer of c3code's own) and P (plain, precise language, after
  ASD-STE100) are planned, after stage N: see ROADMAP.md.
- 652 unit checks.

v1.04: the engine carries what the desktop shows (round 3, stage J, feature 3 slice 3d-2a; plan of record step 4b-1).
- The parsers (providers/codex_rpc, acp_rpc) and engine/turn carry tool steps
  with their id, kind, diff or output and progress; the agent's thinking
  (ACP's, gathered from its pieces); its plan; its mode, its options and its
  session's catalog of modes and models.
- c3code-server shows an edit's diff and the agent's plan (a checklist, the
  step under way marked) in the conversation, so c3 tui and the remote page
  do too.
- The stand-in agents send a plan ("show a plan") and an edit with its diff
  ("edit the file"), for the end-to-end checks.
- 637 unit checks; server checks: 2 more; TUI checks: 43.

v1.03: one turn engine (round 3, stage J, feature 3 slice 3d-1; plan of record step 4a).
- engine/turn: the state machine around an agent's session, for Claude,
  Codex and the ACP agents: the handshake, a message waiting for the session,
  the agent's lines into events, approvals and their answers (ACP: the
  agent's own options), stopping, a turn's end, the process dying mid-turn.
  It writes nothing itself: everything goes through a sink the front end
  gives it, so it's unit-tested with recorded agent lines.
- c3code-server runs on it: its own copy of all that is gone (server.c
  1,033 lines to 881), and every server and TUI check passes unchanged. The
  desktop's providers move onto it next (3d-2, 3d-3).
- 630 unit checks; server checks unchanged; TUI checks: 42.

v1.02: requests in plain words (round 3, stage L, feature 14; plan of record step 3 of 16).
- Ctrl+K understands requests: "switch to codex", "new codex worktree thread
  for the login bug", "show me what failed", "what changed", "outline",
  "undo that", "find PORT", "stop"... What it understood comes first, as a
  preview ("New worktree thread with Codex: the login bug"); Enter does it,
  and anything that undoes asks first, as it always does. Requests it
  doesn't recognise are left to the ordinary search: it doesn't guess.
- Modes by name ("plan mode", "switch to accept edits mode": the current
  agent's own modes) and commits ("commit as Fix the port": the commit
  dialog, with your message, for you to check and commit).
- c3 tui: the same in Ctrl+K, for what it can do exactly: a new thread with a
  task, what changed, the outline, the context, rewind (it asks), stop, a
  commit with your message.
- When the rules don't know a request (three words or more), Ctrl+K offers
  "Ask a quick model which command you meant": only if you choose it (it
  takes a moment and a little money, and your words go to the agent's quick
  model). The model may only pick one of the commands that apply now, by its
  exact name; anything else is no answer. Its pick opens in the palette, for
  you to run or not. Nothing is guessed, nothing runs without you.
- Stage L is done with this release.
- work/intent (portable, unit-tested): the rules, and reading the model's pick.
- 609 unit checks; 72 regression tests; TUI checks: 42.

v1.01: the outline of a long thread (round 3, stage L, feature 13; plan of record step 2 of 16).
- Ctrl+Shift+O, Outline of this thread: every request (its first line), its
  result as the log recorded it (files changed, the definition of done, an
  error, marked), and up to two of the agent's own sentences that state a
  decision ("I'll read PORT from the environment instead of..."), quoted,
  never summarised. Enter jumps the transcript to that request; Ctrl+C copies
  the outline as Markdown. It's rebindable ("outline" in keys.json).
- c3code-server: GET /api/outline; c3 tui: Ctrl+K > Outline of this thread.
- work/outline (portable, unit-tested), shared by the desktop and the server.
- 578 unit checks; 70 regression tests; TUI checks: 41.

v1.00: everything that needs you, and quiet hours (round 3, stage L, feature 12; plan of record step 1 of 16).
- The roadmap has a plan of record now (ROADMAP.md): the order from here, what
  each step needs, a status table updated with every release, and rules
  against drift. The order had drifted since v0.91 (stages K and L before
  stage J was finished) without being written down; next come 13 and 14, then
  stage J is closed (feature 3's remaining slices, each with the TUI parity it
  unlocks), then stages M and N.
- Ctrl+Shift+A, Everything that needs you (it was the approval inbox): one
  list across every thread and project, most pressing first and the oldest
  first within each: approvals and questions, then threads that aren't done
  (their checks fail) or whose CI fails, then ones that stopped with an
  error, then replies you haven't read. Enter opens a thread; on an approval,
  A, Y, D and R answer it as before.
- Phone notifications: quiet hours (22:00-08:00, across midnight too). In
  them, pushes wait, and one digest comes when they end ("While you were
  away: 3 finished, 1 failed, 1 needs you"); a thread that needs you still
  comes through, unless you turn that off.
- work/focus (portable, unit-tested).
- 571 unit checks; 69 regression tests.

v0.99: accessibility (round 3, stage L, feature 11).
- High contrast: c3code follows Windows' high-contrast setting (and changes
  with it), drawing everything in the system's own colours: the transcript,
  the sidebar, the window, the buttons (Stop and Deny too), and code without
  syntax hues. Settings > High contrast: follow Windows, always, or never.
  Any colour a scheme offers that doesn't reach 4.5:1 against the background
  (WCAG AA) is replaced by the text colour, so text always stands out.
- Keyboard focus is always visible: a focused button draws a clear ring.
- c3 tui: Ctrl+K > Theme cycles dark, light and high contrast (or
  C3_THEME=contrast): no colours of its own, the terminal's (whatever
  high-contrast scheme it has), with bold, underline and inverse.
- c3code has no decorative animation to switch off: its timers move real
  things (statuses, streaming text).
- Inside: the colours are a palette (ui/contrast.c) read where they were
  constants, so they can change while c3code runs; the transcript's styles
  take theirs from it.
- 564 unit checks; 68 regression tests.

v0.98: keys on the desktop (round 3, stage L, feature 10).
- The desktop's shortcuts are named actions now (palette, new_thread, find,
  history, help, next_waiting, board, terminal, split...), each with its
  usual key, and %APPDATA%\c3code\keys.json (or ~/.config/c3code/keys.json,
  c3 tui's place) changes them: the same file and format as c3 tui, where
  the names mean the same thing ({"palette": "Ctrl+E"}). The old key is free
  again. And any Ctrl+K command can have a key: "command:<its name>".
- A binding needs Ctrl, Alt or a function key (a plain key would stop you
  typing it); a key that's taken, or a name that isn't anything, is refused,
  with the reason on the status line when c3code starts. F1's list shows
  the keys as you've bound them. Ctrl+K > Keys... opens keys.json (a
  template with every action, the first time).
- Inside: the desktop builds c3 tui's portable keymap (tui/keys, tui/keymap);
  their modifier and mouse-button names became KM_* and MBT_*, which don't
  collide with Windows' own MOD_* and MB_*.
- 559 unit checks; 67 regression tests.

v0.97: first steps and help (round 3, stage L, feature 9).
- A new thread says where it is and what to do: the project (and its kind:
  Node.js, Python, Rust, Go... from its marker files), the agents c3code
  found (or how to get one), and three safe first tasks worded for that kind
  of project, which only look and change nothing. In Ctrl+K they're
  "Suggested: ..." commands: pick one and it's in the message box.
- F1 starts with "Right now you can": every command that applies to the
  current thread, with what it does and its key, made from the command
  registry, so it can't fall behind what c3code can do; the key reference
  follows.
- c3 tui does the same: an empty thread shows its project, its kind and the
  three safe first tasks; they're "Suggested: ..." in Ctrl+K. (The server
  tells it each thread's project kind.)
- work/onboarding (portable, unit-tested), shared by the desktop, the server
  and the TUI.
- 559 unit checks; 66 regression tests; TUI checks: 40.

v0.96: what's in the agent's context (round 3, stage K, feature 8; stage K done).
- Ctrl+K > What's in the agent's context?: as far as c3code can know, and
  plainly what it can't: the total in use (as the agent reports it), the
  instruction files that agent reads (CLAUDE.md, AGENTS.md, GEMINI.md,
  Copilot's, and your own in your home folder) with their size, the
  conversation since the last compaction (what was said; what its tools
  returned, often the bigger part), what c3code added (a rewind's context),
  the project's MCP servers; the rest is the agent's own system prompt and
  tools, which c3code can't see. Past 70% full, it suggests compacting.
- c3code-server: GET /api/context; c3 tui: Ctrl+K > What's in the context?
- Fixed: a single huge message (a big paste, a long log line: 40,000
  characters or so in one paragraph) froze the window while the text control
  laid it out. The transcript now starts a new paragraph every 3,000
  characters or so (at a space, never inside a character); the log keeps it
  whole.
- Fixed: Ctrl+K couldn't find commands with an apostrophe ("whats" didn't
  find "What's ..."): apostrophes are ignored when searching.
- work/context_report (portable, unit-tested), shared by the desktop and the
  server.
- 550 unit checks; 65 regression tests; server checks: 53; TUI checks: 40.

v0.95: sandboxed runs (round 3, stage K, feature 7).
- A project's .c3code/sandbox.json says what agents may touch:
    {"files": "project", "network": false, "strict": true}
  c3code builds no sandbox of its own: it turns on each agent's own,
  OS-level one, and says plainly when there's none.
  - Codex: workspace-write (or full access for "anywhere"), the network as
    the policy says. Enforced by the OS on Linux and macOS; on Windows,
    Codex's sandbox blocks the network more weakly, and c3code says so.
  - Claude Code: its sandbox, with the unsandboxed escape hatch off. It runs
    on Linux, macOS and WSL2, not native Windows: there, a thread says it
    isn't sandboxed (run it on c3code-server on Linux to have it).
  - The other agents: none c3code can turn on, said so.
- Every session says what protects it. With "strict": true, an agent that
  can't be sandboxed doesn't start (on Linux, Claude also fails closed if
  its sandbox is missing). Ctrl+K > Set up a sandbox policy.
- c3code-server applies it the same way, and reports each thread's level;
  c3 tui shows it on the status line (sandboxed, partly, not).
- work/sandbox_policy (portable, unit-tested), shared by the desktop and the
  server.
- 540 unit checks; 63 regression tests; server checks: 52; TUI checks: 40.

v0.94: rewind to any message (round 3, stage K, feature 6).
- Right-click any message > Rewind to before this (or Ctrl+K > Rewind to
  before the last turn). It asks once, then: the folder's files go back to
  how they were when that turn started (Redo in the original thread brings
  them back), a new "Rewound:" thread holds the conversation up to there
  (the original stays as it was), and your request is back in the message
  box, ready to change and send. The agent starts a fresh session (no agent
  can resume part-way through one): your next message carries the
  conversation so far, compactly, so it works the same for every agent.
- c3code-server takes a checkpoint when a turn starts; GET /api/thread lists
  your requests; POST /api/rewind does the rest. In c3 tui, Ctrl+K > Rewind
  to before... lists your requests, newest first, asks, says "Rewinding...",
  then opens the new thread with the request in the message box.
- Palettes in c3 tui say what you're choosing ("Which agent?").
- Undo is now the question and the restore apart (undo_to asks, undo_restore
  doesn't), so a rewind asks once, not twice.
- work/rewind (portable, unit-tested), shared by the desktop and the server.
- 527 unit checks; 62 regression tests; server checks: 48; TUI checks: 40.

v0.93: explain this change (round 3, stage K, feature 5).
- Ctrl+K > Explain the last turn's changes: c3code's account of what the
  turn changed, from what it knows for certain, riskiest first: each file
  (created, deleted, or lines added and removed), how many times the agent
  edited it this turn (or that it didn't), the risk rules' reason when one
  applies (a secret, a deleted test, a migration...), the sentences where
  the agent talked about that file, and the start of its last message, "in
  the agent's words". Nothing is generated, so nothing is invented. It
  appears as an Explanation in the thread, not as the agent talking.
- Ctrl+K > Ask the agent to walk me through its changes: its own account,
  hunk by hunk, with what it's unsure of and what to check by hand.
- c3code-server: GET /api/explain. In c3 tui's review, e shows the
  explanation where the diff was (e again: the diff).
- Fixed: git/review_core ran git through the PATH; on Windows Git for Windows
  often isn't on it. It finds git the way the rest of c3code does.
- work/explain (portable, unit-tested), shared by the desktop and the server.
- 515 unit checks; 61 regression tests; server checks: 44; TUI checks: 38.

v0.92: a definition of done (round 3, stage K, feature 4).
- A repository's .c3code/done.json lists the checks that make a turn done:
    {"checks": [{"name": "tests", "run": "npm test"},
                {"name": "types", "run": "npx tsc --noEmit", "timeout": 300}],
     "fix_rounds": 2}
  Commit it and the whole team gets it. After a turn that changes files,
  every check runs: "Done: ✓ tests 4.2s · ✓ types 9.0s", or "Not done yet"
  with each failing check's output. With fix_rounds, failures go back to the
  agent on their own (it says which round), at most that many times (five
  at the most); then a chip offers "Fix the failing checks". Writing to the
  thread yourself starts the rounds again.
- Without a done.json, the project's test command works as it always did.
  A done.json that can't be used is reported, and the test command used.
- Ctrl+K > Set up a definition of done: a done.json from a template (with
  your test command), open in the editor.
- c3code-server runs the same checks after a turn, when the repository's
  uncommitted state changed since they last ran (a fingerprint: nothing runs
  again after a turn that only talked), with the same fix rounds; the
  result is in the conversation, and the thread's done state (met, not met)
  is in the thread list and the event stream. In c3 tui the sidebar marks a
  thread that isn't done (✗, a red dot) or is (✓), and so does the status
  line.
- work/done_checks (portable, unit-tested), shared by the desktop and the
  server; pl_now_ms, a monotonic clock in the platform layer.
- 500 unit checks; 60 regression tests; server checks: 43; TUI checks: 36
  (the TUI test now shows the screen when a check fails).

v0.91: spending and keymaps in the terminal (round 3, feature 1, milestone 1e).
- c3code-server records each finished turn (its cost, when) in a per-thread
  turns file, noticed in one place (its change detector) for every agent;
  GET /api/spending gives the last 30 days by day, agent and project, read
  with work/usage_line, the same parser as the desktop's Spending window.
- In c3 tui, Ctrl+K > Spending: 30 days as bars stacked by agent in each
  agent's colour, the peak and the dates, each agent's total, and what each
  project cost; r refreshes, Esc goes back.
- Keymaps (and feature 10's groundwork): every c3 tui action is rebindable in
  ~/.config/c3code/keys.json (or C3_KEYS), e.g. {"review": "Ctrl+E"}. A
  binding that clashes, or isn't a key a terminal can send, is refused with
  the reason on the status line, and the default stays. The palette and the
  status bar show the keys as bound; F1 lists them all. tui/keymap is
  portable and unit-tested.
- 486 unit checks; server checks: 40; TUI checks: 35.

v0.90: review in the terminal (round 3: feature 1, milestone 1d; feature 3's
first slice).
- In c3 tui, Ctrl+R reviews what changed in the thread's folder: the files
  (with lines added and removed; new files marked), the selected file's
  diff in colour, r to put a file back as it was committed (it asks first;
  a new file is deleted), c to commit everything with a message, Esc to go
  back. It follows the agent's changes while a turn runs.
- c3code-server: GET /api/changes, GET /api/diff, POST /api/revert and POST
  /api/commit (refused while the agent is working in that folder).
- One engine, a slice at a time: review now lives in git/review_core, a
  portable module the server (and, next, the desktop) share; paths are
  checked (no absolute paths, "..", options or quotes). The platform layer
  gained pl_run_len for output with NULs in it (git's -z), so file names with
  spaces, quotes or accents are safe.
- 469 unit checks; server checks: 39; TUI checks: 31.

v0.89: c3 tui, the terminal UI (round 3, feature 1, milestone 1c).
- c3 tui: your threads on c3code-server, full screen, in any terminal. The
  sidebar shows each thread's state (working, needs you); the conversation
  is rendered from Markdown and updates live from the server's event
  stream, including threads other clients start; the composer sends; an
  approval comes up in front (Yes / Always / No; Esc hides it, Ctrl+Y brings
  it back); Ctrl+N starts a thread (pick the agent, then the folder);
  Alt+Up/Down switches thread, Alt+N goes to the next one that needs you;
  Ctrl+X stops a turn; Ctrl+B hides the threads (a narrow terminal does it
  for you); Ctrl+K has the rest, including the light theme; Ctrl+C quits,
  even with a question showing.
- Inside: the screens depend only on tui/engine.h, a small interface; c3
  implements it over HTTP and the event stream (client/engine_http.c), the
  unit tests with a fake, and the in-process engine (feature 3) will too.
- 442 unit checks; TUI checks: 27 (seven against a real server).

v0.88: the TUI's widgets (round 3, feature 1, milestone 1b).
- tui/widgets: a list (selection, scrolling, mouse), a text view (styled
  lines, following new output until you scroll up), a multi-line composer
  (UTF-8-aware editing, word moves, Ctrl+W, Alt+Enter for a new line,
  history, paste), the palette (fuzzy, best first), a modal, frames, and a
  status bar whose key hints give way, least useful first, when space runs
  out. Colours come from tui/theme (dark and light).
- tui/md_term: Markdown wrapped for a terminal at any width: headings,
  emphasis, inline code, links, lists with hanging indents, quotes, tables,
  rules, and code coloured by c3code's lexer.
- core/fuzzy: portable fuzzy matching (letters together count most).
- c3 tui --gallery puts them together; make tui-test drives it in a
  pseudo-terminal (19 checks).
- 431 unit checks.

v0.87: live events (round 3, feature 2).
- c3code-server streams what happens as it happens: GET /api/events
  (server-sent events) says when a thread starts or stops working, needs
  you, changes its title, or gets a new entry in its conversation, and what
  an approval asks. A heartbeat keeps the connection honest; a client that
  falls behind is told to re-read rather than slowing anything down.
- c3 send and c3 watch follow the stream instead of polling (and still poll
  an older server). The remote page updates live from it too, and keeps its
  timers for the desktop's remote access.
- core/sse_hub (the subscribers and their queues) is portable and
  unit-tested; core/http reads event streams.
- The TUI's foundations (round 3, feature 1, milestone 1a): a terminal layer in
  the platform code (raw input, size, resizes; termios on Linux and macOS, the
  console's VT mode on Windows), tui/keys (one decoder for keys, modifiers,
  mouse and paste on every platform), tui/screen (a grid of cells; only the
  changes are drawn; wide characters placed exactly, whatever the terminal
  thinks their width is), tui/app (the event loop) and text/wcwidth.
  c3 tui --demo shows it working; make tui-test drives it in a
  pseudo-terminal and reads the screen back through c3code's VT parser.
- Inside, the layering check is clean again: the subagents feature now hears
  Claude's stream and sent messages through the event bus; features keep
  their own settings (SETTINGS_HOOK) and after-turn steps (AFTER_TURN) in
  their own files, so storage and the session layer name no feature.
- 391 unit checks; server checks: 34 (three for the events); TUI checks: 10.

v0.86: plugins (stage I, item 18; the roadmap is done).
- A plugin is a folder in %APPDATA%\c3code\plugins with a plugin.json:
    {"name": "Lint", "version": "1.0",
     "commands": [{"title": "Lint and fix", "run": "lint.cmd", "output": "send", "when": "git"}],
     "menu": [{"menu": "transcript", "title": "Explain this", "run": "python explain.py"}]}
  Its commands join Ctrl+K; its menu items join a project's menu, the
  transcript's or the settings ("menu": project, transcript, settings).
  "output": info (shown in the thread, the default), send (to the agent),
  composer (into the message box) or notify (the status bar); "when":
  always, thread or git.
- A command runs in the plugin's folder, in the background (two minutes at
  most), with C3_THREAD_FOLDER, C3_THREAD_TITLE, C3_AGENT, C3_PROJECT_FOLDER
  (a project's menu), C3_MESSAGE (the transcript's menu) and C3_DATA_DIR.
- A plugin is code you run: the first time, c3code shows what it will run
  and asks; the answer is kept for that exact plugin.json (its SHA-256), so
  a plugin that changes asks again. Ctrl+K > Plugins lists what's loaded
  (and why anything isn't); Reload plugins and Open the plugins folder too.
- Inside: commands and menu items can be made at run time, with a context
  (the registries in ui/commands.h and ui/menus.h); work/plugin_manifest
  checks manifests (portable, unit-tested).
- 354 unit checks; 59 regression tests.

v0.85: secrets in the Linux / macOS keyring (stage I, item 17).
- On Linux and macOS, c3code's platform layer keeps secrets in the system
  keyring: the Secret Service through secret-tool (GNOME Keyring, KWallet),
  or the macOS Keychain through security. Settings hold only a reference.
  The secret is handed over through a private temporary file, never a
  command line; with no keyring, nothing is sealed (never plain text, as
  before). Windows is unchanged (DPAPI).
- 344 unit checks (the keyring against a stand-in secret-tool).

v0.84: c3, a terminal client for c3code-server (stage I, item 16).
- c3 runs your agents on c3code-server from any terminal (Linux, macOS):
  c3 connect <the link the server prints>, then c3 list, c3 new <folder>
  [--agent codex] [--mode plan], c3 send <id> <message> (it follows the reply
  until the turn ends), c3 chat <id> (type, watch, repeat), c3 show, c3 watch,
  c3 approve <id> yes|always|no, c3 stop. Approvals are asked at the prompt;
  in a script, send and watch stop with exit code 3 and say what needs
  approval. The saved link (it holds the token) is private to you; C3_SERVER
  works instead. Build: make client.
- c3code-server's "unknown agent" message names all nine agents.
- Server checks: 31 (seven for c3).

v0.83: updates (stage H, item 12; stage H complete).
- Settings > Updates: where c3code's releases are, a GitHub repository
  (owner/repo: its latest release's .exe) or the address of a JSON feed
  ({"version","url","notes","sha256"}). With no source, c3code never checks.
- Once a day (and Ctrl+K > Check for updates) it asks; a newer version shows
  a chip: Update now, What's new, Not now. Update now downloads beside
  c3code.exe, checks the SHA-256 when the release gives one (GitHub's asset
  digest, or the feed's), swaps the files and restarts; the new version
  clears the old file once the old one has closed. If anything fails,
  c3code is left as it was.
- work/update_check (feeds, version order) and core/sha256 are portable and
  unit-tested; the platform layer can download binary files.
- 338 unit checks; 58 regression tests.

v0.82: spending (stage H, item 15).
- Ctrl+K > Spending: the last 30 days as a chart, a bar a day stacked by
  agent in each agent's colour (hover a day for its amounts), each agent's
  total, and what each project cost. "Export CSV" (or Ctrl+K > Export
  spending as CSV) writes date, agent, project, cost and tokens.
- The Usage window and Spending read turns' costs through one parser,
  work/usage_line (portable, unit-tested).
- 326 unit checks; 57 regression tests.

v0.81: phone notifications (stage H, item 14).
- Settings (or Ctrl+K) > Phone notifications: a push to your phone when a
  thread needs you (an approval or a question), when a turn finishes, and
  when one fails, each on or off. Through ntfy (a topic address: ntfy.sh or
  your own server, with the ntfy app) or a Telegram bot (its token is stored
  sealed for your Windows account; one that isn't sealed is never kept). By
  default only while c3code isn't the window in front. "Send a test
  notification" checks the setup.
- work/push_req builds the requests (portable, unit-tested: no header
  injection, web addresses only, Telegram's JSON escaped).
- 320 unit checks; 56 regression tests.

v0.80: share a thread as a web page (stage H, item 13).
- Ctrl+K > Share this thread as a web page: one self-contained HTML file to
  send anyone. The conversation with its code coloured (by c3code's lexer),
  light and dark styles from the reader's system, and no scripts at all:
  HTML an agent wrote is shown as text, never run, and only http(s), mailto
  and relative links are kept. The page names the project folder, not its
  path. It opens in your browser once saved.
- text/md_html: Markdown to safe HTML (md4c's parser), portable and
  unit-tested.
- 309 unit checks; 55 regression tests.

v0.79: visual checks (stage G, item 10; stage G complete).
- When a thread's preview is running, a turn ends with a screenshot of it
  (Microsoft Edge, which comes with Windows, or Chrome, run headless), kept
  in %APPDATA%\c3code\shots and noted in the thread. A chip, "Ask the agent
  to check the screenshot", sends it to the agent as an image to compare
  with what it meant to build and fix what's off. Ctrl+K > Take a screenshot
  of the preview does it any time; Settings > Screenshot the preview after a
  turn turns the automatic one off. With a preview running, the screenshot
  takes the turn's chip instead of the next-steps one.
- Links to pictures (png, jpg...) in a conversation open in your image
  viewer, not the editor.
- 54 regression tests.

v0.78: suggested next steps (stage G, item 9).
- After a turn, a chip says what to do next: "Next: Run the tests (npm test)
  (+1)". It comes from what c3code already knows, with no model call: failing
  CI, open review comments, changes no test ran on in that turn, a risky
  change, a worktree with work to commit, the spec's next item. Click it for
  the list, then pick one (one click if there's only one). It never replaces
  another chip, and skips loops and helpers. Settings > Suggest next steps
  after a turn turns it off.
- Fixed: c3code's read-only git status checks (next steps, risk flags) could
  briefly hold git's index lock while CI watching committed a fix, making the
  commit fail. They now use git's --no-optional-locks.
- 53 regression tests.

v0.77: a thread as a recipe (stage G, item 8).
- Ctrl+K > Save this thread as a recipe: its agent, model, read-only mode and
  worktree, and the messages you sent as numbered steps under {{task}}. It's
  added to recipes.md, which opens in the editor at the new recipe so you
  can make the wording general; it's in Ctrl+K as "Recipe: <name>" at once.
- 52 regression tests.

v0.76: subagents in the sidebar (stage G, item 7).
- When Claude hands part of a turn to a subagent (its Task tool), the
  subagent shows as a row under the thread in the sidebar, "Find the auth
  code . Explore", with its steps counted as they happen, then "done" (or
  "failed"). Click it to replay just that subagent's own steps. The rows go
  when the next turn starts.
- Claude only for now: Codex and the ACP agents don't report subagents in
  their protocols this way.
- The replay's steps now know which subagent they ran in (work/turn_steps).
- 299 unit checks; 51 regression tests.

v0.75: four more agents (stage G, item 6).
- Gemini CLI, Qwen Code, Goose and GitHub Copilot, through ACP: pick them in
  the agent menu like the others (approvals, models, modes, loops, races,
  routing, the server all work the same way). c3code runs  gemini --acp,
  qwen --acp, goose acp  and  copilot --acp. Gemini CLI used to call its flag
  --experimental-acp: c3code asks gemini --help once and uses the one it knows.
- If one isn't installed or signed in, c3code says how to fix it (each
  agent's install command and sign-in step).
- c3code-server knows them too (--gemini, --qwen, --goose and --copilot set
  their paths).
- Inside: every agent after Codex is an ACP agent, and the agent menu, the
  install and sign-in hints come from one table each, so the next agent is a
  row, not edits across the app.
- 50 regression tests.

v0.74: replay a turn; an installer (stage F item 5, and item 11).
- Replay a turn (Ctrl+K > Replay the last turn, or right-click a message >
  Replay this turn): every step the agent took, read, edited, wrote, ran, in
  order, with edits as diffs and commands with their output. Previous /
  Next (or the arrow keys), Play steps through it, Open the file opens the
  step's file in the editor, and Undo this turn puts the files back. The
  steps come from work/turn_steps (portable, unit-tested), for Claude's,
  Codex's and the ACP agents' logs alike.
- An installer, built in: "c3code --install" (or Ctrl+K > Install c3code
  for this user) puts c3code in %LOCALAPPDATA%\Programs\c3code with no
  administrator rights, adds it to your PATH so "c3code ." works in new
  terminals, adds a Start menu shortcut and an entry in Windows' installed
  apps; Uninstall there (or "c3code --uninstall") takes all of it away again.
  Your threads and settings are never touched. Add --quiet for no questions.
- 298 unit checks; 49 regression tests.

v0.73: pull requests and several repositories (stage F, items 3-4).
- Review pull requests (Ctrl+K, or a project's menu): the open ones with
  author, branch, draft and review state; a PR's description, its review
  comments (comments on lines too, with file and line) and its diff. Check
  one out in a worktree thread, ask an agent to review it (read-only:
  findings with file and line), or have an agent address its review
  comments on the PR's branch (each comment a task). Through gh.
- Threads in several repositories: "Add another repository to this thread"
  (Ctrl+K, or a project's menu) attaches up to four other folders, saved
  with the thread and shown in the folder bar ("+1 repo"). Claude gets them
  as --add-dir; the other agents get the list in the first message. Undo
  and the review panel still cover the thread's main folder only.
- Fixed: a thread a feature had named (a race, a pull request) was renamed
  after its first message.
- 47 regression tests.

v0.72: a file editor (stage F, items 1-2).
- Edit files in c3code: click a file link in a conversation (Shift+click, or
  a setting, opens VS Code or the file's app as before), use "Edit file" in
  the review panel, or Ctrl+K > Open a file in the editor. Syntax colours
  from c3code's lexer (kept out of the undo history), Ctrl+S saves with the
  file's own line endings and BOM, and if an agent changes the file while
  it's open, it reloads by itself (or asks, if you have unsaved changes).
- Ask the agent to revise a selection (the editor's button, or Ctrl+Shift+R):
  the file, the lines and the text go to the thread with your instruction;
  the file reloads in the editor when the agent changes it.
- Fixed: keys typed in other c3code windows went to the main window's
  shortcuts first (Ctrl+Shift+R in the editor toggled reasoning).
- 45 regression tests.

v0.71: Linear.
- Connect Linear (Ctrl+K > Connect Linear): your API key is stored sealed
  for your Windows account, never in plain text.
- Work on a Linear issue: a thread with the issue's title, description,
  sub-issues and comments; the issue moves to In Progress, and "Mark ... done"
  moves it to Done with what the last answer said as a comment.
- Import Linear issues to the board (yours, or a team's): each one a card in
  the backlog, skipping issues that already have a thread.
- Copy between GitHub, the spec and Linear, each thing once and linked both
  ways: GitHub issues to Linear, a Linear issue to GitHub, the spec's open
  items to Linear, and a Linear issue's sub-issues into SPEC.md.
- The platform layer gains an HTTPS client (WinHTTP on Windows); work/linear_api
  is Linear's GraphQL API, portable and unit-tested.
- 287 unit checks; 44 regression tests (Linear's against a stand-in server,
  tests/fake_linear.py).

v0.70: remote and polish (stage E; all 20 planned items done).
- Remote access shows its link as a QR code to scan with your phone (with
  Copy link and Turn off). Vendored: Nayuki's QR Code generator (MIT).
- The remote page alerts you when a thread finishes or needs you: the tab
  title flashes and the phone vibrates (where supported); the bell button
  adds a short sound. (Real browser notifications need HTTPS, which the
  page doesn't have.)
- The remote page's Actions button: start the next spec item, work through
  the spec, or run a recipe (it asks for the task) from your phone.
  (c3code-server answers with an empty list for now.)
- Automations (Ctrl+K) is a window now: each automation's schedule, folder,
  agent, next run, last run and what came of it, and a summary of recent
  runs; Run now (or Enter), Edit automations.md, Refresh. Run history is
  kept (the last 10 per automation).
- 273 unit checks; 42 regression tests.

v0.69: context and cost (stage D).
- Project memory: when you start a thread, c3code looks through the
  project's earlier threads (archived too) for related work; if one fits, a
  chip gives the agent what that thread was asked and its last answer (once
  the first turn ends). Ctrl+K > Search this project's past threads does the
  same for any question. Off: settings menu > Suggest related earlier
  threads.
- A spending limit per thread (Ctrl+K): a warning at 80%; at the limit the
  turn stops and nothing more is sent until you raise it.
- MCP servers per project: Ctrl+K > MCP servers for this project creates or
  opens .mcp.json (the format Claude Code uses). Every agent gets them:
  Claude with --mcp-config, Codex as config overrides, Grok / OpenCode /
  Cursor in their session (servers by URL aren't passed yet).
- 273 unit checks; 40 regression tests.

v0.68: threads on a c3code server (stage C complete).
- Ctrl+K > Run a new thread on a c3code server: give the link
  c3code-server printed, a folder on that machine and the agent. The thread
  runs there; this window sends your messages, shows the server's
  conversation (every 2 seconds), follows whether it's working, stops it,
  and answers its approvals (a chip, or Ctrl+K > Allow / Always allow /
  Deny). The thread and the last server link are saved.
- The platform layer can connect out (pl_tcp_connect), and core/http has a
  client (http_request, http_parse_url), unit-tested against a local server.
- A regression test drives a real c3code-server from the desktop app
  (37 in all); 265 unit checks.

v0.67: orchestration (stage C, items 11-14).
- A living spec per project: Ctrl+K > Project spec creates SPEC.md (a goal
  and a checklist of requirements) and opens it. "Work on the next spec
  item" sends the agent the first unticked one (implement, test, tick it
  off); "Work through the spec (loop)" does one per fresh iteration until
  every item is ticked. The changes overview shows "spec 2/3".
- A judge for races: "Ask a judge" (Race window, or Ctrl+K) has a read-only
  reviewer compare every attempt's diff; its pick and reasons go into each
  racer's thread and the pick is starred. The choice stays yours.
- Work that waits for other work: Ctrl+K > "Send this after another
  thread's turn" queues what's in the message box; it goes when that
  thread's turn ends well (and keeps waiting, saying why, if it fails).
  Saved with the thread; the sidebar shows "waits for: ...".
- A preview per thread: set the project's dev command (Ctrl+K; it guesses
  npm run dev / npm start), then "Start the preview": it runs in the
  thread's folder with its own port in PORT (3100, 3101...), so racing
  worktrees don't collide. Open it from the chip, or give the agent the
  address to check its own work.
- The palette can now pick a thread for a command (type to filter, Enter);
  popup menus opened from the palette bring the main window forward first.
- 259 unit checks; 36 regression tests.

v0.66: CI that fixes itself; risk flags; proof of testing (stage B complete).
- Watch CI for this branch (Ctrl+K, or after each push with the project
  menu's "Auto-fix CI after each push"): checks are asked for every minute;
  a failure goes to the agent with its log (up to 3 times), and when its turn
  ends c3code commits and pushes the fix (through the review gate, if the
  project has it). When every check passes: "Merge the pull request".
- Risk flags in the review panel: likely secrets (keys, tokens, passwords
  written into the code, .env files), tests deleted, shrinking or skipped,
  migrations, lockfiles, CI and deploy config, large deletions. Each file
  shows its flag; the diff starts with why. Committing a likely secret asks
  first (No by default).
- Proof of testing: Ctrl+K > Set the test command for this project (it
  guesses npm test, pytest, cargo test...). It runs after each turn that
  changes files; passes are noted, failures come in as errors with the
  output ("Ask the agent to fix this" works on them).
- Fixed: the per-turn change summary missed a turn that changed lines the
  agent had already changed (same +/- counts as before); files now carry a
  fingerprint, and their counts come from the turn's checkpoint.
- 254 unit checks; 32 regression tests.

v0.65: review comments that last; changes across your projects (stage B, items 6-7).
- Review comments are kept with the thread (saved in index.json) and have a
  state: not sent, sent, addressed, resolved. After the agent's turn, a sent
  comment whose line changed or went is marked addressed (the thread says
  so). Commented lines are highlighted in the diff (amber; green once
  addressed), and the list under it shows each one's state. Ctrl+K > Review
  comments (N unresolved): resolve, reopen, resolve every addressed one,
  delete the resolved ones. "Send comments" sends only the ones not sent.
- Changes across your projects (Ctrl+K, or the settings menu): every folder
  with work not committed yet, with its latest thread, branch, files and
  lines changed, open review comments and the last CI result; open the
  thread, review or commit from there. Counted with git in the background.
- Two more regression tests (29 in all).

v0.64: a real terminal.
- The terminal (Ctrl+Shift+`) runs the shell in a Windows pseudo-console
  (ConPTY) and draws it with a terminal emulator (text/vt: cursor movement,
  erasing, scrolling regions, 16 / 256 / 24-bit colour, the alternate screen,
  the title), so full-screen programs (vim, htop, less) and interactive
  shells (wsl, Git Bash) work. Keys go to the program, Esc included;
  Ctrl+Shift+` takes you back to the conversation. Resizing reflows.
  "Send output to the agent" sends the screen's text.
- On by default when Windows has a pseudo-console (Windows 10 1809 or later).
  If it shows nothing within 4 seconds, the terminal switches to the simple
  mode by itself. Settings menu > "Terminal: full-screen programs" turns it
  off.
- Fixed: typed commands ended in \r\n, so a Linux shell inside the
  terminal (after running wsl, say) saw "ls\r" and answered "command not
  found". Commands now end in \n, which cmd.exe accepts too.
- The platform layer gains pseudo-terminals (ConPTY, looked up at run time;
  forkpty on POSIX), tested natively with real programs. 235 unit checks;
  a regression test for the fallback (28 in all).

v0.63: four dialogs leave the core folders (stage A, item 5).
- The task batch's board and dialog (ui/batch_board.c), the triage results
  window (ui/triage_results.c), the project settings dialog
  (ui/project_settings_dialog.c) and the model routing dialog
  (ui/routing_dialog.c) moved out of work/; what they run stays there.
- The core no longer calls them: the batch board redraws on EV_CHANGED, and
  a finished triage loop asks for its results with triage_show(), which the
  window answers (like commit_ask()).
- make layers: 72 known uses of the UI by the core layers down to 51.
- tools/move_funcs.py moves functions, variables and registrations between
  modules, all or nothing, sharing what the two then need from each other.

v0.62: the core layers depend much less on the UI (stage A, item 5).
- make layers: from 146 known uses of the UI by the core layers to 72.
  - The check is more precise: a name the file declares as a variable (many
    are called "out") no longer counts as using the UI function of that
    name; a function passed as a value still counts.
  - Core functions that lived in UI and feature files moved into the core:
    recording and reading a thread's log (core/thread_log.c), sending a
    message (send_text, now in core/session.c), and text, file and encoding
    helpers (core/strings.c, core/storage.c).
  - The commit dialog moved out of git/commit.c into ui/commit_dialog.c;
    core git code asks for it with commit_ask(), which the UI answers.
- New event EV_SENT: the core says a message was sent; the UI keeps the
  message box's history and drops the welcome text on a thread's first.
- A regression test for the message box's history (27 in all).

v0.61: shared decisions in reading agents' messages (stage A, item 3).
- The desktop app now reads the decisions every front end makes the same way
  through the shared protocol cores: ACP permission requests (what's asked,
  its options, whether it's an edit or a command), Codex's requests
  (approvals, with the item they refer to and Codex's reason), and how a
  Claude turn ended (error, turn limit, success). The app's richer rendering
  (live drafts, tool output, usage, models, Cursor's extensions) stays in
  its providers.
- Fixed, found by comparing the two implementations: on the headless server,
  Deny could pick an ACP agent's "reject always" option (forbidding the tool
  for good) when "reject once" was listed second; Deny now always prefers
  "reject once", as the app did. And a Codex request the server doesn't
  handle went unanswered, leaving Codex waiting; it now gets an error reply,
  as in the app.
- The Claude core treats any "success..." result subtype as a success, and
  knows a turn-limit stop (offer Continue, not Retry). 209 unit checks.

v0.60: the agent doctor; loops and batches survive a restart.
- Agent doctor (Ctrl+K > Agent doctor, or the settings menu): for each agent,
  where c3code finds it and its version, then a real handshake through the
  shared protocol cores (Codex's app-server initialize; for Grok, OpenCode
  and Cursor, initialize, sign-in and opening a session, which shows whether
  you're signed in). Claude Code is only located: checking it needs a paid
  turn. Also git, gh (and whether it's signed in) and the data folder.
  Nothing costs tokens. The report is shown and saved as doctor.md.
- Loops and task batches survive closing c3code: running or paused loops
  are saved with the settings and come back paused, saying why ("c3code was
  restarted"); resume one from its chip or the Loops board, or all of them
  with Ctrl+K > Resume the loops the restart paused. A task batch comes back
  held (its queued tasks wait; one that was running is marked stopped) until
  Ctrl+K > Resume the task batch.
- Fixed: a paused loop was never saved, so even one you paused yourself was
  lost when c3code closed.
- The stand-in agents answer --version; the test runner now counts a test
  script that fails to run as a failure (it used to count as a pass).
- thread_by_uid moves into core/thread_ops.c (it lived in a feature): the
  layering baseline goes from 147 to 146.
- Two more regression tests (26 in all).

v0.59: one implementation of each agent protocol (stage 3).
- The desktop app's Claude, Codex and ACP providers now build their
  messages with the shared protocol cores the headless server uses:
  Claude's user messages (with images), interrupts and /compact; Codex's
  initialize, turns (images, model, effort, access program, reasoning
  summaries), interrupts and approval answers; ACP's initialize, sign-in,
  sessions (new / load / resume), prompts (with images), cancel and
  permission answers. Request ids stay in step through the app's counter.
- Fixed in the shared Codex core (it would have affected the server): the
  Codex app-server's JSON-RPC has no "jsonrpc" field, as the app always
  sent it; ACP keeps "jsonrpc": "2.0".
- The protocol cores gain images, Codex turn options and a tracked
  interrupt (202 checks). The app's richer parsing (live drafts, usage,
  models, Cursor's extensions) stays in its providers for now.

v0.58: c3code-server runs every agent (stage 2 complete).
- Grok, OpenCode and Cursor on the headless server, through the Agent Client
  Protocol: session start, load or resume (whichever the agent offers),
  Cursor's sign-in, prompts, cancel, and permission requests answered from
  the page (Allow, Always when the agent offers it, Deny), each mapped to the
  agent's own option. --grok, --opencode and --cursor set the CLIs.
- providers/acp_rpc: the ACP conversation as plain events, portable and
  unit-tested (196 checks). With claude_stream and codex_rpc, every agent's
  protocol now has a portable core.
- make server-test: 24 checks, Claude, Codex, Grok and Cursor.
- Tests no longer paste agent output into the shell or into checks (a reply
  with backquoted commands ran them): replies are saved to files and read.

v0.57: c3code-server runs Codex too (stage 2, part 1).
- Codex threads on the headless server: the app-server conversation
  (handshake, thread start or resume, turns, interrupt), with approvals for
  commands and file changes answered from the page (allow, always, deny).
  New Codex threads run "on-request" in a workspace sandbox. --codex PATH
  sets the CLI.
- providers/codex_rpc: the Codex conversation as plain events, portable and
  unit-tested (176 checks), like providers/claude_stream.
- "+ New" on the page asks which agent (both the server and the app).
- The stand-in agents share one POSIX shim (tests/fake_posix.h): all three
  build natively. make server-test: 20 checks.

v0.56: c3code-server, headless (stage 1: Claude Code).
- c3code without a window, for a Linux box or a server: make server builds
  build/c3code-server, a native program from the portable parts only
  (the POSIX platform layer, core/http, the Claude protocol core, the page).
    c3code-server [--port 8765] [--lan] [--token T] [--data DIR] [--claude PATH]
  It prints a link with the access token; the page is the same as the
  desktop app's remote page. Threads live in folders on that machine, keep
  their Claude session between turns and across restarts (--resume), and
  are saved in DIR (default ~/.c3code-server). New threads accept file edits
  (nobody is there to approve them); Ctrl+C or SIGTERM stops the agents.
- providers/claude_stream: Claude Code's stream-json protocol as plain
  events, portable and unit-tested (162 checks); the server uses it now, the
  desktop app will (stage 3). Codex and ACP come in stage 2.
- The page gains "+ New" (a thread in a folder on the machine running c3code),
  in the desktop app too.
- make server-test: 13 native checks (token, new thread, a turn, a restart,
  resuming the session). The stand-in Claude builds natively too.

v0.55: remote access.
- Follow and answer your agents from a phone or another computer: c3code
  serves a small page (settings menu or Ctrl+K > Remote access) with your
  threads, their conversations, a message box, approval buttons (allow,
  always, deny) and Stop. Off by default; only this computer can connect
  unless "Remote access: allow from my network" is on; every request needs
  the access token in the link (Ctrl+K > "Remote access: new access token"
  revokes old links). No encryption: across the internet, use a private
  network such as Tailscale or WireGuard.
- core/http: HTTP request parsing and responses, portable and unit-tested
  (152 checks). The platform layer gains TCP sockets, a semaphore, secure
  random bytes and the network address.
- A regression test drives the API over a real socket (24 in all); the page
  was also checked in a phone-sized Chromium.

v0.54: automations, the review gate, a terminal.
- Scheduled automations (automations.md in the data folder): a prompt or a
  recipe runs in a project on a schedule (daily 09:00, weekdays 09:00,
  every 2h, every 30m). If there's nothing worth a look, the agent replies
  NOTHING_TO_REPORT and the thread archives itself; otherwise it waits in
  "Needs you". A run missed while c3code was closed happens once at start-up
  (within 12 hours). Ctrl+K > Automations: run one now, or edit them.
- The review gate (a project's menu, or Ctrl+K): before each commit, a
  second agent reviews the diff against AGENTS.md. APPROVE lets it through;
  CHANGES shows the findings: commit anyway, send them to the agent, or
  neither. The core offers a hook (g_commit_gate); the gate is a feature.
- A terminal per thread (Ctrl+Shift+` or Ctrl+K > Terminal): a persistent
  cmd.exe in the thread's folder (cd and variables persist), with command
  history, Clear, Restart, and "Send output to the agent" (the selection or
  the last 80 lines, attached to your next message). Esc goes back to the
  conversation; the shell keeps running. It uses pipes, not a pseudo-console,
  so line programs work and full-screen ones (vim, htop) don't.
- Ctrl+Enter in the commit dialog commits.
- Fixed: the command palette opened from another c3code window now takes the
  keyboard.
- work/automations_core: the schedule logic, portable and unit-tested (139
  checks). Three more regression tests (23 in all).

v0.53: review, CI, races, project notes, c3code <folder>.
- Comment on diff lines: in the review panel, double-click a line and write
  a note; "Send N comments" gives the agent all of them as one round of
  review, quoting each file and line.
- CI checks: "Check CI for this branch" (palette, a project's menu) asks gh
  about the branch's pull request; failing checks get a chip that hands the
  agent their names and the end of the failed logs.
- Race agents on a task: the same task to several agents (Claude and Codex
  by default), each in its own worktree; the Race window compares status,
  files and lines changed, time and cost; pick the winner to commit and
  merge it, and discard the rest in one go.
- Suggested project notes: a quick read-only helper proposes rules for
  AGENTS.md from the last exchange, as a chip; pick one, edit it, keep it.
  On demand from the palette, or after real work (a setting, off by default).
- c3code <folder> (or c3code .) from a terminal: opens that folder's latest
  thread, or a new one; if c3code is running, it takes the folder.
- Chips are extensible (offer_set), helper threads report back through a
  callback, and the notes feature listens for EV_TURN_DONE: features plug in
  without the core naming them (make layers: 147 known uses, down from 148).
- Fixed: the one-line input box's button always said "Use model".
- Five more regression tests (20 in all).

v0.53: review, CI, races, project notes, and opening folders from a terminal.
- Comments on diff lines: in the review panel, double-click a line and write
  a note; "Send N comments" gives them to the agent as one round of review
  (file, line and note each).
- CI checks: "Check CI for this branch" (Ctrl+K or a project's menu) asks gh
  about the branch's pull request; failing checks come with a chip that hands
  the failing logs to the agent.
- Race agents: one task, several agents (Claude and Codex by default), each
  in its own worktree. The Race window shows status, files changed, lines,
  time and cost; Review an entry, or Pick winner (its work is committed and
  merged; the other worktrees can go).
- Suggested project notes: a quick read-only helper proposes rules for
  AGENTS.md from the last exchange; pick one from the chip and edit it before
  it's kept. Ctrl+K "Suggest project notes from this thread", or the setting
  "Suggest project notes after real work" (off by default).
- c3code <folder> (or "c3code ." with c3code on your PATH) opens that
  folder's latest thread, or a new one; a running c3code takes the folder.
- Features can add their own chip above the message box (offer_set).
- Fixed: the one-line input box said "Use model" for every use; it now names
  what it does.
- Five more regression tests (20 in all).

v0.52: modularisation, part 14: separate compilation (no change in behaviour).
- Every module is compiled on its own now (about 90 objects), instead of one
  translation unit. What modules share is declared in app/c3.h (types,
  about 390 shared functions, about 150 shared variables); everything else
  stays static, private to its module. tools/split_units.py did the split.
- make layers: the core layers (core, providers, git, work) must not use the
  UI (ui, features); known exceptions are listed in tools/layers_baseline.txt
  and new ones fail the check.
- No warnings, even compiling each module with -Wshadow; all 15 regression
  tests and 125 unit checks pass.

v0.51: modularisation, part 13 (no change in behaviour).
- The menu registry (ui/menus.h): features add their own items to the
  settings menu, a project's right-click menu and the transcript's
  right-click menu (MENU_ITEM(): name, when it shows, enabled, ticked, what to
  run, with the project or the message under the mouse as context). 16 items
  moved into their features; the menus look exactly as before.

v0.50: modularisation, part 12 (no change in behaviour).
- The command registry (ui/commands.h): features register their own palette
  commands from their own files (CMD(): name, description, shortcut, when to
  show it, what to run), at start-up. 32 commands moved out of the palette
  into the 21 features they belong to; the palette just lists what applies.
  The suggestions in an empty palette are unchanged.

v0.49: modularisation, part 11 (no change in behaviour).
- A thread's title, folder and worktree root are UTF-8 now, like the rest of
  the core. Windows APIs get a short-lived wide copy (WT), and wide input is
  stored with wset / wsetf, cutting only at character boundaries. About 270
  uses were converted, driven by the compiler's type errors.
- Caught on the way: wide printf calls aren't type-checked, so about 20 of
  them (window titles, notifications, tooltips, "open in VS Code" command
  lines, file links) would have printed garbage; they're wrapped. A leftover
  truncation that could cut a long, accented folder path mid-character is gone.
- A regression test for a non-ASCII title in an accented folder (15 in all).

v0.48: modularisation, part 10 (no change in behaviour).
- The live agent session is t->session (core/session.h): the process, turn
  and interrupt state, the session id, relaunch flags, held messages, the
  pending approval or question, and the three protocol states inside it;
  646 uses renamed. Thread itself is now the thread's data, its view and the
  app's features.

v0.47: modularisation, part 9 (no change in behaviour).
- The thread's view (its transcript control, scroll position, span map and
  live draft) is t->view (ui/thread_view.h), apart from the thread's data;
  246 uses renamed.
- Showing threads (tabs, switching) moves from core/thread_ops.c to
  ui/thread_switch.c; deleting a thread announces it (EV_CLOSING) and the UI
  lets go of the transcript.
- The after-turn orchestration moves to core/session.c, and Cursor's question
  UI to ui/cursor_questions.c: the agent protocol code no longer calls the UI.
- A regression test for the prompt sharpener (14 in all).

v0.46: modularisation, part 8.
- The event bus (core/events): providers and the core publish what happened
  (an event recorded, the reply streaming, a thread changed, an approval, a
  thread needing you, a turn done) and the Win32 UI listens. The agent
  protocol modules no longer call the transcript, controls, approval bar or
  notifications (57 calls became events).
- emit_c3 / log_c3 now store an event and announce it; drawing it is the
  transcript's job.
- Codex follows its own streamed message instead of reading the UI's draft.
- One visible change: approvals and questions from Grok, OpenCode and Cursor
  now flash the taskbar button when c3code isn't in front, as Codex's did.
- make test: 125 checks (the event bus has its own).

v0.45: modularisation, part 7 (no change in behaviour).
- Each agent protocol keeps its own state: t->cl (Claude), t->cx (Codex) and
  t->acp (ACP), defined in providers/provider_state.h, instead of loose
  fields in the shared Thread; 181 uses renamed.
- Claude's stream-json handling moves out of core/agent_process.c into its
  own module, providers/claude.c, beside codex.c and acp.c.
- A reset operation in the provider table: each provider clears its own
  state when a session starts.

v0.44: modularisation, part 6 (no change in behaviour).
- The provider table now covers everything the app asks of an agent:
  sending, interrupting, approval answers, compaction and model changes, as
  well as the handshake and reading output. The shared code keeps the common
  bookkeeping; each agent implements only its protocol step.
- Two more regression tests: interrupting a turn (Claude and Codex) and model
  routing in a staged loop (13 in all).

v0.43: modularisation, part 5 (no change in behaviour).
- Every process and background job now runs through the platform layer: the
  background processes panel, every short command (git included), webhooks,
  !command, usage, search and @-mention indexing join the agents and the core
  work. There's no CreateProcess, pipe or job object left outside
  src/platform/, and no background thread posts window messages.
- Phase 4 starts: providers/provider_ops.c, a table of what each agent does
  (its handshake and how it reads output), used instead of testing which
  agent a thread runs.
- A regression test for the background processes panel (11 in all).

v0.42: modularisation, part 4 (no change in behaviour).
- The platform layer now covers long-running processes (pipes, output lines
  to a callback, killing the whole process tree), background threads, running
  work on the main thread from any thread, the clipboard and opening URLs.
- Every agent runs through it, and so does the core's background work (git
  status, checkpoints and undo, change snapshots, commit / push / PR, loop
  checks, project hooks), which no longer reports back through window
  messages.
- make test: 118 checks, including processes, killing a tree, environment,
  exit codes and posting from a thread to the main loop.
- Fixed (POSIX platform): copying a file now keeps its modification time. A
  checkpoint starts from a copy of git's index, and git decides what changed
  from the index's timestamps; with a fresh timestamp, an edit made within the
  same second that kept the file's size could be missed. (On Windows the copy
  always kept the time, so the app's checkpoints weren't affected.)

v0.41: modularisation, part 3 (no change in behaviour).
- The platform layer: platform/platform.h, with a Win32 implementation (the
  app) and a POSIX one (native builds and tests).
- git/git_core: running git, checkpoints and restores, portable on the
  platform layer; the app's Undo / Redo and checkpoints now go through it.
  Its unit tests run against real git on Linux.
- text/lexer (the syntax lexers, out of highlight.c) and work/insights_calc
  (the cost and cache arithmetic) are portable modules too.
- make test: 105 checks, natively, in about a second.

v0.40: modularisation, part 2 (no change in behaviour).
- Six portable modules, compiled on their own with their own headers and no
  windows.h: core/textutil, core/placeholders, work/recipe_parse,
  work/loop_rules, work/triage_parse, work/board_rules. The app calls them for
  its decisions instead of keeping its own copies of that logic.
- make test: unit tests for them (74 checks), built and run natively on Linux.
  make portable-check: fails if a portable module comes to need Windows.
- Two more regression tests (the allow list, ticket triage): 10 in all.

v0.39: modularisation, part 1 (no change in behaviour).
- The source is split into modules by area: src/app, core, providers, git,
  work, features, ui and text (see ARCHITECTURE.md for the map, the target
  architecture and the next phases). It's still built as one translation
  unit, so the compiled code is byte-identical to v0.38.
- tests/regress/: a regression suite that drives the real program under Wine
  against the stand-in agents and checks what it saved (8 tests, all passing).

v0.38: connections and recipes.
- GitHub issues on the board: "Import GitHub issues" (needs the GitHub CLI,
  gh, signed in) adds the repository's open issues to the backlog, skipping
  ones already there. Starting an issue card links its thread to the issue
  and asks the agent to put "Fixes #N" in its commit, so GitHub links the work
  and closes the issue when it's merged. Moving the card to Done offers to
  close the issue with a comment.
- Recipes (Ctrl+K > Recipe: ..., or a project's right-click menu > Run a
  recipe): a whole workflow in one go: agent, model, read-only or not, its own
  worktree, a loop (custom, Ralph, Understand -> Plan -> Execute -> Reflect,
  QA) and a check command, with a prompt where {{task}} is what you type
  (saved-prompt placeholders work too). They live in recipes.md in the data
  folder (Ctrl+K > Edit recipes); three come to start with: Fix failing tests,
  Add a feature properly, Quick question.
- tests/fake_gh.c: a stand-in GitHub CLI for testing the issue flow.

v0.37: better context, better prompts.
- Project context (a project's right-click menu, or Ctrl+K): one AGENTS.md
  that Codex, Grok, OpenCode and Cursor read, with CLAUDE.md importing it
  (@AGENTS.md) so Claude reads the same instructions. A starter template, a
  line count with guidance (short files are followed more reliably), "Have the
  agent draft or tighten it", and "Move CLAUDE.md's content into AGENTS.md"
  when a project kept its instructions where only Claude reads them.
- Remember this for the project: right-click any message (or a selection) to
  add a rule to AGENTS.md under "Notes", so you stop repeating corrections.
- Prompt sharpener (Ctrl+Shift+S): turns the rough request in the message box
  into a brief (the goal, acceptance criteria, likely files as @mentions, and
  open questions only if needed). A hidden, read-only helper session on the
  quick model (Model routing) does it, with any agent; the brief replaces the
  text for you to review. Ctrl+K > Restore my original prompt brings yours back.

v0.36: model routing and cost insight.
- Model routing (settings > Model routing, or Ctrl+K): a quick and a deep
  model per agent, for the work c3code starts itself. Understand, Plan and
  Reflect (and cross-agent reviews) use the deep model, executing plan steps
  and triage the quick one; a running Claude session is resumed with the new
  model between stages. Your own threads keep the model you choose: switching
  models turn by turn would throw away the prompt cache.
- Cost and cache (Ctrl+K > Cost and cache for this thread): every turn's
  input, cached input, cache writes, output and cost (Claude and Codex report
  the cache; Grok, OpenCode and Cursor report cost only), the share read from
  the cache, expensive turns flagged, and advice when the cache is being
  missed or the context is large.
- Coming back to a big conversation after more than five minutes notes that
  the prompt cache has probably expired (and suggests compacting first when
  the context is very large).
- A daily budget per project (Project settings): a heads-up in the thread and
  a notification when the project's agents pass it. Nothing is stopped.

v0.35: flow and focus.
- Approval inbox (Ctrl+Shift+A): every pending approval and question across
  all threads, with what's asked and where. A allow, Y always, D deny, R allow
  and remember the command for the project (other threads waiting on the same
  command in that project are approved too), Enter opens the thread. After
  each answer it moves on to the next thread's request.
- Project settings (a project's right-click menu, or Ctrl+K): for new
  worktrees, files to copy from the main copy (.env ...) and setup commands
  (npm install ...), run before the agent starts; a message sent meanwhile
  waits, and if setup fails it comes back to you instead of going to an agent
  in a broken worktree. After each turn: commands (lint, tests) that stop at
  the first failure; failures show like a failed command, so "Ask the agent to
  fix this" works on them (passes are one quiet line). Before each commit: a
  command that must pass. When a turn ends: a webhook (Slack-style text).
- While you were away: come back after ten minutes or more and a summary shows
  what needs you, what went wrong (failed checks, errors) and what finished,
  with changes and cost. Also in Ctrl+K.

v0.34: the board (Ctrl+Shift+B, or Ctrl+K > Board).
- All the work by stage, in six columns: Backlog (cards you add with "+ Card",
  or tickets sent from triage), Queued (task-batch tasks waiting for a slot),
  Working, Needs you (approvals, questions, paused or stuck loops), Review
  (idle worktree threads with work to merge, and anything you put there) and
  Done (the last week's finished threads). Working and Needs you follow the
  threads live; loops show their kind, iteration and state.
- Moving a card is the workflow: drag a backlog card to Queued or Working to
  start it (in its own worktree in a git project); drag a thread to Review or
  Done to set its stage. Double-click (or Enter) opens a card's thread;
  right-click for Open, Merge the worktree, Push and open a pull request,
  Review changes, Move to Review, Mark done, Archive (backlog cards: Start,
  Edit, Remove).
- Keyboard: arrows move between cards, Ctrl+Left / Right moves the selected
  card a column, Esc closes. The wheel scrolls the column under the mouse.
- A project filter at the top; labels show as a stripe on cards.
- Ticket triage gains "Add to the board's backlog" for the selected tickets.

v0.33: loops, part 2.
- Understand -> Plan -> Execute -> Reflect (Ctrl+K, or the loop dialog):
  Understand writes UNDERSTANDING.md without changing code; Plan writes
  PLAN.md as a checklist and pauses: "Approve the plan and execute" (a chip,
  or Resume on the Loops board) after you've read or edited it; Execute does
  one step per iteration (with the check command, if any); Reflect compares
  the result with the goal and PLAN.md and either finishes or adds the missing
  steps and goes back to Execute (up to three times).
- QA loop: with a test command, it runs the tests first (already green: done),
  then has the agent fix the cause (not the tests) until they pass; a pass in
  an iteration that changed nothing is re-run twice, and reported as flaky if
  it fails again. With acceptance criteria instead, the agent checks each one
  (a PASS / FAIL table with evidence) and fixes the failures.
- Ticket triage: paste tickets (one per line, or blocks separated by blank
  lines or ---), or leave the box empty in a GitHub repository to triage open
  issues (with the GitHub CLI, gh). Read-only, ten tickets per turn; the
  results open in a table, most urgent first (type, priority, area, effort,
  duplicates, next step), with Fix the selected (a task batch, each in its
  own worktree), Label them on GitHub (asks first) and Copy as Markdown.

v0.32: loops, part 1.
- The loop engine (Ctrl+K > Start a loop / Loops, or a project's right-click
  menu): repeats agent turns in one thread until the work is done. Each
  iteration's prompt says which iteration it is and what the last check did,
  and asks the agent to end with LOOP_DONE when the whole task is complete.
  Options: a check command run after every iteration (its result feeds the
  next iteration, and "done" only counts when it passes), at most N
  iterations, stop after N iterations in a row with no file changes ("stuck"),
  a fresh session each iteration, and its own worktree. A failed or
  interrupted turn pauses the loop; approvals wait for you as usual (the allow
  list keeps safe commands flowing). Every iteration has a checkpoint, so each
  can be undone, and iterations that change nothing are noted.
- The Loops board: each loop's state, iteration, time, check status and why it
  stopped; New loop, Pause / Resume (resuming past a limit allows a few more),
  Stop, Open thread (or double-click). You get a notification when a loop
  finishes or needs you.
- Ralph loop: the state lives in PROMPT.md and fix_plan.md in the project
  (created from your goal if they don't exist); every iteration starts a fresh
  session, re-reads PROMPT.md (so you can steer it by editing the file), does
  the most important open item in fix_plan.md, tests, updates the plan and
  commits.

v0.31: ten quick wins.
- F1 (or Ctrl+/): every keyboard shortcut, grouped.
- Ctrl+`: back and forth between your last two threads.
- F11: focus mode, no sidebar or tabs (Ctrl+P / Ctrl+K still work).
- Tooltips: full titles, agents and folders for tabs and sidebar rows,
  project paths, the provider / model / mode buttons, and icon buttons.
- Double-click a tab to rename the thread.
- Labels (right-click a thread > Label: Urgent, Review, Blocked, Idea,
  Waiting): a coloured stripe in the sidebar; the label dots in the filter row
  show one label at a time.
- Long pastes (over 40 lines or 3000 characters) become a "Pasted text (N
  lines)" chip that goes with your message, instead of filling the box.
- Undo send (settings; on by default): for 2.5 seconds after Enter, "Sending...
  Undo" (or Esc) puts the message back. Switching threads sends it at once.
- Find (Ctrl+F) highlights every match, the current one selected.
- Optional sound when a thread finishes or needs you (settings; off).

v0.30:
- Ctrl+J: go to the next thread that needs you (an approval or question), then
  finished threads you haven't read. Quick filters at the top of the sidebar
  (Needs you / Working / Unread, with counts) narrow the list; click again to
  clear.
- Keyboard approvals: Alt+A allow, Alt+Y always, Alt+D deny (Cursor
  questions: Alt+A / Alt+Y pick, Alt+S skips). The keys are shown in the bar.
- Per-project allow list: "Always allow <command> in this project" in the
  approval bar saves it (the command's first two words, e.g. "npm test") and
  approves; later command requests that match are approved automatically for
  any agent, with a note in the transcript. File edits always ask. Review or
  remove entries: right-click the project > Allowed commands.
- Ctrl+Shift+T reopens closed tabs (last first); Ctrl+Shift+N starts a thread
  like the current one (same folder, agent, model, effort, mode).
- Ctrl+R searches everything you've sent in every thread (most recent first);
  pick one to put it in the message box.
- Bookmarks: right-click a message > Bookmark this (a marker appears above
  it); Ctrl+B lists the thread's bookmarks to jump to.
- Saved prompts fill in {{branch}}, {{changes}} (git diff --stat),
  {{clipboard}}, {{last_error}}, {{folder}} and {{date}} when inserted;
  unknown {{names}} are left as written.
- "Ask the agent to fix this": right-click an error, a failed tool result or a
  failed command; it sends the error (and the command and the end of its
  output). While a turn runs, it waits in the message box instead.
- "Resend with": right-click your message to send it again with another model
  (the agent's own list) for that turn only; the thread then goes back to its
  usual model.

v0.29:
- Split view (Ctrl+\, Ctrl+K > Split view / Split view with "..."): two threads
  side by side, each with a header (agent, title, status); click a pane to make
  it the active one (the message box, top bar and status line follow it); x on
  the right pane's header closes the split. "Try with" and "Get a review" open
  their new thread beside the original.
- Context management: when a turn ends with the context 80%+ full, a chip
  offers to deal with it; it's also in Ctrl+K. Codex compacts natively
  (thread/compact/start). Claude uses /compact when its CLI lists it among its
  slash commands. Otherwise (Grok, OpenCode, Cursor, or a Claude without it):
  the agent writes a hand-off summary (goal, decisions, state, files, next
  steps) and a fresh "(continued)" thread starts from it.
- Background processes: "&npm run dev" in the message box (or Ctrl+K > Start a
  background process) runs a long-lived command in the project folder, in a job
  object (Stop ends its whole process tree). The Background processes panel
  shows each process (running time or exit code) and its live output, with
  New, Stop, Restart, Send output to the agent (the last 150 lines go with
  your next message) and Remove. Processes stop when c3code quits.

v0.28:
- Isolated worktrees: "New isolated thread (own worktree)" (a project's
  right-click menu, or Ctrl+K) asks for a short name and runs the thread in
  its own git worktree, <repo>.worktrees\<name>, on a new branch c3/<name>,
  so parallel agents can't overwrite each other or your main working copy.
  The thread is listed under its project with its branch. Right-click it to
  Merge into <the branch it started from> (asks you to commit first if
  needed; conflicts are reported), Push and open a pull request, or Discard
  the worktree (folder and branch deleted, thread archived). After a merge,
  c3code offers to remove the worktree.
- Task batches: "Run a batch of tasks" (a project's menu, or Ctrl+K): one task
  per line, the agent, how many at a time (1-6), and whether each gets its own
  worktree. A board shows every task (queued, working, needs you, done with its
  change summary, failed); double-click one to open its thread; "Stop starting
  new tasks" lets running ones finish. New tasks start as earlier ones finish.

v0.27:
- Projects in the sidebar (settings > Group threads by project, on by
  default): Pinned first, then one group per project folder, most recently
  active first, each showing its git branch, thread count and a dot when a
  thread is working or waiting; inside, threads that need you or are working
  come first. Click a project to collapse it (remembered); hover for "+" (a new
  thread there, with the folder's usual settings); right-click for new threads
  with any agent, Review changes, Commit..., open in VS Code / terminal /
  Explorer, archive its completed threads, collapse the other projects.
  Stashed and Archived stay at the bottom.
- Cross-agent review: "Get a review" on a turn's change summary (or
  right-click your message > Get a review of this turn from) opens a review
  thread with another agent (or a fresh session of the same one), in a
  read-only mode where it has one (Claude plan, Codex read-only, an ACP agent's
  plan / ask mode). It gets the original request and the turn's full diff
  (from its checkpoint to now, new files included). When it's done, "Send
  feedback to ..." passes the review to the original thread to act on.

v0.26: the git workflow, part 1 (needs Git for Windows).
- Turn checkpoints and Undo: before each turn in a git project, c3code saves
  the whole working tree (tracked and untracked, not ignored files) as a
  checkpoint commit made with a temporary index, kept under refs/c3code/; your
  index, branch, history and stash are untouched. "Undo" on a turn's change
  summary (or right-click your message > Undo this turn) puts the files back to
  how they were before it, removing files created since; it checkpoints first,
  so every undo has a "Redo".
- Review panel (click a change summary, the git pill > Review changes, or
  Ctrl+K > Review changes): every changed file with its status and +/- counts,
  the diff of the selected one, and Revert file, Stage / Unstage, Revert all
  (checkpointed first, so it can be redone from the thread) and Refresh.
- Commit... (review panel, git pill, Ctrl+K): a drafted message (the thread's
  subject plus the files being committed), "include all changes" unless you
  staged a selection, then Commit, Commit & push (setting the upstream for a
  new branch), or Commit, push & PR (GitHub CLI if installed, else GitHub's
  compare page for the branch). Git's own errors (no identity, hooks, push
  rejected) are shown in the thread.

v0.25:
- Global hotkey (settings > Global hotkey; default Ctrl+Alt+Space, or
  Ctrl+Alt+C, Ctrl+Shift+Space, Alt+Shift+C, Off): brings c3code to the front
  from anywhere; pressed while it's in front, it hides it again. If another app
  already owns the combination, c3code says so.
- Keep running in the tray when closed (settings): closing the window hides it,
  threads keep working and notifications still arrive. Click the tray icon (or
  use the hotkey) to open it; right-click for Open / New thread / Quit. Quit is
  also in the settings menu and the command palette. The icon comes back if
  Explorer restarts, and removing it on exit can no longer hang the exit.
- Fonts (settings > Fonts): interface font and code font (only installed ones
  are listed, plus Other... for any font), and interface text size (Normal /
  Large / Larger). Applied live to every control and transcript, and saved.

v0.24:
- Command palette (Ctrl+K): search every action and thread by typing. Actions
  that apply right now (new thread with any agent, switch agent, model, mode,
  stop / end session, find, view changes, open in VS Code / terminal /
  Explorer, export, copy as Markdown, fork, pin, archive, close tab, reasoning,
  usage, saved prompts, zoom, notifications, data folder) and every thread,
  most recent first (archived and stashed ones too: opening one restores it).
  Every word must match, in any order; Up/Down, Enter, Esc.
- Tabs: drag a tab to reorder (the order is saved); right-click a tab for
  Close other tabs / Close tabs to the right (threads stay in the sidebar);
  middle-click still closes a tab.
- The message box grows with what you type, up to a third of the window. Drag
  its top edge to set a height you prefer (saved); double-click the edge to go
  back to growing with the text.

v0.23:
- @-mention files: type @ and part of a file name in the message box for a
  list of matching project files (git ls-files, which honours .gitignore, or a
  folder scan that skips node_modules, .git, build output...). Up/Down, then
  Enter or Tab inserts the relative path (quoted if it has spaces). The index is
  built in the background and cached per folder for a minute.
- Retry / Continue: after a turn ends in an error or an interrupt, a "Retry last
  message" chip resends it (images included); after an agent stops at its token
  or step limit, "Continue" asks it to carry on. Sending anything clears it.
- Try with another agent: right-click one of your messages > Try with > Codex /
  Grok / OpenCode / Cursor / Claude opens a new thread next to this one, in the
  same folder, and sends the same message there.
- Per-turn change summary: after a turn in a git project, a line under it says
  what the turn changed ("3 files changed, +11 -0  app.js, README.md, ..."),
  measured from git snapshots taken when the turn began and ended (against the
  same starting commit). Click it for View changes.
- Shortcuts: Ctrl+M model menu, Ctrl+Shift+M mode menu, Ctrl+1..8 go to that
  tab, Ctrl+9 to the last tab.

v0.22: Cursor CLI provider (ACP, `agent acp`).
- Launch: a `cursor-agent` executable on PATH if there is one; otherwise the
  newest installed version's bundled Node run directly
  (%LOCALAPPDATA%\cursor-agent\versions\<version>\node.exe index.js acp),
  which avoids the PowerShell 5.1 launcher; otherwise Cursor's .cmd shims.
- Sign-in: c3code sends ACP `authenticate` with `cursor_login` when Cursor
  offers it (this uses your `agent login`); errors point to `agent login`.
- Modes agent / plan / ask, streaming, tools, permissions, resume and cancel
  work as for the other ACP agents.
- Cursor's blocking extensions are answered in the approval bar, non-modally:
  cursor/ask_question (one button per option for two-option questions, or
  "Choose..." for a list, with checkboxes when several can be picked; several
  questions are asked in turn and answered together) and cursor/create_plan
  (the plan goes into the transcript; Approve / Reject). Esc answers a pending
  question or plan "cancelled", as for permissions.
- Notifications: cursor/update_todos (a checklist at the end of the turn),
  cursor/task (a "Sub-agent finished" line), cursor/generate_image (an Image
  line with its path).
- Install: in PowerShell, irm 'https://cursor.com/install?win32=true' | iex ,
  then  agent login .

v0.21: grouped model menus for Grok and OpenCode.
- Models are grouped into submenus by provider, from their provider/model ids
  (Groq, OpenRouter, Ollama, OpenCode Zen, ...), each with its model count.
  Big groups split again by vendor (OpenRouter > Anthropic > claude-sonnet-4.5),
  names drop the parts the submenus already show, and the ticks follow the
  current model through every level. Short single-provider lists stay flat.
- "Search models..." (lists over 12 models): type part of a name or id; every
  word must match, in any order.
- The catalogue now holds up to 800 models per agent (was 40).
- Using Ollama, Groq or OpenRouter: add them to OpenCode (/connect for Groq and
  OpenRouter; an "ollama" provider with baseURL http://localhost:11434/v1 in
  opencode.json), and they appear in its model menu here.

v0.20:
- Smooth streaming (all agents): each update now scrolls while drawing is off
  and repaints once without erasing (it used to flash the background and show
  the old scroll position for a frame). Finished paragraphs of a streaming
  reply are drawn once and frozen; only the paragraph being written is redrawn,
  and half-written table rows and code fences are held back until complete.
  Chunked drawing lays out exactly like drawing the whole reply, so the final
  message replaces the draft without moving anything.
- Top bar: controls are repainted completely when moved or resized. On
  Windows, buttons first drawn at a small size during startup kept a stale
  image of that at their left edge (slivers, extra chevrons, cut-off labels).
- Status line: the context meter no longer overlaps the shortcut hint.

v0.19: Grok Build and OpenCode providers, through ACP (the Agent Client
Protocol, JSON-RPC 2.0 over stdio, protocol version 1).
- Grok runs `grok --no-auto-update agent stdio`; OpenCode runs `opencode acp`.
  Both are found on PATH (npm .cmd shims included) or in their installers' bin
  folders (~/.grok/bin, ~/.opencode/bin). Sign in once in a terminal first
  (`grok`, or `opencode auth login`).
- Replies and reasoning stream live; tool calls show with their commands and
  diffs; plans show as a checklist at the end of the turn; usage_update feeds
  the context meter and cost.
- Permission requests use the approval bar (Allow / Always allow / Deny map to
  the agent's allow_once / allow_always / reject options).
- Models, reasoning levels and modes come from the agent's own configOptions
  and session modes, and can be changed at any time (session/set_config_option,
  session/set_mode). The catalogue is saved, so the menus work before a session
  starts.
- Sessions reopen after a restart with session/load (the agent's history replay
  is hidden, since the transcript already shows it) or session/resume; agents
  that support neither continue in a new session.
- Esc sends session/cancel; pending permission requests are answered
  "cancelled" as the spec requires.
- Images are sent when the agent says it accepts them. Fork is unavailable for
  these agents (ACP v1 has no fork).

v0.18:
- Timestamps: every saved event records its time; message headers show it
  ("You  14:32", "Mon 14:32", "12 Oct 14:32"). Exports include full dates.
- Usage overview (settings menu > Usage, or click the usage figures in the
  status line): cost and tokens for today, the last 7 days and all time per
  provider, a 14-day chart, and the top threads. Codex turns now record how many
  tokens they used. Turns from before timestamps only count in "All time".
- Bulk tidy-up: Ctrl+click / Shift+click threads in the sidebar to select them,
  then right-click to archive, stash, pin/unpin or delete them together.
  Right-click the Completed header to archive all completed threads, or those
  untouched for 7 or 30 days (pinned threads are kept).

v0.17:
- Recent folders: "Browse..." lists your last 10 project folders. Each folder
  remembers the provider, model, effort, mode and Daybreak setting you last sent
  a message with, and new threads in that folder start with them.
- !command: type "!npm test" to run a command in the project folder (cmd.exe,
  in the background, 5 minute limit). The command and output appear in the
  transcript, and the output is attached to your next message as a chip
  ("Output of npm test", x to drop it) so the agent sees it. "!!" sends a
  literal "!".
- Search inside conversations: with 3+ characters, the sidebar filter also
  searches every thread's messages in the background; matches show a snippet
  and hit count, and clicking one opens it with the find bar on the hit.
- Code blocks are solid panels: blank lines and padding no longer show as gaps.

v0.16:
- Drafts survive restarts and crashes (saved 2 s after you stop typing), and
  each thread reopens scrolled to the message you were reading.
- "New output" button: when output arrives while you're scrolled up, your
  reading position stays put and a button appears to jump to the latest.
  Alt+Up / Alt+Down jump between your messages.
- Open project in VS Code, a terminal (Windows Terminal, else PowerShell) or
  Explorer, or copy its path: the button at the right of the folder box, or the
  thread's right-click menu.
- Taskbar: a moving progress bar while any thread is working, a full yellow bar
  when one needs approval, and a badge with the number of unread finished
  threads.

v0.15: live streaming. Replies appear as they're written, with Markdown
rendered as they go (an unfinished code block already shows as a code block).
Claude Code is launched with --include-partial-messages; Codex streams
item/agentMessage/delta. The draft is redrawn ~20 times a second at the end of
the transcript and replaced by the complete message when it arrives, so the
saved log is unchanged. If a turn is interrupted mid-sentence, the text written
so far is kept as the reply. Events that arrive mid-stream (tool calls,
reasoning) are drawn in place and the draft continues below them.

v0.14:
- Context meter: "Context 42%" with a bar in the status line (amber from 75%,
  red from 90%). Claude: the latest message's usage against modelUsage
  contextWindow; Codex: last request tokens against modelContextWindow.
- Saved prompts: type / in the message box for a filtered list (Up/Down, Enter
  or Tab to insert, Esc to dismiss). They live in %APPDATA%\c3code\prompts.md as
  "## name" sections; "Edit saved prompts" opens the file. Starts with /review,
  /tests, /explain, /commit and /plan.
- Git status: the folder box shows the branch and number of changed files,
  refreshed in the background (on switching threads, after each turn, and when
  you come back to the window). Click it for View changes (status + a
  highlighted diff per file), Copy branch name, Refresh.
- Pinned threads: right-click, Pin to top. Pinned threads are listed first.

v0.13:
- Paste images: Ctrl+V with an image on the clipboard attaches it (saved as PNG
  in %APPDATA%\c3code\attachments, long side capped at 2000 px). Dropping image
  files, or pasting files copied in Explorer, attaches images too. Attachments
  show as chips above the composer (click to open, x to remove), up to 6 per
  message; Claude gets them as base64 image blocks, Codex as localImage paths.
  Queued messages keep their images.
- Clickable file paths: inline code naming an existing file in the project
  (`src/app.js`, `src/app.js:42`) and file paths on tool lines are links; click
  to open in VS Code at that line if installed, otherwise the default program.
- Fork a thread (right-click): a copy with the full history that continues as
  a separate conversation (Claude: --resume --fork-session; Codex: thread/fork).
- Right-click the transcript: Copy, Copy code (on a code block), Copy message,
  Copy reply, Copy turn as Markdown, Copy thread as Markdown, Select all.
- The window reopens where you left it (size, position, maximized), and the
  sidebar can be resized by dragging its edge (double-click the edge to reset).

v0.12.1: zoom no longer snaps back after you stop scrolling (the re-flow after a
zoom replaced the transcript's text, which resets a RichEdit's zoom on Windows;
the zoom is now re-applied before re-rendering).

v0.12: ten quality-of-life features.
- Queue: Enter while a turn is running queues the message; queued messages send
  in order when the turn ends. Interrupting pauses the queue: Enter in an empty
  composer sends it, Esc discards it, a new message joins the end and resumes it.
- Prompt history: Up / Down in an empty composer recall this thread's messages.
- Find in transcript: Ctrl+F (Enter / F3 next, Shift+Enter previous, Esc closes).
- Desktop notifications when a thread finishes or needs approval while c3code
  isn't the active window; click to open the thread.
- Usage: running cost (Claude, summed per-turn estimates) and tokens per thread,
  in the status line and sidebar.
- Drag and drop files or folders onto the window: paths go into the composer
  (relative to the project folder where possible, quoted if they have spaces).
- Export a thread as Markdown (right-click a thread).
- Sidebar filter (Ctrl+P): filter threads by title or folder; Enter opens the
  first match, Esc clears.
- Zoom: Ctrl + mouse wheel, Ctrl+= / Ctrl+-, Ctrl+0; remembered.
- Reasoning: Codex reasoning summaries and Claude thinking, shown dim under the
  reply; Ctrl+Shift+R toggles them (they are always saved, only display changes).
Settings (reasoning, notifications, zoom, data folder) open from the "c3code"
title at the top of the sidebar.

v0.11: Daybreak. For Codex accounts with Daybreak, the model menu gets a
Security section with a Daybreak Blue toggle (and Daybreak Red, if your account
offers it). It matches Codex's own toggle: the choice is saved on the thread
(`daybreakEnabled`) and sent with every turn (`cyberAccessProgram`); OpenAI
still decides on each turn whether your account and the model qualify. Hidden
models, such as the dedicated Daybreak models, are listed under More models, and
models that support Daybreak are labelled. c3code now opts into Codex's
experimental API, which these fields need.

v0.10: model and effort per thread. The model button in the top bar (next to
the provider) picks the model and how hard it thinks.
- Claude: Default / Opus / Opus 1M / Sonnet / Sonnet 1M / Haiku or any custom
  model id, and effort Default / Low / Medium / High / Extra high / Max, plus
  Ultra Code (xhigh with orchestrated workflows). These are Claude Code launch
  flags (`--model`, `--effort`), so a change mid-thread relaunches the process
  between turns and resumes the same session.
- Codex: the model list comes from Codex itself (`model/list`, cached in
  index.json), with each model's own supported effort levels. Changes apply on
  the next turn (`turn/start` model/effort overrides), with no restart.
New threads inherit the current thread's model and effort.

v0.9: finding agents. Before starting an agent, c3code re-reads PATH from the
registry, so an agent installed while c3code is open is found without a restart.
It also checks the official installers' folders directly:
`%LOCALAPPDATA%\Programs\OpenAI\Codex\bin` (or `CODEX_INSTALL_DIR`) for Codex and
`%USERPROFILE%\.local\bin` for Claude Code.

v0.8: Codex startup fixes. c3code now finds Codex's native `codex.exe` inside an
npm install and runs it directly instead of going through the Node.js wrapper
(faster start, cleaner stop). When an agent fails to start, the transcript shows
the actual error line instead of the end of a stack trace, plus a fix for known
causes (missing npm platform package, not logged in) and the path to the full
output.

v0.7: interrupting a turn. While a thread is working, the Send button becomes
Stop, Esc in the composer does the same, and the thread's right-click menu has
"Interrupt turn" next to "End session". Interrupting stops the current turn but
keeps the session and process alive, so your next message continues
immediately. Claude threads use Claude Code's stream-json interrupt control
request; Codex threads use `turn/interrupt` (this also cancels a pending
approval). If the agent doesn't acknowledge the interrupt within 8 seconds,
c3code falls back to ending the session, and your next message resumes it. The
top-bar button is now "End session" and always means the heavier option.

v0.6:
- Background threads no longer pop over the one you're in. (Root cause: sending
  `WM_SETREDRAW(TRUE)` to a hidden window makes it visible; it's now only sent to
  the visible transcript.) Clicking the tab you're already on no longer resets
  your draft, background output never moves focus, and the sidebar keeps a
  stable order (newest first) instead of reshuffling as threads update. When a
  background thread finishes or needs approval, the status line shows a short
  notice you can click to jump there.
- Codex support via `codex app-server` (JSON-RPC over stdio). Pick Claude or
  Codex per thread with the provider button before the first message. Codex
  modes: ask (approve each command/edit), auto (sandboxed to the folder),
  read-only, full-access. Approval requests appear in a bar above the composer
  with Allow / Always allow / Deny; a background thread waiting for approval
  shows a yellow dot and "approve" in the sidebar instead of switching to it.
  Codex threads resume with `thread/resume` after restarting the app, and Stop
  on a busy Codex thread interrupts the turn (`turn/interrupt`) but keeps the
  session. Codex's stderr goes to `<thread>.jsonl.stderr` and its tail is shown
  if it exits with an error (e.g. not logged in).
- Code blocks are sized by measuring how RichEdit actually lays out the code
  font, so they fill the transcript width exactly.
- Set `C3CODE_MONO_FONT` to use a different code font.

v0.4: multiple threads running at once. Each thread has its own `claude`
process, transcript, draft, folder and permission mode. A sidebar groups
threads as Active (working), Idle (session open, or not started yet),
Completed (session ended; send a message to resume it with `--resume`),
Stashed and Archived. Open threads also appear as tabs. Right-click a thread
or tab for rename, stash, archive, stop, open folder and delete; double-click
to rename. Shortcuts: Ctrl+N new thread, Ctrl+W close tab, Ctrl+Tab /
Ctrl+Shift+Tab (or Ctrl+PgUp/PgDn) to switch. Closing a tab doesn't stop its
thread. When a thread finishes in the background it's marked unread, and the
taskbar button flashes if the window isn't focused.

Threads persist in `%APPDATA%\c3code`: `index.json` plus one `.jsonl` event
log per thread. Transcripts are rebuilt from the log when shown and when the
window width changes, so code blocks and tables always fit the window.

Dark theme throughout (title bar, owner-drawn buttons, dark scrollbars and
menus on Windows 10 1903+) and a RichEdit transcript.

v0.3: Markdown is parsed with md4c (CommonMark + GitHub tables, task lists,
strikethrough, autolinks). Tables are laid out with measured tab stops and fall
back to "Header: value" cards when too wide. Code blocks are syntax highlighted
by `src/highlight.c`, a small table-driven lexer covering C/C++, C#, Java/Kotlin,
JS/TS, Python, Rust, Go, JSON, shell, PowerShell, batch, SQL, CSS, YAML/TOML,
Lua, Ruby, PHP, Swift, Makefile/Dockerfile, HTML/XML and diffs. Edit/Write tool
calls show a diff preview, and tool results are summarised (Read shows a line
count instead of the first numbered line).

Source layout: `src/main.c` (window, threads, sidebar, tabs, processes, protocol), `src/markdown.c`,
`src/highlight.c`, shared declarations in `src/ui.h`.

## Requirements

Claude Code must be installed and signed in (`claude auth login`), and
`claude` must be on your PATH. Both the native installer (`claude.exe`) and the
npm install (`claude.cmd`, launched through `cmd.exe`) are supported. Claude
Code on Windows also needs Git for Windows installed.

## Using it

1. Run `c3code.exe`.
2. Set the project folder (defaults to the directory you launched it from).
3. Pick a permission mode, then type a message and press Enter, which starts
   Claude automatically.

Enter sends, Shift+Enter adds a newline. Stop ends the session; the next
message resumes it.

### Permission modes

Headless mode has no way to answer approval prompts yet, so any tool call that
needs approval is denied in `default` mode. `acceptEdits` lets Claude edit
files, `plan` is read-only planning, and `bypassPermissions` allows everything,
including arbitrary shell commands, so only use it in a folder you trust.

## Testing without real agents

`tests/fake_codex.c`, `tests/fake_claude.c`, `tests/fake_acp.c` and `tests/fake_git.c` are scripted stand-ins: build them
as `codex.exe` / `claude.exe` and put them next to `c3code.exe` (it searches its own
folder first). The fake Codex walks through a command approval, a file-change
approval and a Markdown reply, and logs everything it receives to
`fake_codex_log.txt`; the fake Claude streams slowly, for testing background
threads and interrupts (`FAKE_STEPS=30` makes turns longer,
`FAKE_IGNORE_INTERRUPT=1` tests the end-session fallback).

    x86_64-w64-mingw32-gcc -O2 -o build/codex.exe tests/fake_codex.c
    x86_64-w64-mingw32-gcc -O2 -o build/claude.exe tests/fake_claude.c

## Building

Cross-compiling from Linux (Debian/Ubuntu):

    sudo apt install gcc-mingw-w64-x86-64
    make

On Windows with MSYS2 (UCRT64 shell): `pacman -S mingw-w64-ucrt-x86_64-gcc make`,
then `make CROSS=`.

Output is `build/c3code.exe`, statically linked, importing only system DLLs.

## How it works

`src/main.c` spawns:

    claude -p --input-format stream-json --output-format stream-json --verbose --permission-mode <mode>

with stdin/stdout on anonymous pipes (stderr is merged into stdout). The
process stays alive across turns. Each prompt is written as one JSON line:

    {"type":"user","message":{"role":"user","content":"..."},"parent_tool_use_id":null,"session_id":"..."}

A reader thread splits stdout into lines and posts each to the UI thread with
`PostMessage(WM_APP_LINE)`. The UI thread parses it with cJSON and renders
`system/init` (model and session in the status bar), `assistant` (text and
tool calls), `user` (tool results, one line each), and `result` (time and cost,
end of turn). Lines that aren't JSON are shown raw, which surfaces errors.

The child runs in a Job object with KILL_ON_JOB_CLOSE, so closing the window
also kills `cmd.exe`, `claude`, and anything Claude launched.

## Next steps

- Interactive tool approvals (`--permission-prompt-tool` via an MCP server, or
  the Agent SDK control protocol) to replace the permission-mode dropdown.
- Live token streaming with `--include-partial-messages`.
- Multiple threads with a git worktree per thread.

The icon is generated by `art/make_icon.py` (Pillow), which writes `src/app.ico`
(16-256 px, with simplified artwork at 16-24 px) and preview PNGs.

Vendored: cJSON (MIT, Dave Gamble and contributors) and md4c (MIT, Martin Mitáš).
