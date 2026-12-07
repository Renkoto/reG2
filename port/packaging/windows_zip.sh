#!/bin/sh
# windows_zip.sh <build dir> <deps prefix> <out dir> [<symbols dir>]: reG2-windows-<x64|i686>.zip, the exe
# (SDL3 linked in) with the OpenAL Soft DLL, ANGLE's DLLs on x64, the port's README, recomplauncher.json and the
# libraries' licences.
# The zip's exe has no debug information: the symbols dir gets the exe with it, reg2-<x64|i686>.exe, to symbolize
# crash reports.
set -eu
B=$1; P=$2; OUT=$3; SYM=${4:-}
HERE=$(cd "$(dirname "$0")" && pwd)
ARCH=i686
llvm-objdump -f "$B/reg2.exe" | grep -q 'file format coff-x86-64' && ARCH=x64
NAME=reG2-windows-$ARCH
Z=$(mktemp -d)/$NAME
mkdir -p "$Z" "$OUT"
llvm-strip --strip-debug -o "$Z/reg2.exe" "$B/reg2.exe"
if [ -n "$SYM" ]; then
    mkdir -p "$SYM"
    cp "$B/reg2.exe" "$SYM/reg2-$ARCH.exe"
fi
cp "$B/OpenAL32.dll" "$Z/"
if [ -f "$P/bin/libEGL.dll" ]; then
    cp "$P/bin/libEGL.dll" "$P/bin/libGLESv2.dll" "$Z/"
fi
cp "$HERE/../README.md" "$Z/README.md"
cp "$HERE/recomplauncher.json" "$Z/"
cp -r "$P/licenses" "$Z/"
# The DLLs they import, for the log: system ones only.
llvm-objdump -p "$Z"/*.exe "$Z"/*.dll | sed -n 's/^ *DLL Name: //p' | sort -u
OUT=$(cd "$OUT" && pwd)
rm -f "$OUT/$NAME.zip"
(cd "$(dirname "$Z")" && zip -qr "$OUT/$NAME.zip" "$NAME")
rm -rf "$(dirname "$Z")"
echo "$OUT/$NAME.zip"
