# The changes across projects (roadmap 125: git's --shortstat read by git/git_core): "Changes across your projects"
# lists each folder with work not committed yet, by its latest thread: the branch, how many files (one not tracked yet)
# and lines added and removed, the spec's progress; a folder with everything committed isn't listed.
rm -rf "$W/ovp" "$W/ovq"; mkdir -p "$W/ovp" "$W/ovq"
(cd "$W/ovp" && git init -q -b main && printf 'a\nb\n' > app.js && printf '# Spec\n\n- [x] One\n- [ ] Two\n' > SPEC.md && git add . && git -c user.email=t@t -c user.name=t commit -qm one && printf 'a\nB\nc\n' > app.js && echo new > new.txt)
(cd "$W/ovq" && git init -q -b main && echo x > x.txt && git add . && git -c user.email=t@t -c user.name=t commit -qm one)
fresh <<J
{"current":"a1","tabs":["a1","b1"],"threads":[
 {"uid":"a1","title":"Tidy app","folder":"C:\\\\ovp","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"b1","title":"All done","folder":"C:\\\\ovq","mode":0,"provider":0,"session":"","model":"","created":$(( $(now) - 60 )),"updated":$(( $(now) - 60 ))}]}
J
rm -f "$W"/proj/acc_ov*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch
sleep 3
palette "Changes across your projects"; sleep 8
probe 'C:\proj\acc_ov1.json'
shot t162_changes_overview
key Escape; sleep 1
finish
A='exec("def O(): return json.loads(read(W + \"/proj/acc_ov1.json\")).get(\"C3Overview/list\", {}).get(\"items\", [])", globals())'
check "a folder with work not committed: its thread, the branch, files (one not tracked yet), lines, the spec" "$A"' or any(i["name"] == "Tidy app" and "branch main; 2 files, 2 added, 1 removed" in i["desc"] and "spec 1 of 2" in i["desc"] for i in O())'
check "a folder with everything committed: not listed" "$A"' or len(O()) == 1'
