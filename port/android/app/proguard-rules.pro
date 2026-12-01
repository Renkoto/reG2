# SDL's Java side is called from libSDL3.so by name.
-keep class org.libsdl.app.** { *; }
-keep class org.reg2.GameImport { native <methods>; }
