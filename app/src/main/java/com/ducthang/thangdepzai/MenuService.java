package com.ducthang.thangdepzai;

import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

public class MenuService extends Service {
    static {
        System.loadLibrary("loader");
    }

    public static native void nativeStart();
    public static native void nativeStop();
    public static native void nativeSetAimBot(boolean en);
    public static native void nativeSetEsp(boolean en);
    public static native void nativeSetFov(int fov);
    public static native void nativeSetSmooth(float smooth);
    public static native int nativeGetEspCount();
    public static native float[] nativeGetEspData();
    public static native float[] nativeGetCamPos();
    public static native void nativeSetAntiBan(boolean en);
    public static native void nativeSetBypass(boolean en);
    public static native void nativeSetHideModule(boolean en);
    public static native boolean nativeIsDetected();
    public static native void nativeSetAutoExit(boolean en);
    public static native void nativeSetStrongBypass(boolean en);
    public static native void nativeSetAntiScan(boolean en);
    public static native boolean nativeIsBypassActive();
    public static native boolean nativeIsMatchEnded();
    public static native void nativeResetGuest();

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        nativeStart();
        return START_STICKY;
    }

    @Override
    public void onDestroy() {
        nativeStop();
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) { return null; }
  }
