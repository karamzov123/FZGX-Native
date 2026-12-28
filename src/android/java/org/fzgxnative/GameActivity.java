package org.fzgxnative;

import android.content.Context;
import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.os.Build;
import android.os.Bundle;
import android.system.Os;
import android.view.InputDevice;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.TextView;
import dev.encounter.aurora.AuroraSurface;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.HashSet;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public class GameActivity extends SDLActivity {
    @Override protected String[] getLibraries() { return new String[] {"loader"}; }             // it loads the game
    @Override protected String getMainSharedObject() { return "lib" + program + ".so"; }
    @Override protected SDLSurface createSDLSurface(Context context) { return new AuroraSurface(context); }

    // The game of which region: the one that runs writes this file when another disc is chosen (android.cpp).
    private String program = "fzgx";
    private void chooseProgram() {
        try (java.io.BufferedReader in = new java.io.BufferedReader(new java.io.FileReader(new File(getFilesDir(), "library")))) {
            final String name = in.readLine();
            if (name != null && new File(getApplicationInfo().nativeLibraryDir, "lib" + name + ".so").exists()) program = name;
        } catch (IOException e) {
            // none was chosen yet
        }
        set("FZGX_LIBRARY", program);
    }

    @Override protected void onCreate(Bundle state) {
        chooseProgram();
        final Intent intent = getIntent();
        set("FZGX_ONLINE_NOTE", intent.getStringExtra("note"));
        final File app = new File(getFilesDir(), "app");
        unpack(app);
        final String libraries = getApplicationInfo().nativeLibraryDir;
        set("FZGX_PYTHON", libraries + "/libpython.so");        // a program: Android starts only what is in this folder
        set("LD_LIBRARY_PATH", libraries);
        set("PYTHONHOME", app.getPath());
        set("FZGX_PROGRESS", "1");
        // Tests on a debug build: adb shell am start -n .../.GameActivity --es set "FZGX_FRAMES=100;FZGX_INPUT=..."
        final String tests = intent.getStringExtra("set");
        if (tests != null && isDebug())
            for (String one : tests.split(";")) {
                final int at = one.indexOf('=');
                if (at > 0) set(one.substring(0, at), one.substring(at + 1));
            }
        super.onCreate(state);
    }

    // What came with the app and has to be a file: once after each installation.
    private void unpack(File to) {
        try {
            final long installed = getPackageManager().getPackageInfo(getPackageName(), 0).lastUpdateTime;
            final File done = new File(to, "installed-" + installed);
            if (done.exists()) return;
            copy("app", to);
            new FileOutputStream(done).close();
        } catch (IOException | android.content.pm.PackageManager.NameNotFoundException e) {
            throw new RuntimeException(e);
        }
    }
    private void copy(String from, File to) throws IOException {
        final String[] names = getAssets().list(from);
        if (names.length > 0) {
            to.mkdirs();
            for (String name : names) copy(from + "/" + name, new File(to, name));
            return;
        }
        try (InputStream in = getAssets().open(from); OutputStream out = new FileOutputStream(to)) {
            final byte[] part = new byte[1 << 16];
            for (int n; (n = in.read(part)) > 0;) out.write(part, 0, n);
        }
    }

    // Called by the game: Android/media/org.fzgxnative.game. Unlike Android/data, apps that sync or back up files may read and write it.
    @SuppressWarnings("deprecation") public String mediaFolder() {
        final File[] folders = getExternalMediaDirs();
        return folders.length > 0 && folders[0] != null ? folders[0].getPath() : null;
    }

    // Called by the game: a text over everything while files are prepared, or null when that is done.
    private TextView work;
    public void showWork(String text) {
        runOnUiThread(() -> {
            if (work == null) {
                work = new TextView(this);
                work.setGravity(Gravity.CENTER);
                work.setTextSize(22);
                work.setTextColor(0xFFFFFFFF);
                work.setBackgroundColor(0xFF000000);
                addContentView(work, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            }
            work.setText(text);
            work.setVisibility(text == null ? View.GONE : View.VISIBLE);
            if (text == null) getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            else getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        });
    }

    // At the start Android can lose SDL's wish to hide the system's bars: the app then takes them for hidden, but they stay over the
    // picture, and to ask for the same again changes nothing. So this shows them and, in a later frame, hides them.
    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) return;
        final View decor = getWindow().getDecorView();
        decor.removeCallbacks(showBars);
        decor.removeCallbacks(hideBars);
        if (focus) decor.postDelayed(showBars, 300);
    }
    private final Runnable hideBars = () -> {
        final WindowInsetsController bars = getWindow().getInsetsController();
        if (bars == null) return;
        bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        bars.hide(WindowInsets.Type.systemBars());
    };
    private final Runnable showBars = () -> {
        final WindowInsetsController bars = getWindow().getInsetsController();
        if (bars == null) return;
        bars.show(WindowInsets.Type.systemBars());
        getWindow().getDecorView().postDelayed(hideBars, 100);         // from here: SDL can hold this thread up, and both would run at once
    };
    @Override protected void onDestroy() {
        final View decor = getWindow() != null ? getWindow().getDecorView() : null;
        if (decor != null) {
            decor.removeCallbacks(showBars);
            decor.removeCallbacks(hideBars);
        }
        super.onDestroy();
    }

    private boolean isDebug() { return (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0; }
    private static void set(String name, String value) {
        try {
            if (value != null) Os.setenv(name, value, true);
        } catch (android.system.ErrnoException e) {
            throw new RuntimeException(e);
        }
    }

    // SDL takes the first position it hears of for the one at rest, and Android tells none before something moves: the first pull of a
    // trigger would be lost. So each controller begins with everything at rest.
    private final HashSet<Integer> known = new HashSet<>();
    @Override public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if (event.isFromSource(InputDevice.SOURCE_JOYSTICK) && known.add(event.getDeviceId())) {
            final MotionEvent.PointerProperties[] pointer = {new MotionEvent.PointerProperties()};
            final MotionEvent.PointerCoords[] rest = {new MotionEvent.PointerCoords()};
            final MotionEvent first = MotionEvent.obtain(event.getDownTime(), event.getEventTime(), MotionEvent.ACTION_MOVE, 1, pointer, rest,
                0, 0, 1, 1, event.getDeviceId(), 0, event.getSource(), 0);
            super.dispatchGenericMotionEvent(first);
            first.recycle();
        }
        return super.dispatchGenericMotionEvent(event);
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
