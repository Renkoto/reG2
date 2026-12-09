# naett

A small HTTP client over each system's own: WinHTTP on Windows, NSURLSession on macOS, java.net on Android, and
libcurl on Linux, loaded with `dlopen` (a missing libcurl only makes requests fail). The update check uses it.

- Source: PPSSPP's maintained copy, https://github.com/hrydgard/ppsspp/tree/master/ext/naett-lib, of
  https://github.com/erkkah/naett
- Commit: aa2a55c883d1a75cdf6441f9fcb94df6d2dddd05 (PPSSPP, 2026-10-16)
- Files: `naett.h`, `src/*`, `LICENSE` and `README-ppsspp.md` (PPSSPP's changes to upstream v0.3.3), with the local
  changes below.
- Licence: MIT (`LICENSE`).

`port/CMakeLists.txt` builds `src/*.c` as a static C library.

## Local changes in reG2

Marked `reG2:` in the source. Items marked (ngspades) follow https://github.com/ngspades/naett/commit/f35b8b01.

- Android: a read timeout of three times the connection timeout (ngspades).
- Android: an exception from `getResponseCode` fails the request (ngspades).
- Android: an error answer without a body keeps its status, with an empty body (ngspades).
- Android: the connection is disconnected when the request ends, so a request stopped early closes its socket.
- Linux: a transfer that fails (timeout, refused write, TLS) completes with `naettConnectionError`, and every finished
  transfer is collected in each round (ngspades).
- Linux: a read timeout (under 1 byte/s for the connection timeout's length), redirects to HTTPS only and at most 5;
  `CURLOPT_REDIR_PROTOCOLS_STR`, else the older bitmask for a libcurl before 7.85.
- OpenBSD and NetBSD use the Linux code, as FreeBSD already did (`NAETT_BSD`).
- Windows: the system's proxy settings (`WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY`, Windows 8.1 and later), else no proxy.
