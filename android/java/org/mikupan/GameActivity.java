package org.mikupan;

import android.os.Bundle;
import org.libsdl.app.SDLActivity;

public final class GameActivity extends SDLActivity {
    @Override public void onCreate(Bundle state) {
        CrashLog.initialize(this);
        CrashLog.startCapture();
        CrashLog.write("Entering SDLActivity.onCreate");
        super.onCreate(state);
        CrashLog.write("SDLActivity.onCreate returned");
    }

    @Override public void loadLibraries() {
        CrashLog.write("Loading SDL native libraries");
        try {
            super.loadLibraries();
            CrashLog.write("Native libraries loaded");
        } catch (Throwable error) {
            CrashLog.write("Native library load failed\n" + android.util.Log.getStackTraceString(error));
            throw error;
        }
    }

    @Override protected void onDestroy() {
        CrashLog.write("GameActivity.onDestroy");
        super.onDestroy();
    }
}
