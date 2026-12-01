package org.reg2;

import android.app.Application;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;

// In every process of the app: the game folder for the game's library, read as it loads (compat/src/main.cpp).
public class ReG2App extends Application {
    @Override
    public void onCreate() {
        super.onCreate();
        try {
            Os.setenv("GTA2_DIR", GameFolder.dir(this).getAbsolutePath(), true);
        } catch (ErrnoException e) {
            Log.e("reG2", "GTA2_DIR: " + e);
        }
    }
}
