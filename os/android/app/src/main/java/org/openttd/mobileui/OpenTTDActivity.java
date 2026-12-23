package org.openttd.mobileui;

import android.content.pm.PackageInfo;
import android.content.res.AssetManager;
import android.os.Bundle;
import android.util.Log;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/**
 * Starts OpenTTD through SDL.
 *
 * OpenTTD reads its data (language files, base sets) with normal file access,
 * so on the first start after an install or update the data packed in the APK
 * under assets/openttd is copied to the "game" folder in the app's external
 * files folder. The native side uses that as its working directory, and the
 * files folder itself as home (config, saves, screenshots).
 */
public class OpenTTDActivity extends SDLActivity {
    private static final String TAG = "OpenTTD";
    private static final String ASSET_ROOT = "openttd";
    private static final String MARKER = ".unpacked-version";

    /** The shared C++ runtime first, as both SDL2 and the game need it. */
    @Override
    protected String[] getLibraries() {
        return new String[] { "c++_shared", "SDL2", "main" };
    }

    /**
     * Command-line arguments for testing, from the launch intent:
     * adb shell am start -n org.openttd.mobileui/.OpenTTDActivity -e args "-d misc=3"
     * Debug builds only: the activity is exported (launcher), so in a release
     * build any app could otherwise start the game with e.g. -n or -c.
     */
    @Override
    protected String[] getArguments() {
        boolean debuggable = (getApplicationInfo().flags & android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0;
        if (!debuggable || getIntent() == null) return new String[0];
        String args = getIntent().getStringExtra("args");
        return args == null || args.trim().isEmpty() ? new String[0] : args.trim().split("\\s+");
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        try {
            unpackGameData();
        } catch (Exception e) {
            Log.e(TAG, "Could not unpack the game data", e);
        }
        super.onCreate(savedInstanceState);
    }

    private void unpackGameData() throws Exception {
        File target = getExternalFilesDir(null);
        if (target == null) target = getFilesDir();

        File config = new File(target, ".config/openttd/openttd.cfg");
        if (!config.exists()) copyAssets(getAssets(), "default-openttd.cfg", config);

        PackageInfo info = getPackageManager().getPackageInfo(getPackageName(), 0);
        String version = info.getLongVersionCode() + "-" + info.lastUpdateTime;
        File marker = new File(target, MARKER);
        if (marker.exists() && version.equals(new String(Files.readAllBytes(marker.toPath()), StandardCharsets.UTF_8))) {
            return;
        }

        long start = System.currentTimeMillis();
        File game = new File(target, "game");
        deleteRecursively(game);
        copyAssets(getAssets(), ASSET_ROOT, game);
        Files.write(marker.toPath(), version.getBytes(StandardCharsets.UTF_8));
        Log.i(TAG, "Unpacked game data to " + target + " in " + (System.currentTimeMillis() - start) + " ms");
    }

    private static void deleteRecursively(File file) {
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) deleteRecursively(child);
        }
        file.delete();
    }

    /** Copy an asset folder recursively; a path with no children is a file. */
    private static void copyAssets(AssetManager assets, String path, File target) throws IOException {
        String[] children = assets.list(path);
        if (children == null || children.length == 0) {
            File parent = target.getParentFile();
            if (parent != null) parent.mkdirs();
            try (InputStream in = assets.open(path); OutputStream out = new FileOutputStream(target)) {
                byte[] buffer = new byte[64 * 1024];
                int n;
                while ((n = in.read(buffer)) > 0) out.write(buffer, 0, n);
            }
            return;
        }
        target.mkdirs();
        for (String child : children) {
            copyAssets(assets, path + "/" + child, new File(target, child));
        }
    }
}
