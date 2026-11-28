# A background task's output (roadmap 60a): while one of Claude Code's background tasks runs, "Show the output of Run
# the full test suite" opens a window with the end of what it wrote (get_task_output), and asks again every few
# seconds: what it wrote since shows up.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_o*.json "$W/proj/input_o.txt"
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_BG=60000 FAKE_STEPS=1 FAKE_INPUT_LOG='C:\proj\input_o.txt'
sleep 3
composer "run the tests in the background"; sleep 5
palette "Show the output of Run the full test suite"; sleep 2
probe 'C:\proj\acc_o1.json'
sleep 6
probe 'C:\proj\acc_o2.json'
shot t116_task_output
key Escape; sleep 1
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_o\" + str(n) + \".json\"))", globals())'
check "its window: named for the task, with the end of its output" "$A"' or (A(1)["C3TaskOutput"]["name"].startswith("Output of Run the full test suite") and "PASS test/part1.test.js" in A(1)["C3TaskOutput/text/value"])'
check "asked again while it runs: what it wrote since shows up" "$A"' or ("PASS test/part3.test.js" in A(2)["C3TaskOutput/text/value"] and read(W + "/proj/input_o.txt").count("\"subtype\":\"get_task_output\",\"task_id\":\"bg1\"") >= 3)'
check "its text box is named for a screen reader" "$A"' or A(1)["C3TaskOutput/text"]["name"].startswith("Its output")'
