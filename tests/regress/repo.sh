# A small git repository at C:\rtest (Git for Windows in the prefix): app.js committed, then changed.
make_repo() {
    GITEXE="$W/Program Files/Git/cmd/git.exe"
    [ -f "$GITEXE" ] || return 1
    R="$W/rtest"; rm -rf "$R" "$W/rtest.worktrees"; mkdir -p "$R"
    printf 'const port = 3000;\nmodule.exports = port;\n' > "$R/app.js"; printf 'fake_*\n' > "$R/.gitignore"
    local G='C:\Program Files\Git\cmd\git.exe'
    (cd "$R" && wine "$G" -c safe.directory=* init -q -b main >/dev/null 2>&1 && wine "$G" -c safe.directory=* add -A >/dev/null 2>&1 \
       && wine "$G" -c safe.directory=* -c user.name=t -c user.email=t@t commit -q -m init >/dev/null 2>&1 \
       && wine "$G" -c safe.directory=* config user.name "c3 test" >/dev/null 2>&1 && wine "$G" -c safe.directory=* config user.email t@t >/dev/null 2>&1)
    [ "${1:-}" = "changed" ] && printf 'const port = process.env.PORT || 3000;\nmodule.exports = port;\n' > "$R/app.js"
    return 0
}
