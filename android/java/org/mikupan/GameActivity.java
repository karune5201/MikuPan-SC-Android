package org.mikupan;

import android.os.Bundle;
import android.content.Intent;
import android.net.Uri;
import org.libsdl.app.SDLActivity;

public final class GameActivity extends SDLActivity {
    private static final int PICK_FOLDER = 41;
    private static final int EXPORT_LOG = 42;
    private boolean folderPickerOpen;
    private String pendingLogText;
    private static native void nativeFolderSelected(String uri);

    /** App-specific external media directory: /storage/emulated/0/Android/media/<package> */
    public String getMediaStoragePath() {
        java.io.File[] dirs = getExternalMediaDirs();
        if (dirs == null) return null;
        for (java.io.File dir : dirs) {
            if (dir == null) continue;
            try {
                if (!dir.exists()) dir.mkdirs();
            } catch (Throwable ignored) {
            }
            return dir.getAbsolutePath();
        }
        return null;
    }

    public void openDataFolder() {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                if (folderPickerOpen) return;
                try {
                    Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                    intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                            | Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                            | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
                            | Intent.FLAG_GRANT_PREFIX_URI_PERMISSION);
                    folderPickerOpen = true;
                    CrashLog.write("Opening Android document tree picker");
                    startActivityForResult(intent, PICK_FOLDER);
                } catch (Exception error) {
                    folderPickerOpen = false;
                    CrashLog.write("Directory picker failed " + error);
                    nativeFolderSelected(null);
                    android.widget.Toast.makeText(GameActivity.this, error.toString(),
                            android.widget.Toast.LENGTH_LONG).show();
                }
            }
        });
    }

    public void exportLog(final String text, final String fileName) {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                try {
                    Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                    intent.addCategory(Intent.CATEGORY_OPENABLE);
                    intent.setType("text/plain");
                    intent.putExtra(Intent.EXTRA_TITLE, fileName);
                    pendingLogText = text;
                    startActivityForResult(intent, EXPORT_LOG);
                } catch (Exception error) {
                    pendingLogText = null;
                    CrashLog.write("Log export failed " + error);
                    android.widget.Toast.makeText(GameActivity.this, error.toString(),
                            android.widget.Toast.LENGTH_LONG).show();
                }
            }
        });
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        if (request == EXPORT_LOG) {
            if (result == RESULT_OK && data != null && data.getData() != null
                    && pendingLogText != null) {
                try (java.io.OutputStream out =
                         getContentResolver().openOutputStream(data.getData())) {
                    if (out != null) {
                        out.write(pendingLogText.getBytes("UTF-8"));
                        out.flush();
                        android.widget.Toast.makeText(this, "日志已导出",
                                android.widget.Toast.LENGTH_SHORT).show();
                    }
                } catch (Exception error) {
                    CrashLog.write("Log export write failed " + error);
                    android.widget.Toast.makeText(this, error.toString(),
                            android.widget.Toast.LENGTH_LONG).show();
                }
            }
            pendingLogText = null;
            return;
        }
        if (request != PICK_FOLDER) {
            super.onActivityResult(request, result, data);
            return;
        }
        folderPickerOpen = false;
        if (result != RESULT_OK || data == null || data.getData() == null) {
            CrashLog.write("Directory picker cancelled");
            nativeFolderSelected(null);
            return;
        }
        Uri uri = data.getData();
        try {
            int flags = data.getFlags() & (Intent.FLAG_GRANT_READ_URI_PERMISSION
                    | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
            getContentResolver().takePersistableUriPermission(uri, flags);
            CrashLog.write("Directory selected " + uri);
            nativeFolderSelected(uri.toString());
        } catch (Exception error) {
            CrashLog.write("Directory permission failed " + error);
            nativeFolderSelected(null);
            android.widget.Toast.makeText(this, error.toString(), android.widget.Toast.LENGTH_LONG).show();
        }
    }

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
