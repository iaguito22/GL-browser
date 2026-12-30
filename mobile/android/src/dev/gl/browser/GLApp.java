package dev.gl.browser;

import android.app.Application;

public final class GLApp extends Application {
    @Override
    public void onCreate() {
        super.onCreate();
        GLCore.ensureLoaded();
    }
}
