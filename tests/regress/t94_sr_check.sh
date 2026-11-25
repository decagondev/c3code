# Screen readers, on Windows (roadmap 35): the check that runs on a Windows machine (tests/sr_check.c), run here end to
# end so it keeps working. From a folder of its own it starts c3code with a data folder of its own (C3CODE_DATA_DIR:
# c3code's usual data folder isn't touched), opens the terminal by its keys, runs the probes, closes c3code, and ends
# anything of that folder's still running. (Its results from Windows: tests/windows/.)
fresh <<J
{"current":"x1","tabs":["x1"],"threads":[{"uid":"x1","title":"Mine","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
K="$W/srcheck"; rm -rf "$K"; mkdir -p "$K"
cp "$BIN/c3code.exe" "$BIN/acc_probe.exe" "$BIN/uia_probe.exe" "$BIN/sr_check.exe" "$K/"
printf 'Microsoft Windows [Version 10.0]\r\n\r\nC:\\proj>git status\r\nOn branch main\r\nnothing to commit, working tree clean\r\nC:\\proj>' > "$K/screen.txt"
before=$(md5sum "$APP/index.json" | cut -d' ' -f1)
Xvfb "$DISPLAY" -screen 0 1700x950x24 >/dev/null 2>&1 & XPID=$!; sleep 1
(cd "$K" && timeout 150 wine 'C:\srcheck\sr_check.exe' </dev/null >/dev/null 2>&1)
kill $XPID 2>/dev/null; wineserver -k 2>/dev/null; sleep 1
after=$(md5sum "$APP/index.json" | cut -d' ' -f1)
R='exec("K = W + \"/srcheck\"; r = lambda n: json.loads(read(K + \"/results/\" + n))", globals())'
check "it finished: c3code closed by itself, nothing of its folder's left running" '(lambda d: d.startswith("finished\n") and "c3code: closed, exit code 0" in d and "left running from before: 0; after: 0" in d)(read(W + "/srcheck/results/done.txt"))'
check "c3code ran on its own data folder (the check's threads in it); the usual one untouched" "$R"' or ("Screen reader check" in read(K + "/data/index.json") and "'"$before"'" == "'"$after"'")'
check "the probes read it: the thread list, the conversation named; the terminal, a document" "$R"' or (r("acc.json")["sidebar"]["name"] == "Threads" and r("acc.json")["conversation"]["name"] == "Conversation" and r("uia_term.json")["name"] == "Terminal" and r("uia_term.json")["control_type"] == 50030)'
