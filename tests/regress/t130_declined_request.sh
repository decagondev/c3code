# A declined request (roadmap 72a): when the model declines and no other model takes it, Claude Code says so
# (model_refusal_no_fallback): said in the thread, with why, and the request back in the message box to change; when
# another model does take it, the reply the first one began is taken back (retracted_message_uuids), and that's said.
fresh <<J
{"current":"d1","tabs":["d1"],"threads":[
 {"uid":"d1","title":"Declines","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch FAKE_STEPS=1   # (a short first turn: the next message is a turn of its own, not taken into this one)
sleep 3
composer "please decline this"; sleep 5
composer "please refuse this"; sleep 5
shot t130_declined_request
finish
E='exec("def T(k): return [e.get(\"text\",\"\") for e in log(\"d1\") if e.get(\"c3\") == k]", globals())'
check "another model took it: the reply the first began, said to be taken back" "$E"' or any(x.startswith("Claude switched from claude-opus-5-5 to claude-sonnet-5-5 after the model declined a request.") and x.endswith("The reply it began above is taken back: what follows is the new model\x27s.") for x in T("info"))'
check "declined, no other model: said as an error, with why" "$E"' or "The model (claude-opus-5-5) declined your request (cyber): It asked for working malware. Your request is back in the message box: change it and send it again." in T("error")'
check "the request back in the message box" 'thread(lambda t: t["uid"]=="d1").get("draft","") == "please refuse this"'
