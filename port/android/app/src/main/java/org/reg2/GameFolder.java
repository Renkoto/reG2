package org.reg2;

import android.content.Context;
import java.io.File;

// The game folder: the player's copy of GTA2, the settings and the saves, in the app's own storage.
final class GameFolder {
    private GameFolder() {}

    static File dir(Context context) {
        File base = context.getExternalFilesDir(null);
        File dir = new File(base != null ? base : context.getFilesDir(), "game");
        dir.mkdirs();
        return dir;
    }

    // data/fstyle.sty, in any case, as the setup checks it (setup/setup.cpp).
    static boolean hasGameData(Context context) {
        File data = childNoCase(dir(context), "data");
        return data != null && childNoCase(data, "fstyle.sty") != null;
    }

    private static File childNoCase(File dir, String name) {
        File[] files = dir.listFiles();
        if (files != null) {
            for (File f : files) {
                if (f.getName().equalsIgnoreCase(name)) {
                    return f;
                }
            }
        }
        return null;
    }
}
