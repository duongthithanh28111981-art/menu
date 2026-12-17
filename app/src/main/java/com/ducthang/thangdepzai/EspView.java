package com.ducthang.thangdepzai;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.view.View;

public class EspView extends View {
    private Paint paintBox = new Paint();
    private Paint paintLine = new Paint();
    private Paint paintText = new Paint();
    private int screenW, screenH;

    public EspView(Context context, int w, int h) {
        super(context);
        screenW = w;
        screenH = h;
        paintBox.setColor(Color.RED);
        paintBox.setStyle(Paint.Style.STROKE);
        paintBox.setStrokeWidth(3);
        paintLine.setColor(Color.YELLOW);
        paintLine.setStrokeWidth(2);
        paintText.setColor(Color.WHITE);
        paintText.setTextSize(28);
        setWillNotDraw(false);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float[] data = MenuService.nativeGetEspData();
        if (data == null || data.length < 7) {
            postInvalidateDelayed(30);
            return;
        }
        float[] cam = MenuService.nativeGetCamPos();
        if (cam == null || cam.length < 3) {
            postInvalidateDelayed(30);
            return;
        }
        float camX = cam[0], camY = cam[1], camZ = cam[2];
        int count = data.length / 7;

        for (int i = 0; i < count; i++) {
            float hx = data[i * 7];
            float hy = data[i * 7 + 1];
            float hz = data[i * 7 + 2];
            float dist = data[i * 7 + 6];
            float dx = hx - camX;
            float dy = hy - camY;
            float dz = hz - camZ;
            float len = (float) Math.sqrt(dx * dx + dy * dy + dz * dz);
            if (len < 0.1f) continue;
            float sx = screenW / 2 + (dx / len) * (screenW / 4);
            float sy = screenH / 2 - (dy / len) * (screenH / 4);
            float box = Math.max(30, 1600 / len);
            canvas.drawRect(sx - box, sy - box, sx + box, sy + box, paintBox);
            canvas.drawLine(screenW / 2, screenH, sx, sy, paintLine);
            canvas.drawText(String.format("%.0fm", dist), sx - 20, sy - box - 10, paintText);
        }
        postInvalidateDelayed(30);
    }
          }
