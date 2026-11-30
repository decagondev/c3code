# A rewind's files without git (roadmap 71a): where c3code took no checkpoint, Claude Code's own (file checkpointing,
# on for its sessions) puts back the files it changed. It's asked first, as a dry run, which would go back; the question
# says so; once you say yes it puts them back, and the new thread says which. (Each turn's end asks too, for its
# changes, roadmap 76: c3-rwf-chg, not counted here.)
R="$W/rwf"; rm -rf "$R"; mkdir -p "$R"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[
 {"uid":"r1","title":"No git here","folder":"C:\\\\rwf","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch FAKE_STEPS=1   # (a short first turn: the next message is a turn of its own, not taken into this one)
sleep 3
composer "first question"; sleep 6
composer "touch a file"; sleep 5
palette "rewind to before the last turn"; sleep 4
shot t129_rewind_files_question
key Return; sleep 5          # Yes
shot t129_rewind_files_done
finish
T='exec("def N(): return [t for t in j[\"threads\"] if t[\"title\"].startswith(\"Rewound:\")]\ndef I(t): return [e.get(\"text\",\"\") for e in log(t[\"uid\"]) if e.get(\"c3\") == \"info\"]", globals())'
check "Claude Code's sessions keep their own checkpoints of the files" '"CLAUDE_CODE_ENABLE_SDK_FILE_CHECKPOINTING=1" in read("'"$R"'/fake_env.txt")'
check "asked first, as a dry run, then for real, for the turn's own message" '[("\"dry_run\":true" in l) for l in read("'"$R"'/fake_claude_rewind.txt").splitlines() if l.strip() and "c3-rwf-chg" not in l] == [True, False] and all("\"subtype\":\"rewind_files\",\"user_message_id\":\"" in l for l in read("'"$R"'/fake_claude_rewind.txt").splitlines() if l.strip() and "c3-rwf-chg" not in l)'
check "the file it made in that turn is gone again" 'not os.path.exists("'"$R"'/touched.txt")'
check "the new thread says the files are going back, then which went back" "$T"' or (N() and any("Claude Code is putting back the files it changed." in x for x in I(N()[0])) and any(x.startswith("Claude Code put back 1 file") and "touched.txt" in x for x in I(N()[0])))'
