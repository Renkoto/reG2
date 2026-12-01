package org.reg2;

import android.content.pm.ApplicationInfo;
import android.os.Build;
import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.Display;
import android.view.WindowManager;
import org.libsdl.app.SDLActivity;

// The game: SDL's activity, running the setup and then the game (android/jni/start.cpp). The setup asks for the
// player's GTA2 on the first start, and again from the app's "Import GTA2 files" shortcut.
public class GameActivity extends SDLActivity {
    // SDL's thread runs libreg2start.so, the setup, which then loads the game's libmain.so: the game's global
    // constructors call SDL, whose Java side is only set up after the libraries listed here are loaded.
    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3"};
    }

    @Override
    protected String getMainSharedObject() {
        return getApplicationInfo().nativeLibraryDir + "/libreg2start.so";
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        if ("org.reg2.action.SETUP".equals(getIntent().getAction())) {
            setEnv("REG2_SETUP", "1");
        }
        // Debug builds: am start ... --es env.GTA2GL_STATS 120 sets the game's diagnostic variables (port/README.md).
        Bundle extras = getIntent().getExtras();
        if (extras != null && (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0) {
            for (String key : extras.keySet()) {
                if (key.startsWith("env.") && extras.getString(key) != null) {
                    setEnv(key.substring(4), extras.getString(key));
                }
            }
        }
        super.onCreate(savedInstanceState);
        preferFastestRefresh();
    }

    private static void setEnv(String name, String value) {
        try {
            Os.setenv(name, value, true);
        } catch (ErrnoException e) {
            Log.e("reG2", name + ": " + e);
        }
    }

    // The display's fastest refresh at its current size: the game draws a frame per refresh up to its FRAME LIMIT.
    private void preferFastestRefresh() {
        Display display = Build.VERSION.SDK_INT >= 30 ? getDisplay() : getWindowManager().getDefaultDisplay();
        if (display == null) {
            return;
        }
        Display.Mode current = display.getMode();
        Display.Mode best = current;
        for (Display.Mode m : display.getSupportedModes()) {
            if (m.getPhysicalWidth() == current.getPhysicalWidth() && m.getPhysicalHeight() == current.getPhysicalHeight()
                    && m.getRefreshRate() > best.getRefreshRate()) {
                best = m;
            }
        }
        WindowManager.LayoutParams params = getWindow().getAttributes();
        params.preferredDisplayModeId = best.getModeId();
        getWindow().setAttributes(params);
    }

    // The game quit, or the player closed the app: the process ends with it, so the next start loads the game afresh.
    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (isFinishing()) {
            System.exit(0);
        }
    }
}
