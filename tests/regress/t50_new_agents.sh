# The new ACP agents (Gemini CLI, Qwen Code, Goose, GitHub Copilot): each starts, takes a message, asks for approval,
# finishes its turn.
fresh <<J
{"current":"g1","tabs":["g1","q1","s1","p1"],"threads":[
 {"uid":"g1","title":"G","folder":"C:\\\\proj","mode":0,"provider":5,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)},
 {"uid":"q1","title":"Q","folder":"C:\\\\proj","mode":0,"provider":6,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)},
 {"uid":"s1","title":"S","folder":"C:\\\\proj","mode":0,"provider":7,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)},
 {"uid":"p1","title":"P","folder":"C:\\\\proj","mode":0,"provider":8,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
for n in 1 2 3 4; do
    key ctrl+$n; sleep 1
    composer "hello agent $n"; sleep 5; key alt+a; sleep 3; key alt+a; sleep 4
done
finish
for u in g1 q1 s1 p1; do
    check "$u: the turn finished" "any(e.get('c3')=='done' for e in log('$u'))"
done
check "each got its own session" 'all(t["session"] for t in j["threads"])'
