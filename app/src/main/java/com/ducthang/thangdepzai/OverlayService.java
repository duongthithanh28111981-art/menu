package com.ducthang.thangdepzai;

import android.app.AlertDialog;
import android.app.Service;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

public class OverlayService extends Service {
    private WindowManager wm;
    private LinearLayout root;
    private Button floatBtn;
    private WindowManager.LayoutParams params;
    private View wrapper;
    private EspView espView;
    private int screenW, screenH;

    @Override
    public void onCreate() {
        super.onCreate();
        wm = (WindowManager) getSystemService(WINDOW_SERVICE);
        DisplayMetrics dm = new DisplayMetrics();
        wm.getDefaultDisplay().getRealMetrics(dm);
        screenW = dm.widthPixels;
        screenH = dm.heightPixels;
        addEspLayer();
        buildMenu();
    }

    private GradientDrawable bg(int color, int stroke, int radius, int width) {
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(color);
        gd.setStroke(width, stroke);
        gd.setCornerRadius(radius);
        return gd;
    }

    private void addEspLayer() {
        espView = new EspView(this, screenW, screenH);
        espView.setVisibility(View.GONE);
        int flag = (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O)
                ? WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY
                : WindowManager.LayoutParams.TYPE_PHONE;
        WindowManager.LayoutParams p = new WindowManager.LayoutParams(
                WindowManager.LayoutParams.MATCH_PARENT,
                WindowManager.LayoutParams.MATCH_PARENT,
                flag,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE |
                        WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE |
                        WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,
                PixelFormat.TRANSLUCENT);
        p.gravity = Gravity.TOP | Gravity.START;
        wm.addView(espView, p);
    }

