# Install for the user (no administrator): files, PATH, Start menu, installed apps; then uninstall removes all of it.
Xvfb "$DISPLAY" -screen 0 1700x950x24 >/dev/null 2>&1 & XPID=$!
sleep 1.5
L="$W/users/$(whoami)/AppData/Local/Programs/c3code"
LNK="$W/users/$(whoami)/AppData/Roaming/Microsoft/Windows/Start Menu/Programs/c3code.lnk"
rm -rf "$L"; rm -f "$LNK"
(cd "$W/proj" && timeout 60 wine 'C:\c3\c3code.exe' --install --quiet </dev/null >/dev/null 2>&1)
P1=$(timeout 30 wine reg query 'HKCU\Environment' /v Path 2>/dev/null | tr -d '\r')
K1=$(timeout 30 wine reg query 'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\c3code' /v UninstallString 2>/dev/null | tr -d '\r')
[ -f "$L/c3code.exe" ] && E1=yes || E1=no
[ -f "$LNK" ] && S1=yes || S1=no
(cd "$W/proj" && timeout 60 wine 'C:\users\'"$(whoami)"'\AppData\Local\Programs\c3code\c3code.exe' --uninstall --quiet </dev/null >/dev/null 2>&1)
sleep 6
P2=$(timeout 30 wine reg query 'HKCU\Environment' /v Path 2>/dev/null | tr -d '\r')
K2=$(timeout 30 wine reg query 'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\c3code' 2>/dev/null | tr -d '\r')
[ -f "$L/c3code.exe" ] && E2=yes || E2=no
[ -f "$LNK" ] && S2=yes || S2=no
wineserver -k >/dev/null 2>&1; kill $XPID 2>/dev/null; sleep 0.5
export P1 K1 P2 K2
check "installed: the program, a Start menu shortcut" "'$E1' == 'yes' and '$S1' == 'yes'"
check "installed: on the PATH, and in installed apps" '"Programs\\c3code" in os.environ["P1"] and "--uninstall" in os.environ["K1"]'
check "uninstalled: all of it gone" "'$E2' == 'no' and '$S2' == 'no'"
check "uninstalled: off the PATH, out of installed apps" '"Programs\\c3code" not in os.environ["P2"] and "UninstallString" not in os.environ["K2"]'
