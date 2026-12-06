# naett

A small HTTP client over each system's own: WinHTTP on Windows, NSURLSession on macOS, java.net on Android, and
libcurl on Linux, loaded with `dlopen` (a missing libcurl only makes requests fail). The update check uses it.

- Source: PPSSPP's maintained copy, https://github.com/hrydgard/ppsspp/tree/master/ext/naett-lib, of
  https://github.com/erkkah/naett
- Commit: aa2a55c883d1a75cdf6441f9fcb94df6d2dddd05 (PPSSPP, 2026-10-16)
- Files: `naett.h`, `src/*`, `LICENSE` and `README-ppsspp.md` (PPSSPP's changes to upstream v0.3.3), unmodified.
- Licence: MIT (`LICENSE`).

`port/CMakeLists.txt` builds `src/*.c` as a static C library.
