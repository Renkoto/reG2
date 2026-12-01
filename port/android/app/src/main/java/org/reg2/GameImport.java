package org.reg2;

// setup/'s copy of the player's GTA2 into the game folder (android/jni/import_jni.cpp).
final class GameImport {
    static {
        System.loadLibrary("SDL3");
        System.loadLibrary("reg2import");
        // setup/ calls SDL, whose Android side calls back into its Java classes.
        org.libsdl.app.SDL.setupJNI();
    }

    private GameImport() {}

    // Blocks until done: null if the game folder has the game now, else why not.
    static native String nativePrepare(String gameDir, String source);
    static native void nativeCancel();
    // 0 to 1, and the step's text.
    static native float nativeProgress();
    static native String nativeStatus();
    // {essential files missing, music tracks found, music tracks in all, intro movie 0 or 1}
    static native int[] nativeCheck(String gameDir);
}
