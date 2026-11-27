# Model routing in a staged loop: Claude runs Understand / Plan on the deep model, is switched to the quick one for
# Execute, and back for Reflect (a model change goes through the provider's apply_model: since roadmap 55a, in the
# running session, by set_model, where it used to relaunch and resume).
fresh <<J
{"current":"t1","tabs":["t1"],"settings":{"routing":{"0":{"quick":"haiku","deep":"opus"}}},
 "threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt" "$W/proj/fake_turns.txt" "$W/proj/input_r.txt"
launch FAKE_DONE_AFTER=1 FAKE_MARKER="STAGE_DONE LOOP_DONE" FAKE_INPUT_LOG='C:\proj\input_r.txt'
palette "understand"; sleep 3.5
click 638 183; typ "routing regress"
click 633 300; typ "Add a health endpoint."
click 900 573
sleep 30
click 420 670   # "Approve the plan and execute"
sleep 32
finish
check "launched on the deep model, then switched to the quick one and back, in the running session" '"--model opus" in read(W + "/proj/fake_claude_args.txt") and "\"set_model\",\"model\":\"haiku\"" in read(W + "/proj/input_r.txt") and "\"set_model\",\"model\":\"opus\"" in read(W + "/proj/input_r.txt")'
check "the loop finished" 'any("Reflect found the goal complete" in e.get("text","") for t in j["threads"] for e in log(t["uid"]))'
