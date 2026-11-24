# First steps: a new thread knows what kind of project it's in and offers safe starter tasks; F1 shows what can be done.
mkdir -p "$W/obproj"
printf '{"name":"demo"}\n' > "$W/obproj/package.json"
fresh <<J
{"current":"o1","tabs":["o1"],"threads":[{"uid":"o1","title":"O","folder":"C:\\\\obproj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
sleep 2
palette "suggested explain"; sleep 1.5   # the first suggested task, into the message box
key Return; sleep 6
key F1; sleep 2   # last: closing that window doesn't hand the keyboard back cleanly under Wine
help=$(xdotool search --name "Keyboard" 2>/dev/null | head -1)
finish
check "F1 opened the help" "'$help' != ''"
check "a starter task for this kind of project, sent as the first message" 'any(e.get("c3")=="user" and e.get("text","").startswith("Explain how this Node.js project is organised") for e in log("o1"))'
