package org.reg2;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

// The player's own copy of GTA2 into the game folder: a file (the freeware's GTA2INSTALLER.exe, a .zip, .7z or .iso) or
// an installed folder, picked with the system's file picker. Android gives the app a stream, not a path: the pick is
// copied into the app's cache first, then setup/ reads it as it does on a computer (port_Prepare), and the copy goes.
public class ImportActivity extends Activity {
    private static final int PICK_FILE = 1;
    private static final int PICK_FOLDER = 2;
    // The 2004 freeware, as the setup on a computer offers it (setup/setup.cpp).
    private static final String FREEWARE_URL = "https://archive.org/details/gta2_rockstar-classics";

    private final Handler mHandler = new Handler(Looper.getMainLooper());
    private TextView mText;
    private TextView mStatus;
    private ProgressBar mProgress;
    private Button mFile, mFolder, mFreeware, mPlay, mCancel;
    private volatile boolean mCancelled;
    private Thread mJob;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        LinearLayout column = new LinearLayout(this);
        column.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(24);
        column.setPadding(pad, pad, pad, pad);
        column.setGravity(Gravity.CENTER_HORIZONTAL);

        TextView title = new TextView(this);
        title.setText(R.string.app_name);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 28);
        column.addView(title);
        mText = new TextView(this);
        mText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        mText.setPadding(0, dp(12), 0, dp(12));
        column.addView(mText);

        mFile = button(column, R.string.import_file, v -> pickFile());
        mFolder = button(column, R.string.import_folder, v -> pickFolder());
        mFreeware = button(column, R.string.import_freeware,
                v -> startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(FREEWARE_URL))));
        mPlay = button(column, R.string.import_play, v -> play());

        mProgress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        mProgress.setMax(1000);
        column.addView(mProgress, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        mStatus = new TextView(this);
        mStatus.setPadding(0, dp(8), 0, dp(8));
        column.addView(mStatus);
        mCancel = button(column, android.R.string.cancel, v -> cancel());

        ScrollView scroll = new ScrollView(this);
        // Clear of the status and navigation bars, which an app is drawn under from Android 15.
        scroll.setFitsSystemWindows(true);
        scroll.addView(column);
        setContentView(scroll);
        org.libsdl.app.SDL.setContext(this);
        showState(null);
    }

    private int dp(int v) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics());
    }

    private Button button(LinearLayout parent, int text, View.OnClickListener onClick) {
        Button b = new Button(this);
        b.setText(text);
        b.setOnClickListener(onClick);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(6);
        parent.addView(b, lp);
        return b;
    }

    // The game folder's state, and the last attempt's error if any.
    private void showState(String error) {
        boolean busy = mJob != null;
        int[] check = GameImport.nativeCheck(GameFolder.dir(this).getAbsolutePath());
        boolean complete = check != null && check[0] == 0;
        StringBuilder text = new StringBuilder();
        if (error != null) {
            text.append(error).append("\n\n");
        }
        if (!complete) {
            text.append(getString(R.string.import_needed));
        } else {
            text.append(getString(R.string.import_installed));
            if (check[1] < check[2]) {
                text.append("\n\n").append(getString(R.string.import_no_music, check[1], check[2]));
            }
        }
        mText.setText(text);
        mFile.setEnabled(!busy);
        mFolder.setEnabled(!busy);
        mFreeware.setVisibility(complete ? View.GONE : View.VISIBLE);
        mPlay.setVisibility(complete && !busy ? View.VISIBLE : View.GONE);
        mProgress.setVisibility(busy ? View.VISIBLE : View.GONE);
        mStatus.setVisibility(busy ? View.VISIBLE : View.GONE);
        mCancel.setVisibility(busy ? View.VISIBLE : View.GONE);
    }

    private void pickFile() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        startActivityForResult(intent, PICK_FILE);
    }

    private void pickFolder() {
        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK_FOLDER);
    }

    private void play() {
        startActivity(new Intent(this, GameActivity.class));
        finish();
    }

    private void cancel() {
        mCancelled = true;
        GameImport.nativeCancel();
        mStatus.setText(R.string.import_cancelling);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null || data.getData() == null || mJob != null) {
            return;
        }
        final Uri uri = data.getData();
        final boolean folder = requestCode == PICK_FOLDER;
        mCancelled = false;
        mJob = new Thread(() -> run(uri, folder), "reG2 import");
        showState(null);
        mJob.start();
        mHandler.post(mPoll);
    }

    // While the copy into the game folder runs, its progress from setup/.
    private final Runnable mPoll = new Runnable() {
        @Override
        public void run() {
            if (mJob == null) {
                return;
            }
            if (mCopying == 0) {
                mProgress.setProgress((int) (GameImport.nativeProgress() * 1000));
                mStatus.setText(GameImport.nativeStatus());
            }
            mHandler.postDelayed(this, 200);
        }
    };

    // While the pick is copied into the cache: its bytes so far, out of mCopyTotal (0 if unknown).
    private volatile int mCopying;
    private volatile long mCopied, mCopyTotal;

    private void run(Uri uri, boolean folder) {
        File stage = new File(getCacheDir(), "import");
        deleteTree(stage);
        String error;
        try {
            stage.mkdirs();
            mCopied = 0;
            mCopyTotal = 0;
            mCopying = 1;
            File source;
            if (folder) {
                source = new File(stage, "folder");
                mCopyTotal = treeSize(uri, DocumentsContract.getTreeDocumentId(uri));
                copyTree(uri, DocumentsContract.getTreeDocumentId(uri), source);
            } else {
                String name = displayName(uri);
                source = new File(stage, name != null ? name.replace('/', '_') : "gta2");
                mCopyTotal = size(uri);
                copyFile(uri, source);
            }
            mCopying = 0;
            error = mCancelled ? getString(R.string.import_cancelled)
                    : GameImport.nativePrepare(GameFolder.dir(this).getAbsolutePath(), source.getAbsolutePath());
        } catch (IOException | RuntimeException e) {
            error = mCancelled ? getString(R.string.import_cancelled) : getString(R.string.import_read_error, e.getMessage());
        }
        mCopying = 0;
        deleteTree(stage);
        final String result = error;
        mHandler.post(() -> {
            mJob = null;
            if (result == null && GameFolder.hasGameData(this)) {
                showState(null);
                play();
            } else {
                showState(result);
            }
        });
    }

    private void progressCopy() {
        mHandler.post(() -> {
            if (mJob == null || mCopying == 0) {
                return;
            }
            mProgress.setProgress(mCopyTotal > 0 ? (int) (mCopied * 1000 / mCopyTotal) : 0);
            mStatus.setText(getString(R.string.import_reading, mCopied >> 20, mCopyTotal >> 20));
        });
    }

    private String displayName(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            return c != null && c.moveToFirst() ? c.getString(0) : null;
        }
    }

    private long size(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] {OpenableColumns.SIZE}, null, null, null)) {
            return c != null && c.moveToFirst() && !c.isNull(0) ? c.getLong(0) : 0;
        }
    }

    private void copyFile(Uri uri, File to) throws IOException {
        byte[] buffer = new byte[1 << 20];
        long lastShown = 0;
        try (InputStream in = getContentResolver().openInputStream(uri); OutputStream out = new FileOutputStream(to)) {
            if (in == null) {
                throw new IOException(uri.toString());
            }
            for (int n; (n = in.read(buffer)) > 0;) {
                if (mCancelled) {
                    throw new IOException("cancelled");
                }
                out.write(buffer, 0, n);
                mCopied += n;
                if (mCopied - lastShown >= (4 << 20)) {
                    lastShown = mCopied;
                    progressCopy();
                }
            }
        }
    }

    private static final String[] CHILD_COLUMNS = {DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE,
            DocumentsContract.Document.COLUMN_SIZE};

    private Cursor children(Uri tree, String documentId) {
        ContentResolver resolver = getContentResolver();
        return resolver.query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, documentId), CHILD_COLUMNS, null, null, null);
    }

    private long treeSize(Uri tree, String documentId) {
        long total = 0;
        try (Cursor c = children(tree, documentId)) {
            while (c != null && c.moveToNext()) {
                boolean dir = DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2));
                total += dir ? treeSize(tree, c.getString(0)) : (c.isNull(3) ? 0 : c.getLong(3));
            }
        }
        return total;
    }

    private void copyTree(Uri tree, String documentId, File to) throws IOException {
        to.mkdirs();
        try (Cursor c = children(tree, documentId)) {
            while (c != null && c.moveToNext()) {
                String id = c.getString(0);
                String name = c.getString(1).replace('/', '_');
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2))) {
                    copyTree(tree, id, new File(to, name));
                } else {
                    copyFile(DocumentsContract.buildDocumentUriUsingTree(tree, id), new File(to, name));
                }
            }
        }
    }

    private static void deleteTree(File f) {
        File[] files = f.listFiles();
        if (files != null) {
            for (File child : files) {
                deleteTree(child);
            }
        }
        f.delete();
    }

    @Override
    protected void onDestroy() {
        if (mJob != null) {
            cancel();
        }
        mHandler.removeCallbacksAndMessages(null);
        org.libsdl.app.SDL.setContext(null);
        super.onDestroy();
    }
}
