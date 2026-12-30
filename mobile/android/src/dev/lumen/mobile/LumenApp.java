package dev.lumen.mobile;

import android.app.Application;

public final class LumenApp extends Application {
    @Override
    public void onCreate() {
        super.onCreate();
        BloodCore.ensureLoaded();
    }
}
