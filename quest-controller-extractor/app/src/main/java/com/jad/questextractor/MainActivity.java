package com.jad.questextractor;

import android.app.Activity;
import android.os.Bundle;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.ScrollView;
import java.io.File;

public class MainActivity extends Activity {
    static { System.loadLibrary("controller_probe"); }
    private native String extract(Activity activity, String outputDirectory);
    private TextView status;
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setPadding(28, 28, 28, 28);
        TextView title = new TextView(this);
        title.setText("Quest Controller Model Extractor (experimental)");
        title.setTextSize(22);
        layout.addView(title);
        Button button = new Button(this);
        button.setText("Extract OpenXR controller GLB models");
        layout.addView(button);
        status = new TextView(this);
        status.setText("Read-only OpenXR probe. No system files are modified.");
        status.setTextIsSelectable(true);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(status);
        layout.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));
        setContentView(layout);
        button.setOnClickListener(view -> {
            button.setEnabled(false);
            status.setText("Querying the Quest OpenXR runtime...");
            new Thread(() -> {
                String result;
                try {
                    File dir = getExternalFilesDir(null);
                    if (dir == null) throw new IllegalStateException("External app directory unavailable");
                    result = extract(this, dir.getAbsolutePath());
                } catch (Throwable error) {
                    result = error.toString();
                }
                final String message = result;
                runOnUiThread(() -> { status.setText(message); button.setEnabled(true); });
            }, "XR-Extract").start();
        });
    }
}