    private void buildMenu() {
        root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackground(bg(Color.parseColor("#CC000000"), Color.parseColor("#FF0000"), 8, 2));
        root.setPadding(20, 20, 20, 20);

        TextView title = new TextView(this);
        title.setText("THẮNG ĐẸP ZAI MENU");
        title.setTextColor(Color.RED);
        title.setTextSize(15);
        root.addView(title);

        Switch swAim = new Switch(this);
        swAim.setText("AIMBOT");
        swAim.setTextColor(Color.WHITE);
        swAim.setOnCheckedChangeListener((b, c) -> MenuService.nativeSetAimBot(c));
        root.addView(swAim);

        Switch swEsp = new Switch(this);
        swEsp.setText("ESP");
        swEsp.setTextColor(Color.WHITE);
        swEsp.setOnCheckedChangeListener((b, c) -> {
            MenuService.nativeSetEsp(c);
            espView.setVisibility(c ? View.VISIBLE : View.GONE);
        });
        root.addView(swEsp);

        TextView lblFov = new TextView(this);
        lblFov.setText("FOV: 120");
        lblFov.setTextColor(Color.RED);
        root.addView(lblFov);
        SeekBar sbFov = new SeekBar(this);
        sbFov.setMax(360);
        sbFov.setProgress(120);
        sbFov.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean u) {
                lblFov.setText("FOV: " + p);
                MenuService.nativeSetFov(p);
            }
            @Override public void onStartTrackingTouch(SeekBar s) {}
            @Override public void onStopTrackingTouch(SeekBar s) {}
        });
        root.addView(sbFov);

        TextView lblSmooth = new TextView(this);
        lblSmooth.setText("Smooth: 45%");
        lblSmooth.setTextColor(Color.RED);
        root.addView(lblSmooth);
        SeekBar sbSmooth = new SeekBar(this);
        sbSmooth.setMax(100);
        sbSmooth.setProgress(45);
        sbSmooth.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean u) {
                lblSmooth.setText("Smooth: " + p + "%");
                MenuService.nativeSetSmooth(p / 100.0f);
            }
            @Override public void onStartTrackingTouch(SeekBar s) {}
            @Override public void onStopTrackingTouch(SeekBar s) {}
        });
        root.addView(sbSmooth);

        TextView lblSecurity = new TextView(this);
        lblSecurity.setText("| BẢO MẬT / BYPASS");
        lblSecurity.setTextColor(Color.RED);
        lblSecurity.setTextSize(13);
        root.addView(lblSecurity);

        Switch swAnti = new Switch(this);
        swAnti.setText("ANTI-BAN");
        swAnti.setTextColor(Color.WHITE);
        swAnti.setChecked(true);
        swAnti.setOnCheckedChangeListener((b, c) -> MenuService.nativeSetAntiBan(c));
        root.addView(swAnti);

        Switch swBypass = new Switch(this);
        swBypass.setText("BYPASS");
        swBypass.setTextColor(Color.WHITE);
        swBypass.setChecked(true);
        swBypass.setOnCheckedChangeListener((b, c) -> MenuService.nativeSetBypass(c));
        root.addView(swBypass);

        Switch swHide = new Switch(this);
        swHide.setText("ẨN MODULE");
        swHide.setTextColor(Color.WHITE);
        swHide.setChecked(true);
        swHide.setOnCheckedChangeListener((b, c) -> MenuService.nativeSetHideModule(c));
        root.addView(swHide);

        Switch swAutoExit = new Switch(this);
        swAutoExit.setText("TỰ THOÁT SAU TRẬN");
        swAutoExit.setTextColor(Color.WHITE);
        swAutoExit.setChecked(true);
        swAutoExit.setOnCheckedChangeListener((b, c) -> MenuService.nativeSetAutoExit(c));
        root.addView(swAutoExit);

        Switch swStrong = new Switch(this);
        swStrong.setText("BYPASS MẠNH");
        swStrong.setTextColor(Color.WHITE);
        swStrong.setChecked(true);
        swStrong.setOnCheckedChangeListener((b, c) -> MenuService.nativeSetStrongBypass(c));
        root.addView(swStrong);

        Switch swAntiScan = new Switch(this);
        swAntiScan.setText("ANTI QUÉT BỘ NHỚ");
        swAntiScan.setTextColor(Color.WHITE);
        swAntiScan.setChecked(true);
        swAntiScan.setOnCheckedChangeListener((b, c) -> MenuService.nativeSetAntiScan(c));
        root.addView(swAntiScan);

        TextView lblStatus = new TextView(this);
        lblStatus.setText("Trạng thái: An toàn");
        lblStatus.setTextColor(Color.GREEN);
        root.addView(lblStatus);

        Handler h = new Handler(Looper.getMainLooper());
        h.postDelayed(new Runnable() {
            @Override
            public void run() {
                boolean det = MenuService.nativeIsDetected();
                boolean byp = MenuService.nativeIsBypassActive();
                boolean ended = MenuService.nativeIsMatchEnded();
                if (det || byp) {
                    lblStatus.setText("Trạng thái: BYPASS / NGHI NGỜ - TẠM DỪNG");
                    lblStatus.setTextColor(Color.RED);
                } else if (ended) {
                    lblStatus.setText("Trận kết thúc - chuẩn bị thoát game");
                    lblStatus.setTextColor(Color.YELLOW);
                } else {
                    lblStatus.setText("Trạng thái: An toàn");
                    lblStatus.setTextColor(Color.GREEN);
                }
                h.postDelayed(this, 1500);
            }
        }, 1500);

        TextView lblAccount = new TextView(this);
        lblAccount.setText("| TÀI KHOẢN");
        lblAccount.setTextColor(Color.RED);
        lblAccount.setTextSize(13);
        root.addView(lblAccount);

        Button btnResetGuest = new Button(this);
        btnResetGuest.setText("RESET TÀI KHOẢN KHÁCH");
        btnResetGuest.setTextColor(Color.WHITE);
        btnResetGuest.setBackground(bg(Color.parseColor("#CC220000"), Color.parseColor("#FF0000"), 4, 1));
        btnResetGuest.setOnClickListener(v -> new AlertDialog.Builder(OverlayService.this)
                .setTitle("XÁC NHẬN RESET KHÁCH")
                .setMessage("Sẽ xoá dữ liệu game và tạo tài khoản khách mới. Không khôi phục được nếu chưa liên kết. Tiếp tục?")
                .setPositiveButton("RESET", (d, w) -> MenuService.nativeResetGuest())
                .setNegativeButton("HUỶ", null)
                .show());
        root.addView(btnResetGuest);

        Button hide = new Button(this);
        hide.setText("THU NHỎ");
        hide.setTextColor(Color.WHITE);
        hide.setBackground(bg(Color.parseColor("#FF0000"), Color.parseColor("#FFFFFF"), 4, 1));
        hide.setOnClickListener(v -> {
            root.setVisibility(View.GONE);
            floatBtn.setVisibility(View.VISIBLE);
        });
        root.addView(hide);

        floatBtn = new Button(this);
        floatBtn.setText("TĐZ");
        floatBtn.setTextColor(Color.WHITE);
        floatBtn.setBackground(bg(Color.parseColor("#CC000000"), Color.parseColor("#FF0000"), 24, 2));
        floatBtn.setVisibility(View.GONE);
        floatBtn.setOnClickListener(v -> {
            root.setVisibility(View.VISIBLE);
            floatBtn.setVisibility(View.GONE);
        });

        LinearLayout container = new LinearLayout(this);
        container.setOrientation(LinearLayout.VERTICAL);
        container.addView(root);
        container.addView(floatBtn);
        wrapper = container;

        int flag = (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O)
                ? WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY
                : WindowManager.LayoutParams.TYPE_PHONE;

        params = new WindowManager.LayoutParams(
                WindowManager.LayoutParams.WRAP_CONTENT,
                WindowManager.LayoutParams.WRAP_CONTENT,
                flag,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
                PixelFormat.TRANSLUCENT);
        params.gravity = Gravity.TOP | Gravity.START;
        params.x = 60;
        params.y = 100;
        wm.addView(wrapper, params);

        wrapper.setOnTouchListener(new View.OnTouchListener() {
            int ix, iy; float tx, ty;
            @Override
            public boolean onTouch(View v, MotionEvent e) {
                if (e.getAction() == MotionEvent.ACTION_DOWN) {
                    ix = params.x; iy = params.y;
                    tx = e.getRawX(); ty = e.getRawY();
                    return true;
                } else if (e.getAction() == MotionEvent.ACTION_MOVE) {
                    params.x = ix + (int)(e.getRawX() - tx);
                    params.y = iy + (int)(e.getRawY() - ty);
                    wm.updateViewLayout(wrapper, params);
                    return true;
                }
                return false;
            }
        });
    }

    @Override
    public void onDestroy() {
        if (wrapper != null) wm.removeView(wrapper);
        if (espView != null) wm.removeView(espView);
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) { return null; }
          }
