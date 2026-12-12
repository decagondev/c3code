#!/usr/bin/env python3
# c3code-server's requests fuzzed (roadmap 164): every API call the server has (read from server.c, so a new one is
# covered), given bodies and queries of every wrong shape, and broken requests sent before any token; after each, the
# server must still answer. Usage: probe_api.py PORT TOKEN SERVER_C THREAD_ID FOLDER [SEED]
# Prints "PROBE n requests, 0 down" or, for each request after which the server stopped answering, "DOWN <request>".
import http.client, json, random, re, socket, sys, time

port, tok, src, tid, folder = int(sys.argv[1]), sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
random.seed(int(sys.argv[6]) if len(sys.argv) > 6 else 1)
code = open(src, encoding="utf-8", errors="replace").read()
paths = sorted(set(re.findall(r'"(/api/[a-z_/0-9]+)"', code)) - {"/api/events"})   # (the event stream stays open: not a call)
keys = sorted(set(re.findall(r'GetObjectItemCaseSensitive\([a-z_]+, "([a-z_0-9]+)"\)', code)))
qkeys = sorted(set(re.findall(r'http_query_get\([^,]+, "([a-z_0-9]+)"', code)))
weird = [None, True, 0, -1, 2**31, -2**63, 1e308, 3.5, "", "x", "1", "../../../etc/passwd", folder + "/nope", "a" * 5000,
         [], [1, "x"], {}, {"a": 1}, tid, str(tid)]
bodies = ["", "{", "[]", "null", '"x"', "5", "{}", '{"id":%d}' % tid, '{"id":"%d"}' % tid, '{"id":99999}']

def req(method, path, body=None, timeout=15):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
    h = {"Authorization": "Bearer " + tok}
    if body is not None: h["Content-Type"] = "application/json"
    try:
        c.request(method, path, body=body, headers=h)
        r = c.getresponse(); r.read(); return r.status
    finally: c.close()

def alive():
    for _ in range(3):   # (a busy moment isn't a stopped server)
        try:
            if req("GET", "/api/threads") == 200: return True
        except Exception: pass
        time.sleep(1)
    return False

def raw(data):   # before any token: what anyone who reaches the port can send
    try:
        s = socket.create_connection(("127.0.0.1", port), 5); s.settimeout(6)
        s.sendall(data)
        try: s.shutdown(socket.SHUT_WR); s.recv(4096)
        except OSError: pass
        s.close()
    except OSError: pass

tries = []
for p in paths:
    tries += [("POST", p, b) for b in bodies]
    for _ in range(10):
        o = {"id": random.choice([tid, tid, str(tid), None, -1, 99999])}
        for k in random.sample(keys, random.randint(1, 6)): o[k] = random.choice(weird)
        tries.append(("POST", p, json.dumps(o)))
    for _ in range(4):
        q = "&".join("%s=%s" % (k, random.choice(["", "x", "-1", "99999", str(tid), "%00", "%zz", "a" * 3000, "1e9"]))
                     for k in random.sample(qkeys, random.randint(1, 4)))
        tries.append(("GET", p + "?" + q, None))
pieces = [b"GET ", b"POST ", b"/api/send", b"?id=", b"%", b"%zz", b"\x00", b" HTTP/1.1", b"\r\n", b"\r\n\r\n", b"Content-Length: ",
          b"-1", b"99999999999999999999", b"1048577", b"Authorization: Bearer ", b"X-C3-Token: ", b"a" * 300, b"\xff\xfe", b"{"]
for _ in range(300): tries.append(("RAW", b"".join(random.choice(pieces) for _ in range(random.randint(1, 30))), None))
tries.append(("RAW", b"GET /" + b"a" * 20000 + b" HTTP/1.1\r\n\r\n", None))
tries.append(("RAW", b"POST /api/send HTTP/1.1\r\nContent-Length: 1048576\r\n\r\n{", None))

down = 0
for i, (m, u, b) in enumerate(tries):
    try:
        if m == "RAW": raw(u)
        else: req(m, u, b)
    except Exception: pass
    if not alive():   # (after each: a failure names its request)
        down += 1
        print("DOWN", m, (u[:200] if isinstance(u, str) else repr(u[:200])), (b or "")[:300])
        break   # (the next ones can't tell us anything: the check fails here)
print("PROBE %d requests, %d calls, %d down" % (len(tries), len(paths), down))
