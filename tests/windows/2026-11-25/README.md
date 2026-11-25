# The screen reader check on Windows (roadmap 35), 25 November 2026

`tests/sr_check.c` run on Windows 11 (build 26300) against v1.54's c3code.exe, beside the machine owner's own c3code
(its own data folder, `C3CODE_DATA_DIR`; nothing of theirs read or changed). What a screen reader is given:

- `uia_term.json`: the terminal through UI Automation's text pattern, from another process: the document, what's on
  screen, the caret's line, the line before, by word, a line's rectangle. (Wine's client can't read this: E_NOTIMPL.)
- `uia_tree.json`: the main window as UI Automation's control view has it (what Narrator walks): the thread list as tree
  items (the current one selected), the tabs as tab items, every control named, the conversation a document named
  "Conversation".
- `acc.json`: the same through Active Accessibility (acc_probe).
- `done.txt`: c3code closed by itself; nothing of the check's left running.

Found on Windows and fixed before the release: through UI Automation the conversation was "RichEdit Control" (a rich
edit answers UI Automation with its own provider, which ignored the Active Accessibility name). It's named now by
EM_SETUIANAME (sent again when UI Automation first asks) and by an annotation of UI Automation's Name property.
