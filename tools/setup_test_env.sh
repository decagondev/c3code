#!/bin/bash
# The desktop's test environment, from nothing (after a machine is reset): the Windows cross-compiler, Wine, the tools
# the regression tests drive the app with, and Git for Windows inside Wine. Run as root, from anywhere. Native-only
# checks (make test, server-test, tui-test, layers, portable-check) need none of this.
set -e
apt-get update -q
apt-get install -y -q gcc-mingw-w64-x86-64 xdotool xclip imagemagick wine64 wine xvfb
# Wine 9 crashes at start ("free(): invalid pointer") when /run/user/<uid> is missing.
mkdir -p "/run/user/$(id -u)" && chmod 700 "/run/user/$(id -u)"
wineboot -i >/dev/null 2>&1 || true   # a fresh Wine prefix (~/.wine)

# Git for Windows in the prefix (tests/regress/repo.sh uses C:\Program Files\Git\cmd\git.exe): MinGit, the classic
# (mingw64) build, which runs under Wine 9.
GIT_TAG=v2.45.2.windows.1
GIT_ZIP=MinGit-2.45.2-64-bit.zip
G="$HOME/.wine/drive_c/Program Files/Git"
curl -sL -o "/tmp/$GIT_ZIP" "https://github.com/git-for-windows/git/releases/download/$GIT_TAG/$GIT_ZIP"
unzip -tq "/tmp/$GIT_ZIP"
rm -rf "$G" && mkdir -p "$G" && unzip -q "/tmp/$GIT_ZIP" -d "$G"
# MinGit's etc/gitconfig includes a full Git for Windows' system config at C:/Program Files/Git: installed there
# itself, it would include itself for ever ("exceeded maximum include depth"). Its [include] goes.
python3 - "$G/etc/gitconfig" <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
if '[include]' in s: open(p, 'w').write(s[:s.index('[include]')].rstrip('\n') + '\n')
PY
xvfb-run -a wine "C:\\Program Files\\Git\\cmd\\git.exe" --version
echo "Ready: make, then tests/regress/run_all.sh"
