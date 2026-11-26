# A conversation that starts again (roadmap 49a): /clear typed out and sent (Enter sends a command the menu doesn't
# list); the thread says the context was cleared, and why; the thread follows the new conversation, so the next start
# resumes it, not the one before.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt"
launch FAKE_STEPS=1
sleep 3
composer "hi"; sleep 5
composer "/clear"; sleep 5
shot t107_conversation_reset
finish
cp "$APP/index.json" "$W/proj/idx_after_clear.json"   # (the fake says the same id on each start: look straight after the clear)
launch FAKE_STEPS=1
sleep 3
composer "and now"; sleep 5
finish
check "said in the thread, with why" 'any(e.get("c3") == "info" and e.get("text","") == "Claude\x27s context was cleared (/clear): it starts again from here, without what came before." for e in log("a1"))'
check "the thread follows the new conversation" 'json.loads(read(W + "/proj/idx_after_clear.json"))["threads"][0]["session"] == "sess-after-clear"'
check "and the next start resumes it, not the one before" '"--resume sess-after-clear" in read(W + "/proj/fake_claude_args.txt")'
