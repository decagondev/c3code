# The agent doctor: every agent found, Codex's app-server answers, the ACP agents open a session (Cursor signs in first).
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
rm -f "$APP/doctor.md"
launch
palette "agent doctor"
for i in $(seq 1 200); do [ -f "$APP/doctor.md" ] && break; sleep 1; done; echo "  (doctor took about ${i}s)"
sleep 1
finish
check "a report was written" 'os.path.exists(APP + "/doctor.md")'
check "every agent was found, with its version" 'read(APP + "/doctor.md").count("- Found:") == 9 and read(APP + "/doctor.md").count("fake-") == 9'
check "Codex's app-server answers" '"the app-server answers" in read(APP + "/doctor.md")'
check "the ACP agents are ready (Cursor signed in)" 'read(APP + "/doctor.md").count("you\x27re signed in") == 7'
check "git and the data folder" '"- git: git version" in read(APP + "/doctor.md") and "(writable)" in read(APP + "/doctor.md")'
