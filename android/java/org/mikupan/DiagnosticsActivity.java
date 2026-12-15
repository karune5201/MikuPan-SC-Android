package org.mikupan;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.File;
import java.io.FileInputStream;
import java.io.OutputStream;

/** Runs independently of SDL so diagnostics remain accessible after a native crash. */
public final class DiagnosticsActivity extends Activity {
    private static final int EXPORT_LOG = 10;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        CrashLog.initialize(this);
        CrashLog.collectExitHistory(this);
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        int padding = (int) (24 * getResources().getDisplayMetrics().density);
        layout.setPadding(padding, padding, padding, padding);
        TextView description = new TextView(this);
        description.setText("MikuPan 启动诊断\n\n点击启动游戏。若发生闪退，请重新打开本页，导出日志并发给开发者。");
        layout.addView(description);
        Button start = new Button(this);
        start.setText("启动游戏");
        start.setOnClickListener(new android.view.View.OnClickListener() {
            @Override public void onClick(android.view.View view) {
                startActivity(new Intent(DiagnosticsActivity.this, GameActivity.class));
            }
        });
        layout.addView(start);
        Button export = new Button(this);
        export.setText("导出诊断日志");
        export.setOnClickListener(new android.view.View.OnClickListener() {
          @Override public void onClick(android.view.View view) {
            Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("text/plain");
            intent.putExtra(Intent.EXTRA_TITLE, "MikuPan-diagnostics.txt");
            startActivityForResult(intent, EXPORT_LOG);
          }
        });
        layout.addView(export);
        setContentView(layout);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != EXPORT_LOG || result != RESULT_OK || data == null || data.getData() == null) return;
        CrashLog.write("Export requested");
        CrashLog.collectExitHistory(this);
        try (OutputStream output = getContentResolver().openOutputStream(data.getData())) {
            for (File file : CrashLog.files()) {
                if (!file.isFile()) continue;
                output.write(("\n=== " + file.getName() + " ===\n").getBytes("UTF-8"));
                try (FileInputStream input = new FileInputStream(file)) {
                    byte[] buffer = new byte[8192];
                    int count;
                    while ((count = input.read(buffer)) != -1) output.write(buffer, 0, count);
                }
            }
            android.widget.Toast.makeText(this, "日志已保存", android.widget.Toast.LENGTH_LONG).show();
        } catch (Exception error) {
            CrashLog.write(android.util.Log.getStackTraceString(error));
            android.widget.Toast.makeText(this, error.toString(), android.widget.Toast.LENGTH_LONG).show();
        }
    }
}
