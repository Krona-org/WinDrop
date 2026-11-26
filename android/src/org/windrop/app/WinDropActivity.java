package org.windrop.app;

import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.MediaStore;
import android.webkit.MimeTypeMap;

import org.qtproject.qt.android.bindings.QtActivity;

import java.io.File;
import java.io.FileInputStream;
import java.io.OutputStream;

public class WinDropActivity extends QtActivity {
    private static WinDropActivity sInstance;
    private WifiManager.MulticastLock multicastLock;

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        sInstance = this;
        try {
            WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
            if (wifi != null) {
                multicastLock = wifi.createMulticastLock("WinDropDiscoveryLock");
                multicastLock.setReferenceCounted(true);
                multicastLock.acquire();
            }
        } catch (Exception ignored) {
        }
    }

    @Override
    protected void onDestroy() {
        try {
            if (multicastLock != null && multicastLock.isHeld()) {
                multicastLock.release();
            }
        } catch (Exception ignored) {
        }
        if (sInstance == this) {
            sInstance = null;
        }
        super.onDestroy();
    }

    private static String guessMimeType(String fileName) {
        int dot = fileName.lastIndexOf('.');
        if (dot >= 0 && dot < fileName.length() - 1) {
            String ext = fileName.substring(dot + 1).toLowerCase();
            String mime = MimeTypeMap.getSingleton().getMimeTypeFromExtension(ext);
            if (mime != null && !mime.isEmpty()) {
                return mime;
            }
        }
        return "application/octet-stream";
    }

    /**
     * Экспортирует принятый файл в публичную папку "Загрузки/WinDrop" через MediaStore.Downloads.
     * Не требует дополнительных разрешений на Android 10–16.
     * Возвращает content:// URI для последующего открытия файла, либо пустую строку при ошибке.
     */
    public static String saveToPublicDownloads(String sourcePath, String displayName) {
        if (sInstance == null || Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return "";
        }

        File src = new File(sourcePath);
        if (!src.exists() || !src.isFile()) {
            return "";
        }

        ContentResolver resolver = sInstance.getContentResolver();
        String mimeType = guessMimeType(displayName);

        ContentValues values = new ContentValues();
        values.put(MediaStore.Downloads.DISPLAY_NAME, displayName);
        values.put(MediaStore.Downloads.MIME_TYPE, mimeType);
        values.put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/WinDrop");
        values.put(MediaStore.Downloads.IS_PENDING, 1);

        Uri uri = null;
        try {
            uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
            if (uri == null) {
                return "";
            }

            try (FileInputStream in = new FileInputStream(src);
                 OutputStream out = resolver.openOutputStream(uri)) {
                if (out == null) {
                    resolver.delete(uri, null, null);
                    return "";
                }
                byte[] buffer = new byte[65536];
                int read;
                while ((read = in.read(buffer)) != -1) {
                    out.write(buffer, 0, read);
                }
                out.flush();
            }

            ContentValues done = new ContentValues();
            done.put(MediaStore.Downloads.IS_PENDING, 0);
            resolver.update(uri, done, null, null);

            return uri.toString();
        } catch (Exception e) {
            if (uri != null) {
                try {
                    resolver.delete(uri, null, null);
                } catch (Exception ignored) {
                }
            }
            return "";
        }
    }

    /**
     * Открывает сохранённый файл (content:// URI) через системный выборщик Android.
     */
    public static boolean openContentUri(String uriStr, String fileName) {
        if (sInstance == null || uriStr == null || uriStr.isEmpty()) {
            return false;
        }
        try {
            Uri uri = Uri.parse(uriStr);
            String mimeType = guessMimeType(fileName != null ? fileName : "");
            Intent intent = new Intent(Intent.ACTION_VIEW);
            intent.setDataAndType(uri, mimeType);
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            sInstance.startActivity(Intent.createChooser(intent, "Открыть файл"));
            return true;
        } catch (Exception e) {
            return false;
        }
    }
}
