# Screen readers, the terminal (ui/uia_text.c, ui/uia_vt.c; roadmap 34). From another process, as Narrator does
# (tests/uia_probe.c): the terminal's grid is a UI Automation element, a document named Terminal. Its text pattern, read
# in-process over the same code and a screen of its own (tests/uia_text_test.c), since Wine's UI Automation client doesn't
# give the text pattern across processes (E_NOTIMPL; roadmap 35 reads it on Windows): the whole text, what's on screen;
# from the caret its line, the line before, by word and character; where a line is; finding text; every line in turn.
# (The grid shows a file, as a program wrote it: Wine's pseudo-console sends nothing, t28.)
printf 'Microsoft Windows [Version 10.0]\r\n\r\nC:\\proj>git status\r\nOn branch main\r\nnothing to commit, working tree clean\r\nC:\\proj>' > "$W/proj/screen.txt"
fresh <<J
{"current":"t1","tabs":["t1"],"settings":{"terminal_pty":true},"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/uia.json" "$W/proj/uiat.json"
launch C3_TEST_TERM_SCREEN='C:\proj\screen.txt'
key ctrl+shift+grave; sleep 3
(cd "$W/proj" && wine 'C:\c3\uia_probe.exe' 'C:\proj\uia.json' </dev/null >/dev/null 2>&1); sleep 0.3
(cd "$W/proj" && wine 'C:\c3\uia_text_test.exe' 'C:\proj\screen.txt' 'C:\proj\uiat.json' </dev/null >/dev/null 2>&1); sleep 0.3
shot t93_terminal_reader
finish
U='exec("u = json.loads(read(W + \"/proj/uia.json\")); t = json.loads(read(W + \"/proj/uiat.json\"))", globals())'
check "from another process: the terminal's grid, a UI Automation document named Terminal" "$U"' or (u["found"] and u["element"] == "00000000" and u["name"] == "Terminal" and u["control_type"] == 50030)'
check "its text pattern: there, a document named Terminal" "$U"' or (t["window"] and t["text_pattern"] and t["name"] == "Terminal" and t["control_type"] == 50030)'
check "its text: every line, as the program wrote it" "$U"' or t["document"] == "Microsoft Windows [Version 10.0]\n\nC:\\proj>git status\nOn branch main\nnothing to commit, working tree clean\nC:\\proj>"'
check "the caret: on the prompt's line; the line before it, by word, the character before" "$U"' or (t["caret"] == "" and t["caret_line"] == "C:\\proj>" and t["line_before"] == "nothing to commit, working tree clean\n" and t["its_first_word"] == "nothing " and t["its_second_word"] == "to " and t["char_before_caret"] == ">" and t["ends_at_caret"])'
check "what's on screen, where the caret's line is, finding text, every line in turn; gone with its window" "$U"' or (t["visible"] == t["document"] and t["line_rects"] == [100, 180, 64, 16] and t["found"] == "working tree" and t["lines_walked"] == 6 and t["after_destroy"] == "80040201")'
