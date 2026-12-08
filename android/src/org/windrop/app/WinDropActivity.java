package org.windrop.app;

import android.Manifest;
import android.app.DownloadManager;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.graphics.Insets;
import android.graphics.Rect;
import android.media.MediaScannerConnection;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.MediaStore;
import android.provider.OpenableColumns;
import android.provider.Settings;
import android.util.Log;
import android.view.View;
import android.view.ViewTreeObserver;
import android.view.WindowInsets;
import android.webkit.MimeTypeMap;

import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;
import androidx.core.content.FileProvider;

import org.qtproject.qt.android.bindings.QtActivity;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Locale;

public class WinDropActivity extends QtActivity {
    private static final String TAG = "WinDrop";
    private static final String FILE_PROVIDER_AUTHORITY = "org.windrop.app.fileprovider";
    private static WinDropActivity sInstance;
    private static volatile Context sAppContext;
    private static boolean sRequestedStorageOnce = false;
    private static String[] sPendingSharePaths = null;
    private static String sPendingShareText = "";
    private WifiManager.MulticastLock multicastLock;
    private ViewTreeObserver.OnGlobalLayoutListener keyboardLayoutListener;
    private int lastReportedKbDp = -1;

    private static native boolean nativeHandleBack();
    private static native void nativeSetKeyboardHeight(int heightDp);
    private static native void nativeOnShareReceived(String[] filePaths, String sharedText);
    private static native void nativeOnStorageAccessChanged(boolean granted, String publicDir);

