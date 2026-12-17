package com.ducthang.thangdepzai;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

public class MainActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);

        TextView tvTitle = new TextView(this);
        tvTitle.setText("THẮNG ĐẸP ZAI MENU");
        tvTitle.setTextSize(20);
        layout.addView(tvTitle);

        Button btnOverlay = new Button(this);
        btnOverlay.setText("CẤP QUYỀN NỔI");
        btnOverlay.setOnClickListener(v -> {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M && !Settings.canDrawOverlays(this)) {
                startActivity(new Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
                        Uri.parse("package:" + getPackageName())));
            }
        });
        layout.addView(btnOverlay);

        Button btnStart = new Button(this);
        btnStart.setText("BẬT MENU THẮNG ĐẸP ZAI");
        btnStart.setOnClickListener(v -> {
            startService(new Intent(this, MenuService.class));
            startService(new Intent(this, OverlayService.class));
        });
        layout.addView(btnStart);

        Button btnStop = new Button(this);
        btnStop.setText("TẮT MENU");
        btnStop.setOnClickListener(v -> {
            stopService(new Intent(this, OverlayService.class));
            stopService(new Intent(this, MenuService.class));
        });
        layout.addView(btnStop);

        setContentView(layout);
    }
                                    }
