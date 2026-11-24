"""Checks c3code's trace files (roadmap 21): python3 check_traces.py <data> <check> [arg]. Exit 0 when it holds."""
import glob, json, sys

data, check = sys.argv[1], sys.argv[2]
arg = sys.argv[3] if len(sys.argv) > 3 else ""
lines = []
for f in sorted(glob.glob(data + "/traces/*.jsonl")):
    lines += [json.loads(l) for l in open(f) if l.strip()]

def spans(req):
    return req["resourceSpans"][0]["scopeSpans"][0]["spans"]

def attrs(span):
    out = {}
    for a in span["attributes"]:
        v = a["value"]
        out[a["key"]] = v.get("stringValue", v.get("intValue", v.get("doubleValue", v.get("arrayValue"))))
    return out

if check == "count":   # how many turns
    print(len(lines))
    sys.exit(0)
if not lines:
    sys.exit(1)
last = lines[-1]
s = spans(last)
top, tools = s[0], s[1:]
a = attrs(top)
res = {x["key"]: x["value"]["stringValue"] for x in last["resourceSpans"][0]["resource"]["attributes"]}
if check == "claude":   # a Claude turn: the agent span, its tool steps as children, tokens and cost, no content
    ok = (top["name"] == "invoke_agent claude" and a["gen_ai.operation.name"] == "invoke_agent" and a["gen_ai.provider.name"] == "anthropic"
          and a["gen_ai.request.model"] == "claude-opus-5-5" and a["gen_ai.conversation.id"] == "sess-fake" and a["gen_ai.usage.input_tokens"] == "1200"
          and a["gen_ai.usage.output_tokens"] == "300" and a["c3code.cost.usd"] > 0 and res["service.name"] == "c3code" and res["service.version"] == arg
          and any(t["name"] == "execute_tool Read" and t["parentSpanId"] == top["spanId"] and t["traceId"] == top["traceId"] for t in tools)
          and "gen_ai.input.messages" not in a and "hello server" not in json.dumps(last) and top["status"]["code"] == 1)
elif check == "content":   # with content: the prompt, as the conventions' messages
    ok = arg in a.get("gen_ai.input.messages", "") and "assistant" in a.get("gen_ai.output.messages", "")
elif check == "agent":     # the last turn's agent
    ok = top["name"] == "invoke_agent " + arg
else:
    ok = False
sys.exit(0 if ok else 1)
