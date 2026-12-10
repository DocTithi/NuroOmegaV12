package com.sabrinatithi.nuroomega;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import java.io.File;
import java.io.FileNotFoundException;

public class EngineProvider extends ContentProvider {
    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        String nativeDir = getContext().getApplicationInfo().nativeLibraryDir;
        String requested = (uri != null && uri.getLastPathSegment() != null)
                ? uri.getLastPathSegment()
                : "libnuro_omega_v12.so";
        File engineFile = new File(nativeDir, requested);
        if (!engineFile.exists()) {
            engineFile = new File(nativeDir, "libnuro_omega_v12.so");
        }
        if (!engineFile.exists()) {
            throw new FileNotFoundException("Engine binary not found: " + engineFile.getAbsolutePath());
        }
        return ParcelFileDescriptor.open(engineFile, ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs, String sortOrder) {
        return null;
    }

    @Override
    public String getType(Uri uri) {
        return "application/octet-stream";
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        return null;
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) {
        return 0;
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
        return 0;
    }
}
