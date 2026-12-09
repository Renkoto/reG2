# Native build on FreeBSD, OpenBSD or NetBSD (x86_64): the system's clang and lld. No CMAKE_SYSTEM_NAME, no target and no
# sysroot: the host is the target, and its libc is the one the game links.
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld")