    @Override
    public void onCreate(Bundle savedInstanceState) {
        sInstance = this;
        sAppContext = getApplicationContext();
        super.onCreate(savedInstanceState);
        sInstance = this;
        sAppContext = getApplicationContext();
        handleIncomingShareIntent(getIntent());

        if (hasAllFilesAccess()) {
            getPublicWinDropDir();
        } else if (!sRequestedStorageOnce) {
            sRequestedStorageOnce = true;
            try {
                getWindow().getDecorView().postDelayed(WinDropActivity::requestAllFilesAccess, 700);
            } catch (Exception ignored) {
            }
        }

        // Тёмный цвет статус-бара и неинвазивное отслеживание высоты клавиатуры
        try {
            final View decor = getWindow().getDecorView();
            decor.setBackgroundColor(0xFF0C100E);
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.VANILLA_ICE_CREAM) {
                getWindow().setStatusBarColor(0xFF0C100E);
                getWindow().setNavigationBarColor(0xFF0C100E);
            }

            keyboardLayoutListener = () -> {
                try {
                    View content = findViewById(android.R.id.content);
                    if (content == null || decor.getHeight() <= 0) return;

                    int imeBottomPx = 0;
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                        WindowInsets wi = decor.getRootWindowInsets();
                        if (wi != null) {
                            Insets ime = wi.getInsets(WindowInsets.Type.ime());
                            imeBottomPx = ime.bottom;
                        }
                    }

                    int overlapPx = 0;
                    if (imeBottomPx > 0) {
                        int[] loc = new int[2];
                        content.getLocationOnScreen(loc);
                        int contentBottom = loc[1] + content.getHeight();
                        int imeTop = decor.getHeight() - imeBottomPx;
                        overlapPx = Math.max(0, contentBottom - imeTop);
                    } else if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
                        Rect visible = new Rect();
                        decor.getWindowVisibleDisplayFrame(visible);
                        int[] loc = new int[2];
                        content.getLocationOnScreen(loc);
                        int contentBottom = loc[1] + content.getHeight();
                        int diff = contentBottom - visible.bottom;
                        if (diff > decor.getHeight() * 0.15f) {
                            overlapPx = diff;
                        }
                    }

                    float density = getResources().getDisplayMetrics().density;
                    int dp = Math.round(overlapPx / (density > 0f ? density : 1f));
                    if (dp != lastReportedKbDp) {
                        lastReportedKbDp = dp;
                        nativeSetKeyboardHeight(dp);
                    }
                } catch (UnsatisfiedLinkError ignored) {
                } catch (Exception ignored) {
                }
            };
            decor.post(() -> {
                try {
                    if (keyboardLayoutListener != null) {
                        decor.getViewTreeObserver().addOnGlobalLayoutListener(keyboardLayoutListener);
                    }
                } catch (Exception ignored) {
                }
            });
        } catch (Exception ignored) {
        }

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
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        handleIncomingShareIntent(intent);
    }

    @SuppressWarnings("deprecation")
    private void handleIncomingShareIntent(final Intent intent) {
        if (intent == null) return;
        final String action = intent.getAction();
        if (!Intent.ACTION_SEND.equals(action) && !Intent.ACTION_SEND_MULTIPLE.equals(action)) {
            return;
        }

        final String extraText = intent.getStringExtra(Intent.EXTRA_TEXT);
        final ArrayList<Uri> uris = new ArrayList<>();
        if (Intent.ACTION_SEND.equals(action)) {
            Uri single = intent.getParcelableExtra(Intent.EXTRA_STREAM);
            if (single != null) uris.add(single);
        } else {
            ArrayList<Uri> multi = intent.getParcelableArrayListExtra(Intent.EXTRA_STREAM);
            if (multi != null) uris.addAll(multi);
        }

        if (uris.isEmpty() && (extraText == null || extraText.trim().isEmpty())) {
            return;
        }

        // Копируем content:// URI в кэш в фоновом потоке, чтобы не блокировать UI при получении больших фото/видео
        new Thread(() -> {
            ArrayList<String> copied = new ArrayList<>();
            for (Uri u : uris) {
                if (u == null) continue;
                String p = copyContentUriToOutgoing(u.toString());
                if (p != null && !p.isEmpty()) {
                    copied.add(p);
                }
            }
            String text = (extraText != null) ? extraText : "";
            String[] pathArr = copied.toArray(new String[0]);
            if (pathArr.length == 0 && text.trim().isEmpty()) {
                return;
            }
            synchronized (WinDropActivity.class) {
                sPendingSharePaths = pathArr;
                sPendingShareText = text;
            }
            dispatchPendingShareIfAny();
        }).start();
    }

    public static void dispatchPendingShareIfAny() {
        String[] paths;
        String text;
        synchronized (WinDropActivity.class) {
            if ((sPendingSharePaths == null || sPendingSharePaths.length == 0)
                    && (sPendingShareText == null || sPendingShareText.isEmpty())) {
                return;
            }
            paths = (sPendingSharePaths != null) ? sPendingSharePaths : new String[0];
            text = (sPendingShareText != null) ? sPendingShareText : "";
        }
        try {
            nativeOnShareReceived(paths, text);
            synchronized (WinDropActivity.class) {
                sPendingSharePaths = null;
                sPendingShareText = "";
            }
        } catch (UnsatisfiedLinkError ignored) {
            // C++ ещё не инициализирован — AppController вызовет dispatchPendingShareIfAny() в конструкторе
        } catch (Exception ignored) {
        }
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        try {
            if (nativeHandleBack()) {
                return;
            }
        } catch (UnsatisfiedLinkError ignored) {
        } catch (Exception ignored) {
        }
        super.onBackPressed();
    }

    @Override
    protected void onResume() {
        super.onResume();
        sInstance = this;
        sAppContext = getApplicationContext();
        boolean granted = hasAllFilesAccess();
        String pubDir = granted ? getPublicWinDropDir() : "";
        try {
            nativeOnStorageAccessChanged(granted, pubDir);
        } catch (UnsatisfiedLinkError ignored) {
        } catch (Exception ignored) {
        }
    }

    @Override
    protected void onDestroy() {
        try {
            if (keyboardLayoutListener != null) {
                getWindow().getDecorView().getViewTreeObserver().removeOnGlobalLayoutListener(keyboardLayoutListener);
                keyboardLayoutListener = null;
            }
        } catch (Exception ignored) {
        }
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

    private static String sanitizeFileName(String raw) {
        if (raw == null) return "file";
        String name = raw.replace('\\', '/');
        int slash = name.lastIndexOf('/');
        if (slash >= 0) name = name.substring(slash + 1);
        name = name.replaceAll("[\\r\\n\\0:*?\"<>|]", "_").trim();
        return name.isEmpty() ? "file" : name;
    }

    private static String queryDisplayName(ContentResolver resolver, Uri uri, String fallback) {
        try (Cursor c = resolver.query(uri, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                int idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (idx >= 0) {
                    String name = c.getString(idx);
                    if (name != null && !name.trim().isEmpty()) {
                        return sanitizeFileName(name);
                    }
                }
            }
        } catch (Exception ignored) {
        }
        String last = uri.getLastPathSegment();
        if (last != null && !last.trim().isEmpty()) {
            return sanitizeFileName(last);
        }
        return sanitizeFileName(fallback);
    }

    private static String guessMimeType(String fileName) {
        if (fileName == null || fileName.isEmpty()) {
            return "*/*";
        }
        int dot = fileName.lastIndexOf('.');
        if (dot >= 0 && dot < fileName.length() - 1) {
            String ext = fileName.substring(dot + 1).toLowerCase(Locale.ROOT);
            switch (ext) {
                case "apk":  return "application/vnd.android.package-archive";
                case "pdf":  return "application/pdf";
                case "txt":
                case "log":
                case "md":
                case "csv":
                case "cpp":
                case "h":
                case "hpp":
                case "c":
                case "qml":
                case "java":
                case "py":
                case "js":
                case "ts":
                case "ini":
                case "cfg":  return "text/plain";
                case "json": return "application/json";
                case "xml":  return "text/xml";
                case "html":
                case "htm":  return "text/html";
                case "zip":  return "application/zip";
                case "rar":  return "application/x-rar-compressed";
                case "7z":   return "application/x-7z-compressed";
                case "tar":  return "application/x-tar";
                case "gz":   return "application/gzip";
                case "doc":  return "application/msword";
                case "docx": return "application/vnd.openxmlformats-officedocument.wordprocessingml.document";
                case "xls":  return "application/vnd.ms-excel";
                case "xlsx": return "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet";
                case "ppt":  return "application/vnd.ms-powerpoint";
                case "pptx": return "application/vnd.openxmlformats-officedocument.presentationml.presentation";
                case "jpg":
                case "jpeg": return "image/jpeg";
                case "png":  return "image/png";
                case "webp": return "image/webp";
                case "gif":  return "image/gif";
                case "bmp":  return "image/bmp";
                case "heic": return "image/heic";
                case "avif": return "image/avif";
                case "svg":  return "image/svg+xml";
                case "mp4":  return "video/mp4";
                case "mkv":  return "video/x-matroska";
                case "webm": return "video/webm";
                case "mov":  return "video/quicktime";
                case "avi":  return "video/x-msvideo";
                case "3gp":  return "video/3gpp";
                case "mp3":  return "audio/mpeg";
                case "wav":  return "audio/wav";
                case "ogg":  return "audio/ogg";
                case "flac": return "audio/flac";
                case "m4a":  return "audio/mp4";
                default:
                    break;
            }
            String mime = MimeTypeMap.getSingleton().getMimeTypeFromExtension(ext);
            if (mime != null && !mime.isEmpty()) {
                return mime;
            }
        }
        return "application/octet-stream";
    }

    /**
     * Копирует выбранный через Android SAF файл (content:// URI) во временный файл с настоящим именем
     * (из OpenableColumns.DISPLAY_NAME), чтобы C++ клиент отправлял реальное имя, расширение и точный размер.
     */
    public static String copyContentUriToOutgoing(String uriStr) {
        if (sInstance == null || uriStr == null || !uriStr.startsWith("content://")) {
            return "";
        }
        try {
            Uri uri = Uri.parse(uriStr);
            ContentResolver resolver = sInstance.getContentResolver();
            String displayName = queryDisplayName(resolver, uri, "file.bin");

            File outDir = new File(sInstance.getCacheDir(), "outgoing/" + System.currentTimeMillis());
            if (!outDir.exists() && !outDir.mkdirs()) {
                return "";
            }
            File outFile = new File(outDir, displayName);
            try (InputStream in = resolver.openInputStream(uri);
                 OutputStream out = new FileOutputStream(outFile)) {
                if (in == null) return "";
                byte[] buffer = new byte[131072];
                int read;
                while ((read = in.read(buffer)) != -1) {
                    out.write(buffer, 0, read);
                }
                out.flush();
            }
            return outFile.getAbsolutePath();
        } catch (Exception e) {
            return "";
        }
    }

    private static void copyDocumentTreeRecursive(ContentResolver resolver, Uri treeUri, String parentDocId, File targetDir) {
        Uri childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, parentDocId);
        String[] cols = new String[]{
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE
        };
        try (Cursor c = resolver.query(childrenUri, cols, null, null, null)) {
            if (c == null) return;
            while (c.moveToNext()) {
                String docId = c.getString(0);
                String name = sanitizeFileName(c.getString(1));
                String mime = c.getString(2);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    File sub = new File(targetDir, name);
                    if (sub.exists() || sub.mkdirs()) {
                        copyDocumentTreeRecursive(resolver, treeUri, docId, sub);
                    }
                } else {
                    Uri docUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, docId);
                    File dst = new File(targetDir, name);
                    try (InputStream in = resolver.openInputStream(docUri);
                         OutputStream out = new FileOutputStream(dst)) {
                        if (in == null) continue;
                        byte[] buf = new byte[131072];
                        int r;
                        while ((r = in.read(buf)) != -1) {
                            out.write(buf, 0, r);
                        }
                        out.flush();
                    } catch (Exception ignored) {
                    }
                }
            }
        } catch (Exception ignored) {
        }
    }

    /**
     * Копирует выбранный через Android FolderDialog каталог (SAF tree URI) в кэш
     * для потоковой отправки через C++ Client::sendFolderAsync.
     */
    public static String copyContentTreeToOutgoing(String treeUriStr) {
        if (sInstance == null || treeUriStr == null || !treeUriStr.startsWith("content://")) {
            return "";
        }
        try {
            Uri treeUri = Uri.parse(treeUriStr);
            ContentResolver resolver = sInstance.getContentResolver();
            String rootDocId = DocumentsContract.getTreeDocumentId(treeUri);
            Uri rootDocUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, rootDocId);
            String folderName = queryDisplayName(resolver, rootDocUri, "Android_Folder");

            File outRoot = new File(sInstance.getCacheDir(), "outgoing_dirs/" + System.currentTimeMillis() + "/" + folderName);
            if (!outRoot.exists() && !outRoot.mkdirs()) {
                return "";
            }
            copyDocumentTreeRecursive(resolver, treeUri, rootDocId, outRoot);
            return outRoot.getAbsolutePath();
        } catch (Exception e) {
            return "";
        }
    }

    private static Context resolveContext(Context passed) {
        if (passed != null) return passed;
        if (sInstance != null) return sInstance;
        return sAppContext;
    }

    private static Context getAppContext() {
        return resolveContext(null);
    }

    /**
     * Проверяет наличие прямого доступа к общему хранилищу (MANAGE_EXTERNAL_STORAGE на Android 11+,
     * WRITE_EXTERNAL_STORAGE на Android 8-10).
     */
    public static boolean hasAllFilesAccess() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            return Environment.isExternalStorageManager();
        }
        Context ctx = getAppContext();
        if (ctx == null) return false;
        return ContextCompat.checkSelfPermission(ctx, Manifest.permission.WRITE_EXTERNAL_STORAGE)
                == PackageManager.PERMISSION_GRANTED;
    }

    /**
     * Возвращает реальный путь /storage/emulated/0/Download/WinDrop и создаёт каталог, если есть права.
     */
    @SuppressWarnings("deprecation")
    public static String getPublicWinDropDir() {
        try {
            File dl = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS);
            File winDrop = new File(dl, "WinDrop");
            if (hasAllFilesAccess()) {
                if (!winDrop.exists()) {
                    winDrop.mkdirs();
                }
                if (winDrop.exists() && winDrop.isDirectory() && winDrop.canWrite()) {
                    return winDrop.getAbsolutePath();
                }
            }
            return winDrop.getAbsolutePath();
        } catch (Exception e) {
            Log.e(TAG, "getPublicWinDropDir failed", e);
            return "";
        }
    }

    /**
     * Открывает системный экран разрешения «Доступ ко всем файлам» (Android 11+)
     * или запрашивает WRITE_EXTERNAL_STORAGE (Android 8-10).
     */
    public static boolean requestAllFilesAccess() {
        Context ctx = getAppContext();
        if (ctx == null) return false;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            if (Environment.isExternalStorageManager()) {
                getPublicWinDropDir();
                return true;
            }
            try {
                Intent intent = new Intent(
                        Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + ctx.getPackageName()));
                intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                ctx.startActivity(intent);
                return true;
            } catch (Exception e) {
                try {
                    Intent fallback = new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION);
                    fallback.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    ctx.startActivity(fallback);
                    return true;
                } catch (Exception e2) {
                    Log.e(TAG, "requestAllFilesAccess failed", e2);
                    return false;
                }
            }
        } else {
            if (sInstance != null) {
                ActivityCompat.requestPermissions(sInstance,
                        new String[]{Manifest.permission.WRITE_EXTERNAL_STORAGE, Manifest.permission.READ_EXTERNAL_STORAGE},
                        1001);
                return true;
            }
            return false;
        }
    }

    /**
     * Регистрирует сохранённый файл в Android MediaScanner, чтобы фото, видео и файлы
     * мгновенно появились в Галерее и Проводнике.
     */
    public static void scanMediaFile(Context passedCtx, String filePath) {
        Context ctx = resolveContext(passedCtx);
        if (ctx == null || filePath == null || filePath.isEmpty()) return;
        try {
            File f = new File(filePath);
            if (!f.exists() || !f.isFile()) return;
            String mime = guessMimeType(f.getName());
            MediaScannerConnection.scanFile(
                    ctx.getApplicationContext(),
                    new String[]{f.getAbsolutePath()},
                    new String[]{mime},
                    null);
        } catch (Exception e) {
            Log.w(TAG, "scanMediaFile failed for " + filePath, e);
        }
    }

    private static void collectFilesRecursive(File dir, ArrayList<String> paths, ArrayList<String> mimes) {
        File[] list = dir.listFiles();
        if (list == null) return;
        for (File f : list) {
            if (f.isDirectory()) {
                collectFilesRecursive(f, paths, mimes);
            } else if (f.isFile()) {
                paths.add(f.getAbsolutePath());
                mimes.add(guessMimeType(f.getName()));
            }
        }
    }

    /**
     * Регистрирует все файлы внутри сохранённой папки в Android MediaScanner.
     */
    public static void scanMediaFolder(Context passedCtx, String dirPath) {
        Context ctx = resolveContext(passedCtx);
        if (ctx == null || dirPath == null || dirPath.isEmpty()) return;
        try {
            File root = new File(dirPath);
            if (!root.exists() || !root.isDirectory()) return;
            ArrayList<String> paths = new ArrayList<>();
            ArrayList<String> mimes = new ArrayList<>();
            collectFilesRecursive(root, paths, mimes);
            if (!paths.isEmpty()) {
                MediaScannerConnection.scanFile(
                        ctx.getApplicationContext(),
                        paths.toArray(new String[0]),
                        mimes.toArray(new String[0]),
                        null);
            }
        } catch (Exception e) {
            Log.w(TAG, "scanMediaFolder failed for " + dirPath, e);
        }
    }

    private static String sanitizeRelativeSubDir(String raw) {
        if (raw == null || raw.trim().isEmpty()) {
            return "WinDrop";
        }
        String normalized = raw.replace('\\', '/');
        String[] parts = normalized.split("/");
        StringBuilder sb = new StringBuilder();
        for (String part : parts) {
            String p = part.trim();
            if (p.isEmpty() || ".".equals(p) || "..".equals(p)) {
                continue;
            }
            p = p.replaceAll("[\\r\\n\\0:*?\"<>|]", "_").trim();
            if (p.isEmpty()) continue;
            if (sb.length() > 0) sb.append('/');
            sb.append(p);
        }
        return sb.length() > 0 ? sb.toString() : "WinDrop";
    }

    private static Uri getSafeCollectionUri(int kind) {
        // kind: 0 = Downloads, 1 = Images, 2 = Video
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            try {
                if (kind == 1) return MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY);
                if (kind == 2) return MediaStore.Video.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY);
                return MediaStore.Downloads.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY);
            } catch (Exception ignored) {
            }
            if (kind == 0) return MediaStore.Downloads.EXTERNAL_CONTENT_URI;
        }
        if (kind == 1) return MediaStore.Images.Media.EXTERNAL_CONTENT_URI;
        if (kind == 2) return MediaStore.Video.Media.EXTERNAL_CONTENT_URI;
        return null;
    }

    private static Uri getFallbackCollectionUri(int kind) {
        if (kind == 1) return MediaStore.Images.Media.EXTERNAL_CONTENT_URI;
        if (kind == 2) return MediaStore.Video.Media.EXTERNAL_CONTENT_URI;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            return MediaStore.Downloads.EXTERNAL_CONTENT_URI;
        }
        return null;
    }

    @SuppressWarnings("deprecation")
    private static void triggerMediaScanForUri(Context ctx, ContentResolver resolver, Uri uri, String mimeType) {
        if (ctx == null || resolver == null || uri == null) return;
        try (Cursor c = resolver.query(uri, new String[]{MediaStore.MediaColumns.DATA}, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                int idx = c.getColumnIndex(MediaStore.MediaColumns.DATA);
                if (idx >= 0) {
                    String realPath = c.getString(idx);
                    if (realPath != null && !realPath.isEmpty()) {
                        MediaScannerConnection.scanFile(
                                ctx.getApplicationContext(),
                                new String[]{realPath},
                                (mimeType != null && !mimeType.isEmpty()) ? new String[]{mimeType} : null,
                                null);
                    }
                }
            }
        } catch (Exception ignored) {
        }
    }

    /**
     * Экспортирует одиночный файл в публичное хранилище и возвращает:
     *   "OK|<относительный_путь>|<content_uri>"  при успехе
     *   "ERR|<причина>"                          при ошибке
     * Фото -> Pictures/WinDrop (Галерея), Видео -> Movies/WinDrop (Галерея),
     * Остальные файлы -> Download/WinDrop (Загрузки).
     */
    public static String saveFileToPublicStorage(Context passedCtx, String sourcePath, String displayName) {
        String safeDisplay = sanitizeFileName(displayName);
        String mimeType = guessMimeType(safeDisplay);

        // Если выдан прямой доступ к памяти (MANAGE_EXTERNAL_STORAGE) — пишем напрямую в /storage/emulated/0/Download/WinDrop
        // и запускаем MediaScanner, чтобы файл был сразу виден и в Загрузках, и в Галерее!
        if (hasAllFilesAccess()) {
            try {
                File src = new File(sourcePath);
                if (!src.exists() || !src.isFile()) {
                    return "ERR|Source missing: " + sourcePath;
                }
                File targetDir = new File(getPublicWinDropDir());
                if (!targetDir.exists() && !targetDir.mkdirs()) {
                    Log.w(TAG, "Direct mkdirs failed, falling back to MediaStore");
                } else {
                    File dst = new File(targetDir, safeDisplay);
                    if (dst.exists()) {
                        int dot = safeDisplay.lastIndexOf('.');
                        String base = (dot > 0) ? safeDisplay.substring(0, dot) : safeDisplay;
                        String ext = (dot > 0) ? safeDisplay.substring(dot) : "";
                        int n = 1;
                        while (dst.exists()) {
                            dst = new File(targetDir, base + " (" + n + ")" + ext);
                            n++;
                        }
                    }
                    try (FileInputStream in = new FileInputStream(src);
                         OutputStream out = new FileOutputStream(dst)) {
                        byte[] buf = new byte[131072];
                        int r;
                        while ((r = in.read(buf)) != -1) out.write(buf, 0, r);
                        out.flush();
                    }
                    scanMediaFile(passedCtx, dst.getAbsolutePath());
                    return "OK|Download/WinDrop/" + dst.getName() + "|" + dst.getAbsolutePath();
                }
            } catch (Exception e) {
                Log.w(TAG, "Direct write failed, falling back to MediaStore", e);
            }
        }

        if (mimeType.startsWith("image/") && !"image/svg+xml".equals(mimeType)) {
            String res = saveToMediaStoreDetailed(passedCtx, sourcePath, safeDisplay, mimeType,
                    1, Environment.DIRECTORY_PICTURES, "WinDrop");
            if (res.startsWith("OK|")) {
                return res;
            }
            Log.w(TAG, "Pictures insert failed (" + res + "), falling back to Download/WinDrop");
        } else if (mimeType.startsWith("video/")) {
            String res = saveToMediaStoreDetailed(passedCtx, sourcePath, safeDisplay, mimeType,
                    2, Environment.DIRECTORY_MOVIES, "WinDrop");
            if (res.startsWith("OK|")) {
                return res;
            }
            Log.w(TAG, "Movies insert failed (" + res + "), falling back to Download/WinDrop");
        }

        return saveToMediaStoreDetailed(passedCtx, sourcePath, safeDisplay, mimeType,
                0, Environment.DIRECTORY_DOWNLOADS, "WinDrop");
    }

    /**
     * Обратная совместимость для AppController (возвращает URI или пустую строку).
     */
    public static String saveToPublicDownloads(String sourcePath, String displayName) {
        String res = saveFileToPublicStorage(null, sourcePath, displayName);
        if (res != null && res.startsWith("OK|")) {
            int lastBar = res.lastIndexOf('|');
            if (lastBar >= 0 && lastBar + 1 < res.length()) {
                return res.substring(lastBar + 1);
            }
        }
        return "";
    }

    /**
     * Экспортирует файл в публичную папку "Download/<relativeSubDir>" через MediaStore.Downloads (Android 10+)
     * или напрямую в Environment.DIRECTORY_DOWNLOADS (Android 8-9).
     */
    public static String saveToPublicDownloadsInSubDir(String sourcePath, String displayName, String relativeSubDir) {
        String safeDisplay = sanitizeFileName(displayName);
        String mimeType = guessMimeType(safeDisplay);
        String res = saveToMediaStoreDetailed(null, sourcePath, safeDisplay, mimeType,
                0, Environment.DIRECTORY_DOWNLOADS, relativeSubDir);
        if (res != null && res.startsWith("OK|")) {
            int lastBar = res.lastIndexOf('|');
            if (lastBar >= 0 && lastBar + 1 < res.length()) {
                return res.substring(lastBar + 1);
            }
        }
        return "";
    }

    private static String saveToMediaStoreDetailed(Context passedCtx, String sourcePath, String safeDisplay,
                                                   String mimeType, int collectionKind,
                                                   String publicRootDir, String relativeSubDir) {
        Context ctx = resolveContext(passedCtx);
        if (ctx == null) {
            Log.e(TAG, "saveToMediaStore: context is null");
            return "ERR|Context is null";
        }
        if (sourcePath == null || sourcePath.isEmpty()) {
            Log.e(TAG, "saveToMediaStore: sourcePath is empty");
            return "ERR|Source path is empty";
        }

        File src = new File(sourcePath);
        if (!src.exists() || !src.isFile()) {
            Log.e(TAG, "saveToMediaStore: source file missing: " + sourcePath);
            return "ERR|Source file missing: " + sourcePath;
        }

        String cleanSubDir = sanitizeRelativeSubDir(relativeSubDir);
        String displayRelPath = publicRootDir + "/" + cleanSubDir + "/" + safeDisplay;

        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            try {
                File root = Environment.getExternalStoragePublicDirectory(publicRootDir);
                File targetDir = new File(root, cleanSubDir);
                if (!targetDir.exists() && !targetDir.mkdirs()) {
                    return "ERR|mkdirs failed: " + targetDir.getAbsolutePath();
                }
                File dst = new File(targetDir, safeDisplay);
                try (FileInputStream in = new FileInputStream(src);
                     OutputStream out = new FileOutputStream(dst)) {
                    byte[] buffer = new byte[131072];
                    int read;
                    while ((read = in.read(buffer)) != -1) {
                        out.write(buffer, 0, read);
                    }
                    out.flush();
                }
                MediaScannerConnection.scanFile(ctx.getApplicationContext(),
                        new String[]{dst.getAbsolutePath()}, new String[]{mimeType}, null);
                return "OK|" + displayRelPath + "|" + Uri.fromFile(dst).toString();
            } catch (Exception e) {
                Log.e(TAG, "saveToMediaStore(<Q) failed for " + safeDisplay, e);
                return "ERR|" + e.getClass().getSimpleName() + ": " + e.getMessage();
            }
        }

        ContentResolver resolver = ctx.getContentResolver();
        Uri primaryCollection = getSafeCollectionUri(collectionKind);
        Uri fallbackCollection = getFallbackCollectionUri(collectionKind);
        long nowSec = System.currentTimeMillis() / 1000L;

        String[] relPathCandidates = new String[]{
                publicRootDir + "/" + cleanSubDir + "/",
                publicRootDir + "/" + cleanSubDir
        };
        Uri[] collectionCandidates = (fallbackCollection != null && !fallbackCollection.equals(primaryCollection))
                ? new Uri[]{primaryCollection, fallbackCollection}
                : new Uri[]{primaryCollection};
        String[] mimeCandidates = (collectionKind == 0 && !"application/octet-stream".equals(mimeType))
                ? new String[]{mimeType, "application/octet-stream"}
                : new String[]{mimeType};

        Uri uri = null;
        String lastError = "MediaStore insert returned null";
        String usedMime = mimeType;

        outer:
        for (Uri col : collectionCandidates) {
            if (col == null) continue;
            for (String rel : relPathCandidates) {
                for (String m : mimeCandidates) {
                    ContentValues values = new ContentValues();
                    values.put(MediaStore.MediaColumns.DISPLAY_NAME, safeDisplay);
                    values.put(MediaStore.MediaColumns.MIME_TYPE, m);
                    values.put(MediaStore.MediaColumns.RELATIVE_PATH, rel);
                    values.put(MediaStore.MediaColumns.DATE_ADDED, nowSec);
                    values.put(MediaStore.MediaColumns.DATE_MODIFIED, nowSec);
                    values.put(MediaStore.MediaColumns.IS_PENDING, 1);
                    try {
                        uri = resolver.insert(col, values);
                        if (uri != null) {
                            usedMime = m;
                            break outer;
                        }
                        lastError = "insert returned null (" + col + ", " + rel + ", " + m + ")";
                    } catch (Exception e) {
                        lastError = e.getClass().getSimpleName() + ": " + e.getMessage();
                        Log.w(TAG, "insert attempt failed (" + col + ", " + rel + ", " + m + "): " + lastError);
                    }
                }
            }
        }

        if (uri == null) {
            Log.e(TAG, "saveToMediaStore all insert attempts failed for " + safeDisplay + ": " + lastError);
            return "ERR|" + lastError;
        }

        try {
            OutputStream rawOut = null;
            try {
                rawOut = resolver.openOutputStream(uri, "w");
            } catch (Exception ignored) {
                rawOut = resolver.openOutputStream(uri);
            }
            if (rawOut == null) {
                resolver.delete(uri, null, null);
                return "ERR|openOutputStream returned null for " + uri;
            }
            try (FileInputStream in = new FileInputStream(src);
                 OutputStream out = rawOut) {
                byte[] buffer = new byte[131072];
                int read;
                while ((read = in.read(buffer)) != -1) {
                    out.write(buffer, 0, read);
                }
                out.flush();
            }

            ContentValues done = new ContentValues();
            done.put(MediaStore.MediaColumns.IS_PENDING, 0);
            done.put(MediaStore.MediaColumns.DATE_MODIFIED, System.currentTimeMillis() / 1000L);
            resolver.update(uri, done, null, null);

            triggerMediaScanForUri(ctx, resolver, uri, usedMime);
            return "OK|" + displayRelPath + "|" + uri.toString();
        } catch (Exception e) {
            String err = e.getClass().getSimpleName() + ": " + e.getMessage();
            Log.e(TAG, "saveToMediaStore write failed for " + safeDisplay + ": " + err, e);
            try {
                resolver.delete(uri, null, null);
            } catch (Exception ignored) {
            }
            return "ERR|" + err;
        }
    }

    private static int exportFolderRecursive(Context ctx, File currentDir, String relSubDir, StringBuilder firstError) {
        File[] children = currentDir.listFiles();
        if (children == null) return 0;
        int count = 0;
        for (File f : children) {
            if (f.isDirectory()) {
                String nextSub = relSubDir + "/" + sanitizeFileName(f.getName());
                count += exportFolderRecursive(ctx, f, nextSub, firstError);
            } else if (f.isFile()) {
                String safeDisplay = sanitizeFileName(f.getName());
                String mimeType = guessMimeType(safeDisplay);
                String res = saveToMediaStoreDetailed(ctx, f.getAbsolutePath(), safeDisplay, mimeType,
                        0, Environment.DIRECTORY_DOWNLOADS, relSubDir);
                if (res.startsWith("OK|")) {
                    count++;
                } else if (firstError.length() == 0) {
                    firstError.append(res);
                }
            }
        }
        return count;
    }

    /**
     * Рекурсивно экспортирует принятую папку в публичный каталог "Download/WinDrop/<folderName>/...".
     * Возвращает "OK|<кол-во_файлов>" или "ERR|<причина>".
     */
    public static String exportFolderToPublicStorage(Context passedCtx, String folderPath, String folderName) {
        Context ctx = resolveContext(passedCtx);
        if (ctx == null) {
            return "ERR|Context is null";
        }
        if (folderPath == null || folderPath.isEmpty()) {
            return "ERR|Folder path is empty";
        }
        File root = new File(folderPath);
        if (!root.exists() || !root.isDirectory()) {
            Log.e(TAG, "exportFolderToPublicStorage: dir missing: " + folderPath);
            return "ERR|Folder missing: " + folderPath;
        }
        String safeFolder = sanitizeFileName((folderName != null && !folderName.isEmpty()) ? folderName : root.getName());
        StringBuilder firstError = new StringBuilder();
        int count = exportFolderRecursive(ctx, root, "WinDrop/" + safeFolder, firstError);
        if (count > 0) {
            return "OK|" + count;
        }
        return firstError.length() > 0 ? firstError.toString() : "ERR|No files exported";
    }

    public static int exportFolderToPublicDownloads(String folderPath, String folderName) {
        String res = exportFolderToPublicStorage(null, folderPath, folderName);
        if (res != null && res.startsWith("OK|")) {
            try {
                return Integer.parseInt(res.substring(3));
            } catch (Exception ignored) {
            }
        }
        return 0;
    }

    /**
     * Открывает указанную подпапку внутри Download/ (например "WinDrop" или "WinDrop/MyFolder")
     * в родном проводнике Android. При неудаче открывает системные «Загрузки».
     */
    public static boolean openPublicFolder(String relativeSubDir) {
        Context ctx = getAppContext();
        if (ctx == null) return false;

        String cleanSubDir = sanitizeRelativeSubDir(relativeSubDir);
        String docId = "primary:Download/" + cleanSubDir;
        Uri docUri = DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", docId);

        // 1. Стандартный Intent для родного проводника Android (DocumentsUI / Files / Мои файлы)
        try {
            Intent intent = new Intent(Intent.ACTION_VIEW);
            intent.setDataAndType(docUri, DocumentsContract.Document.MIME_TYPE_DIR);
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_GRANT_READ_URI_PERMISSION);
            ctx.startActivity(intent);
            return true;
        } catch (Exception e) {
            Log.w(TAG, "openPublicFolder(MIME_TYPE_DIR) failed for " + docId, e);
        }

        // 2. Fallback для некоторых OEM-проводников (MIUI/HyperOS/Samsung) через resource/folder
        try {
            File dir = new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS), cleanSubDir);
            Intent intent = new Intent(Intent.ACTION_VIEW);
            intent.setDataAndType(Uri.fromFile(dir), "resource/folder");
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            ctx.startActivity(intent);
            return true;
        } catch (Exception e) {
            Log.w(TAG, "openPublicFolder(resource/folder) failed for " + cleanSubDir, e);
        }

        // 3. Гарантированный fallback — системный экран «Загрузки»
        try {
            Intent intent = new Intent(DownloadManager.ACTION_VIEW_DOWNLOADS);
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            ctx.startActivity(intent);
            return true;
        } catch (Exception e) {
            Log.e(TAG, "openPublicFolder(ACTION_VIEW_DOWNLOADS) failed", e);
            return false;
        }
    }

    /**
     * Открывает папку Download/WinDrop в родном проводнике Android.
     */
    public static boolean openPublicDownloadsFolder() {
        return openPublicFolder("WinDrop");
    }

    /**
     * Создаёт надёжный FileProvider URI из локального файла (или копии content:// URI в кэше).
     * Работает на 100% прошивок Android 10–16 (включая Xiaomi/HyperOS/Samsung) для APK и любых файлов.
     */
    private static Uri resolveProviderUri(String pathOrUri, String fileName) {
        if (sInstance == null) return null;
        String safeName = sanitizeFileName(fileName);

        if (!pathOrUri.startsWith("content://")) {
            String localPath = pathOrUri.startsWith("file://")
                    ? Uri.parse(pathOrUri).getPath()
                    : pathOrUri;
            if (localPath == null) return null;
            File f = new File(localPath);
            if (!f.exists() || !f.isFile()) return null;
            try {
                return FileProvider.getUriForFile(sInstance, FILE_PROVIDER_AUTHORITY, f);
            } catch (IllegalArgumentException e) {
                // Файл вне путей FileProvider — копируем в cache/open_tmp
                try {
                    File tmpDir = new File(sInstance.getCacheDir(), "open_tmp");
                    tmpDir.mkdirs();
                    File tmp = new File(tmpDir, f.getName());
                    try (InputStream in = new FileInputStream(f);
                         OutputStream out = new FileOutputStream(tmp)) {
                        byte[] buf = new byte[131072];
                        int r;
                        while ((r = in.read(buf)) != -1) out.write(buf, 0, r);
                        out.flush();
                    }
                    return FileProvider.getUriForFile(sInstance, FILE_PROVIDER_AUTHORITY, tmp);
                } catch (Exception ignored) {
                    return null;
                }
            }
        }

        // Для content:// копируем в cache/open_tmp и отдаём через наш FileProvider
        // (критично для установки .apk и открытия файлов из MediaStore на MIUI/HyperOS/OneUI!)
        try {
            Uri srcUri = Uri.parse(pathOrUri);
            ContentResolver resolver = sInstance.getContentResolver();
            if (safeName.equals("file") || !safeName.contains(".")) {
                safeName = queryDisplayName(resolver, srcUri, safeName);
            }
            File tmpDir = new File(sInstance.getCacheDir(), "open_tmp");
            tmpDir.mkdirs();
            File tmp = new File(tmpDir, safeName);
            try (InputStream in = resolver.openInputStream(srcUri);
                 OutputStream out = new FileOutputStream(tmp)) {
                if (in == null) return srcUri;
                byte[] buf = new byte[131072];
                int r;
                while ((r = in.read(buf)) != -1) out.write(buf, 0, r);
                out.flush();
            }
            return FileProvider.getUriForFile(sInstance, FILE_PROVIDER_AUTHORITY, tmp);
        } catch (Exception e) {
            return Uri.parse(pathOrUri);
        }
    }

    /**
     * Открывает файл (content:// URI или локальный путь) на Android через FileProvider:
     * - для .apk проверяет REQUEST_INSTALL_PACKAGES и запускает системный установщик напрямую;
     * - для остальных файлов выдаёт FLAG_GRANT_READ_URI_PERMISSION + ClipData.
     */
    public static boolean openContentUri(String uriStr, String fileName) {
        if (sInstance == null || uriStr == null || uriStr.isEmpty()) {
            return false;
        }

        final String safeName = sanitizeFileName((fileName != null && !fileName.isEmpty()) ? fileName : uriStr);
        final Uri uri = resolveProviderUri(uriStr, safeName);
        if (uri == null) {
            return false;
        }

        String mimeType = guessMimeType(safeName);
        if ("application/octet-stream".equals(mimeType) || "*/*".equals(mimeType)) {
            try {
                String resolvedMime = sInstance.getContentResolver().getType(uri);
                if (resolvedMime != null && !resolvedMime.isEmpty()) {
                    mimeType = resolvedMime;
                }
            } catch (Exception ignored) {
            }
        }

        final boolean isApk = safeName.toLowerCase(Locale.ROOT).endsWith(".apk")
                || "application/vnd.android.package-archive".equalsIgnoreCase(mimeType);

        if (isApk) {
            try {
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                        && !sInstance.getPackageManager().canRequestPackageInstalls()) {
                    Intent permIntent = new Intent(
                            Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                            Uri.parse("package:" + sInstance.getPackageName()));
                    permIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    sInstance.startActivity(permIntent);
                    return true;
                }

                Intent installIntent = new Intent(Intent.ACTION_VIEW);
                installIntent.setDataAndType(uri, "application/vnd.android.package-archive");
                installIntent.setClipData(ClipData.newRawUri(safeName, uri));
                installIntent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
                sInstance.startActivity(installIntent);
                return true;
            } catch (Exception e) {
                try {
                    Intent fallbackInstall = new Intent(Intent.ACTION_INSTALL_PACKAGE);
                    fallbackInstall.setData(uri);
                    fallbackInstall.setClipData(ClipData.newRawUri(safeName, uri));
                    fallbackInstall.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
                    sInstance.startActivity(fallbackInstall);
                    return true;
                } catch (Exception ignored) {
                }
            }
        }

        try {
            Intent viewIntent = new Intent(Intent.ACTION_VIEW);
            viewIntent.setDataAndType(uri, mimeType);
            viewIntent.setClipData(ClipData.newRawUri(safeName, uri));
            viewIntent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            sInstance.startActivity(viewIntent);
            return true;
        } catch (ActivityNotFoundException ignored) {
        } catch (Exception ignored) {
        }

        try {
            Intent genericIntent = new Intent(Intent.ACTION_VIEW);
            genericIntent.setDataAndType(uri, "*/*");
            genericIntent.setClipData(ClipData.newRawUri(safeName, uri));
            genericIntent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);

            Intent chooser = Intent.createChooser(genericIntent, "Открыть файл");
            chooser.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            sInstance.startActivity(chooser);
            return true;
        } catch (Exception ignored) {
        }

        try {
            Intent downloadsIntent = new Intent(DownloadManager.ACTION_VIEW_DOWNLOADS);
            downloadsIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            sInstance.startActivity(downloadsIntent);
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    /**
     * Декодирует WebP / HEIC / AVIF / переименованные .jpg через нативный Android BitmapFactory
     * в PNG-байты для отображения в QML Image (UniversalImageProvider).
     */
    public static byte[] decodeImageToPngBytes(String filePath, int maxDim) {
        if (filePath == null || filePath.isEmpty()) return null;
        try {
            android.graphics.BitmapFactory.Options opts = new android.graphics.BitmapFactory.Options();
            opts.inJustDecodeBounds = true;
            android.graphics.BitmapFactory.decodeFile(filePath, opts);
            int w = opts.outWidth;
            int h = opts.outHeight;
            if (w <= 0 || h <= 0) return null;

            int sample = 1;
            int targetMax = maxDim > 0 ? maxDim : 1600;
            while ((w / sample) > targetMax * 2 || (h / sample) > targetMax * 2) {
                sample *= 2;
            }
            opts.inJustDecodeBounds = false;
            opts.inSampleSize = sample;

            android.graphics.Bitmap bmp = android.graphics.BitmapFactory.decodeFile(filePath, opts);
            if (bmp == null) return null;

            java.io.ByteArrayOutputStream baos = new java.io.ByteArrayOutputStream();
            bmp.compress(android.graphics.Bitmap.CompressFormat.PNG, 90, baos);
            bmp.recycle();
            return baos.toByteArray();
        } catch (Throwable t) {
            return null;
        }
    }
}
