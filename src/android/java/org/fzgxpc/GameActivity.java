package org.fzgxpc;

import android.content.Context;
import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.os.Bundle;
import android.system.Os;
import dev.encounter.aurora.AuroraSurface;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public class GameActivity extends SDLActivity {
    @Override protected String[] getLibraries() { return new String[] {"loader"}; }             // it loads libfzgx.so
    @Override protected String getMainSharedObject() { return "libfzgx.so"; }
    @Override protected SDLSurface createSDLSurface(Context context) { return new AuroraSurface(context); }

    @Override protected void onCreate(Bundle state) {
        final Intent intent = getIntent();
        set("FZGX_ONLINE_NOTE", intent.getStringExtra("note"));
        // Tests on a debug build: adb shell am start -n .../.GameActivity --es set "FZGX_FRAMES=100;FZGX_INPUT=..."
        final String tests = intent.getStringExtra("set");
        if (tests != null && isDebug())
            for (String one : tests.split(";")) {
                final int at = one.indexOf('=');
                if (at > 0) set(one.substring(0, at), one.substring(at + 1));
            }
        super.onCreate(state);
    }
    private boolean isDebug() { return (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0; }
    private static void set(String name, String value) {
        try {
            if (value != null) Os.setenv(name, value, true);
        } catch (android.system.ErrnoException e) {
            throw new RuntimeException(e);
        }
    }

    @Override protected String[] getArguments() {
        final String tests = getIntent().getStringExtra("arguments");
        if (tests != null && isDebug()) return tests.split(" ");
        return getIntent().getBooleanExtra("online", false) ? new String[] {"--online"} : new String[0];
    }

    // Called by the game: a fresh process, as a PC would start the program again.
    public void restart(boolean online, String note) {
        final Intent intent = Intent.makeRestartActivityTask(getComponentName());
        intent.putExtra("online", online);
        if (note != null) intent.putExtra("note", note);
        startActivity(intent);
        Runtime.getRuntime().exit(0);
    }
}
