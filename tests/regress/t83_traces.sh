# Traces (features/traces.c, core/traces.c, engine/turn, work/trace, roadmap 21): a Claude turn becomes an invoke_agent
# span with a child for each tool step, its model, tokens and cost, in the data folder's traces, without the prompt;
# with content turned on, the prompt and the reply are in it; Codex's turns too; turned off, nothing more is recorded;
# the settings are kept.
fresh <<J
{"current":"r1","tabs":["r1","r2"],"threads":[
 {"uid":"r1","title":"Traced","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"r2","title":"Traced Codex","folder":"C:\\\\proj","mode":2,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch
sleep 3; typ "the first traced message"; key Return; sleep 9
palette "traces: include prompts"; sleep 1.5
typ "the second traced message"; key Return; sleep 9
key ctrl+Tab; sleep 1; typ "codex traced, edit the file"; key Return; sleep 9
palette "traces: stop recording"; sleep 1.5
key ctrl+shift+Tab; sleep 1; typ "not traced"; key Return; sleep 9
shot t83_traces
finish
TR="import glob; L=[json.loads(l) for f in sorted(glob.glob(APP+'/traces/*.jsonl')) for l in open(f) if l.strip()]; S=lambda r: r['resourceSpans'][0]['scopeSpans'][0]['spans']; A=lambda s: {a['key']: list(a['value'].values())[0] for a in s['attributes']}"
check "a Claude turn: an invoke_agent span, a child per tool step, the model, tokens and cost, no prompt" 'exec("'"$TR"'", globals()) or (len(L) >= 1 and S(L[0])[0]["name"] == "invoke_agent claude" and A(S(L[0])[0])["gen_ai.provider.name"] == "anthropic" and A(S(L[0])[0])["gen_ai.request.model"] == "claude-opus-5-5" and A(S(L[0])[0])["gen_ai.usage.input_tokens"] == "1200" and A(S(L[0])[0])["c3code.thread.id"] == "r1" and any(s["name"] == "execute_tool Read" and s["parentSpanId"] == S(L[0])[0]["spanId"] for s in S(L[0])[1:]) and "first traced message" not in json.dumps(L[0]))'
check "with content turned on: the prompt and the reply in the span" 'exec("'"$TR"'", globals()) or (len(L) >= 2 and "the second traced message" in A(S(L[1])[0]).get("gen_ai.input.messages", "") and "assistant" in A(S(L[1])[0]).get("gen_ai.output.messages", ""))'
check "a Codex turn too" 'exec("'"$TR"'", globals()) or any(S(x)[0]["name"] == "invoke_agent codex" and A(S(x)[0])["gen_ai.provider.name"] == "openai" for x in L)'
check "turned off: nothing more recorded; the settings kept" 'exec("'"$TR"'", globals()) or (not any("not traced" in json.dumps(x) for x in L) and j["settings"]["trace_turns"] is False and j["settings"]["trace_content"] is True)'
