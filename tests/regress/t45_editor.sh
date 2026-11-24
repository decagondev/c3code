# The file editor: open, edit, save (CRLF kept); an outside change reloads it; revise a selection through the agent.
mkdir -p "$W/proj/src"
printf 'const port = 3000;\r\nmodule.exports = port;\r\n' > "$W/proj/src/app.js"
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
palette "open a file in the editor"; sleep 2.5
typ 'C:\proj\src\app.js'; key Return; sleep 3
shot t45_editor
key ctrl+Home; typ "// first"; key Return; key ctrl+s; sleep 1
cp "$W/proj/src/app.js" /tmp/t45_after_save.js
printf '// from outside\r\n' | cat - "$W/proj/src/app.js" > /tmp/t45_x && cp /tmp/t45_x "$W/proj/src/app.js"; sleep 4
key ctrl+End; typ "// last"; key ctrl+s; sleep 1
cp "$W/proj/src/app.js" /tmp/t45_after_reload.js
key ctrl+Home; key shift+Down; key ctrl+shift+r; sleep 1.5
typ "use an environment variable"; key Return; sleep 8
finish
check "saved with the edit, CRLF kept" 'open("/tmp/t45_after_save.js","rb").read().startswith(b"// first\r\nconst port = 3000;\r\n")'
check "an outside change reloaded it (both edits are there)" 'all(s in open("/tmp/t45_after_reload.js","rb").read() for s in (b"// from outside\r\n", b"// first\r\n", b"// last"))'
check "the agent got the selection with its lines and the instruction" 'any(e.get("c3")=="user" and all(s in e.get("text","") for s in ("src\\app.js, lines 1-1", "// from outside", "use an environment variable")) for e in log("t1"))'
