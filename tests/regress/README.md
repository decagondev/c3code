# Regression tests

`./run_all.sh` runs every test (or `./run_all.sh t01 t05` for some). Each test seeds c3code's data folder, launches the real
`build/c3code.exe` under Wine on a virtual display (Xvfb), drives it with xdotool, closes it, and checks what it saved: the
thread logs, `index.json`, files in the project, and what the stand-in agents recorded.

Needs: Wine, Xvfb, xdotool, ImageMagick (`import`, for screenshots), python3, and the mingw-w64 cross compiler (the stand-in
agents in `tests/fake_*.c` are built by the runner). `t05` also needs Git for Windows installed in the Wine prefix
(`C:\Program Files\Git`); without it, it's skipped. Screenshots go to /tmp/c3regress.

Adding a test: copy one of the `t*.sh` files. `fresh` seeds the index, `launch` starts c3code (with environment variables for
the fakes, e.g. `FAKE_DONE_AFTER=3`), `palette`, `composer`, `key`, `typ` and `click` drive it, `finish` closes it, and `check
"what" 'python expression'` asserts (with `j` = index.json, `log(uid)`, `thread(pred)`, `read(path)`).
