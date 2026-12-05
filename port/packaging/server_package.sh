#!/bin/sh
# server_package.sh <reG2-linux-<arch>.tar.gz | reG2-windows-<arch>.zip> <out dir>: reG2-server-<os>-<arch>.tar.gz or .zip,
# the dedicated server. The game is its own server, so it takes the package's program as it is, SDL3 linked in (not
# OpenAL: a server has no sound, and the game loads it only for sound), and adds server/: a start script and its README.
set -eu
PKG=$(readlink -f "$1"); OUT=$2
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
case $PKG in
    *.zip)
        GAME=$(basename "$PKG" .zip)
        NAME=reG2-server-${GAME#reG2-}
        D=$T/$NAME
        unzip -q "$PKG" -d "$T"
        mkdir -p "$D"
        mv "$T/$GAME/licenses" "$D/"
        rm -f "$D/licenses/OpenAL-Soft.txt" "$D/licenses/ANGLE.txt" "$D/licenses/abseil-cpp.txt"
        mv "$T/$GAME/reg2.exe" "$D/reg2-server.exe"
        # The console subsystem (3) for the GUI's (2): the log in a console window, which Ctrl-C or closing stops
        PE=$(od -An -tu4 -j60 -N4 "$D/reg2-server.exe" | tr -d ' ')
        [ "$(od -An -tu2 -j$((PE + 92)) -N2 "$D/reg2-server.exe" | tr -d ' ')" = 2 ]
        printf '\003' | dd of="$D/reg2-server.exe" bs=1 seek=$((PE + 92)) conv=notrunc status=none
        sed 's/$/\r/' "$HERE/server/reg2-server.bat" > "$D/reg2-server.bat"
        cp "$HERE/server/README.md" "$D/"
        rm -f "$OUT/$NAME.zip"
        (cd "$T" && zip -qr "$OUT/$NAME.zip" "$NAME")
        echo "$OUT/$NAME.zip"
        ;;
    *)
        GAME=$(basename "$PKG" .tar.gz)
        NAME=reG2-server-${GAME#reG2-}
        D=$T/$NAME
        tar -xzf "$PKG" -C "$T"
        mkdir -p "$D"
        mv "$T/$GAME/bin" "$T/$GAME/licenses" "$D/"
        rm "$D"/bin/libopenal.so* "$D/licenses/OpenAL-Soft.txt"
        cp "$HERE/server/README.md" "$HERE/server/reg2-server" "$D/"
        chmod 755 "$D/reg2-server"
        chmod 644 "$D/README.md"
        tar -C "$T" --owner=0 --group=0 --numeric-owner -czf "$OUT/$NAME.tar.gz" "$NAME"
        echo "$OUT/$NAME.tar.gz"
        ;;
esac
rm -rf "$T"
