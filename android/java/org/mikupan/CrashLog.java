package org.mikupan;

import android.content.Context;
import android.os.Build;
import java.io.File;
import java.io.FileOutputStream;
import java.util.Date;

final class CrashLog {
    private static File directory;
    private static boolean initialized;
    private static Process capture;

    static synchronized void initialize(Context context) {
        if (initialized) return;
        directory = new File(context.getFilesDir(), "diagnostics");
        directory.mkdirs();
        initialized = true;
        final Thread.UncaughtExceptionHandler previous = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler(new Thread.UncaughtExceptionHandler() {
            @Override public void uncaughtException(Thread thread, Throwable error) {
                write("Uncaught on " + thread.getName() + "\n" + android.util.Log.getStackTraceString(error));
                if (previous != null) previous.uncaughtException(thread, error);
                else android.os.Process.killProcess(android.os.Process.myPid());
            }
        });
        write("Process started pid=" + android.os.Process.myPid()
                + " device=" + Build.MANUFACTURER + " " + Build.MODEL
                + " SDK=" + Build.VERSION.SDK_INT + " ABI=" + java.util.Arrays.toString(Build.SUPPORTED_ABIS));
        write("CPU cores available=" + Runtime.getRuntime().availableProcessors()
                + " hardware=" + Build.HARDWARE
                + (Build.VERSION.SDK_INT >= 31
                    ? " SoC=" + Build.SOC_MANUFACTURER + " " + Build.SOC_MODEL : ""));
    }

    static synchronized void write(String message) {
        if (directory == null) return;
        File file = new File(directory, "startup.txt");
        if (file.length() > 1024 * 1024) {
            File old = new File(directory, "startup-previous.txt");
            old.delete();
            file.renameTo(old);
        }
        try (FileOutputStream output = new FileOutputStream(file, true)) {
            output.write((new Date() + " " + message + "\n").getBytes("UTF-8"));
            output.getFD().sync();
        } catch (Exception error) {
            android.util.Log.e("MikuPanDiagnostics", "Write failed", error);
        }
    }

    static synchronized void startCapture() {
        if (capture != null) return;
        File log = new File(directory, "game-logcat.txt");
        File previous = new File(directory, "game-logcat-previous.txt");
        previous.delete();
        log.renameTo(previous);
        try {
            // logcat writes directly to disk, independent of the crashing native thread.
            capture = new ProcessBuilder("logcat", "--pid=" + android.os.Process.myPid(),
                    "-v", "threadtime", "-f", log.getAbsolutePath(), "-r", "1024", "-n", "2")
                    .redirectErrorStream(true).redirectOutput(new File(directory, "capture-errors.txt")).start();
            write("Logcat capture started");
        } catch (Exception error) {
            write("Logcat capture failed " + error);
        }
    }

    static File[] files() {
        File[] result = directory.listFiles();
        return result == null ? new File[0] : result;
    }

    static void collectExitHistory(Context context) {
        if (Build.VERSION.SDK_INT < 30) return;
        try (FileOutputStream output = new FileOutputStream(new File(directory, "process-exits.txt"))) {
            android.app.ActivityManager manager = (android.app.ActivityManager)
                    context.getSystemService(Context.ACTIVITY_SERVICE);
            for (android.app.ApplicationExitInfo exit : manager.getHistoricalProcessExitReasons(null, 0, 5)) {
                output.write(("\nProcess=" + exit.getProcessName() + " reason=" + exit.getReason()
                        + " status=" + exit.getStatus() + " time=" + exit.getTimestamp()
                        + " description=" + exit.getDescription() + "\n").getBytes("UTF-8"));
                try (java.io.InputStream trace = exit.getTraceInputStream()) {
                    if (trace == null) continue;
                    byte[] buffer = new byte[8192];
                    int count;
                    int remaining = 2 * 1024 * 1024;
                    while (remaining > 0 && (count = trace.read(buffer, 0, Math.min(buffer.length, remaining))) > 0) {
                        output.write(buffer, 0, count);
                        remaining -= count;
                    }
                }
            }
        } catch (Exception error) {
            write("Exit history collection failed " + error);
        }
    }
}
