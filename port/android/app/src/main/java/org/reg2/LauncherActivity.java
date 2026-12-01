package org.reg2;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;

// The app's entry: the game if its folder has the game's data, else the import screen.
public class LauncherActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Class<?> next = GameFolder.hasGameData(this) ? GameActivity.class : ImportActivity.class;
        startActivity(new Intent(this, next));
        finish();
    }
}
