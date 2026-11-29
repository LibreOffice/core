/* -*- tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
package org.libreoffice.androidlib;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebView;
import android.webkit.WebViewClient;

import androidx.annotation.Nullable;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Objects;

/**
 * Used to capture HTTP requests from mobile so we can use web requests without hosting a server
 *
 * Analogous to iOS's CoolURLSchemeHandler
 */
public class COWebViewClient extends WebViewClient {
    private MobileSocket mobileSocket;

    /** The number of the document the page shows, 0 before the document is opened. */
    private volatile int mDocumentId = 0;

    public COWebViewClient() {
        super();
        mobileSocket = new MobileSocket();
    }

    public static WebResourceResponse response(int code, String reasonPhrase, InputStream data, Map<String, String> headers) {
        return new WebResourceResponse(
                null,
                null,
                code,
                reasonPhrase,
                headers,
                data
        );
    }
    public static WebResourceResponse response(int code, String reasonPhrase, InputStream data, long length) {
        Map<String, String> headers = new HashMap<>();
        headers.put("Access-Control-Allow-Origin", "null"); // Yes, the origin really is 'null' for 'file:' origins
        headers.put("Content-Length", Long.toString(length));

        return response(code, reasonPhrase, data, headers);
    }
    public static WebResourceResponse response(int code, String reasonPhrase, InputStream data) {
        Map<String, String> headers = new HashMap<>();
        headers.put("Access-Control-Allow-Origin", "null"); // Yes, the origin really is 'null' for 'file:' origins

        return response(code, reasonPhrase, data, headers);
    }
    public static WebResourceResponse response(int code, String reasonPhrase) {
        ByteArrayInputStream data = new ByteArrayInputStream(new byte[0]);

        return response(code, reasonPhrase, data, 0);
    }

    @Nullable
    @Override
    public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest request) {
        if (!Objects.equals(request.getUrl().getScheme(), "cool")) {
            return super.shouldInterceptRequest(view, request);
        }

        String path = request.getUrl().getPath();
        if (Objects.equals(path, "/cool/media")) {
            return handleMediaRequest(request);
        } else if (path != null && path.startsWith("/cool/asset/")) {
            return handleAssetRequest(view, request);
        } else if (path != null && path.startsWith("/cool/mobilesocket/")) {
            return handleMobileSocketRequest(request);
        } else {
            return response(404, "Not Found");
        }
    }

    /** The type of a file of the page that handleAssetRequest() serves, null for other files. */
    private static String assetMimeType(String path) {
        if (path.endsWith(".css"))
            return "text/css";
        if (path.endsWith(".svg"))
            return "image/svg+xml";
        if (path.endsWith(".png"))
            return "image/png";
        return null;
    }

    /**
     * A stylesheet next to the page, or an image it uses, for the :has() polyfill on WebViews before
     * Chromium 105. A page from file:// may not read the rules of its stylesheets, but it may read
     * those it loads from here with CORS. Like the AssetsPathHandler of
     * androidx.webkit.WebViewAssetLoader, for the stylesheets of the page and their images only.
     */
    private WebResourceResponse handleAssetRequest(WebView view, WebResourceRequest request) {
        // this'll be something like [ 'cool', 'asset', 'images', 'lc_save.svg' ]
        List<String> segments = request.getUrl().getPathSegments();
        if (segments.size() < 3)
            return response(404, "Not Found");

        List<String> names = segments.subList(2, segments.size());
        // Stay inside dist/. The segments are decoded, so %2F or %5C in the URL may put a separator
        // inside one of them.
        for (String name : names) {
            if (name.isEmpty() || name.equals(".") || name.equals("..") || name.contains("/")
                || name.contains("\\"))
                return response(404, "Not Found");
        }
        String path = String.join("/", names);
        String mimeType = assetMimeType(path);
        if (mimeType == null)
            return response(404, "Not Found");

        InputStream data;
        try {
            // the page is file:///android_asset/dist/cool.html
            data = view.getContext().getAssets().open("dist/" + path);
        } catch (IOException e) {
            return response(404, "Not Found");
        }
        Map<String, String> headers = new HashMap<>();
        headers.put("Access-Control-Allow-Origin", "null"); // Yes, the origin really is 'null' for 'file:' origins
        return new WebResourceResponse(mimeType, mimeType.startsWith("text/") ? "UTF-8" : null,
                200, "OK", headers, data);
    }

    private WebResourceResponse handleMediaRequest(WebResourceRequest request) {
        String tag = request.getUrl().getQueryParameter("Tag");

        if (tag == null) {
            return response(404, "Not Found");
        }

        String mediaPath = getEmbeddedMediaPath(mDocumentId, tag);

        if (mediaPath.isEmpty()) {
            return response(404, "Not Found");
        }

        File media = new File(mediaPath);

        if (!media.exists()) {
            return response(404, "Not Found");
        }

        FileInputStream data;
        try {
            data = new FileInputStream(media);
        } catch (FileNotFoundException e) {
            throw new RuntimeException(e);
        }

        return response(200, "OK", data, media.length());
    }

    private WebResourceResponse handleMobileSocketRequest(WebResourceRequest request) {
        // this'll be something like [ 'cool', 'mobilesocket', 'cool', 'wopipath', 'ws', 'ws', command, 'open', id ]
        List<String> path = request.getUrl().getPathSegments();

        if (path.size() < 7) {
            return response(400, "Bad Request");
        }

        if (path.get(6).equals("open")) {
            return mobileSocket.open();
        }

        // Anything except open can just be treated as "write". In the Android app we can't send data in "write"s anyway...
        return mobileSocket.write();
    }

    public MobileSocket getMobileSocket() {
        return mobileSocket;
    }

    public void setDocumentId(int documentId) {
        mDocumentId = documentId;
    }

    private native String getEmbeddedMediaPath(int documentId, String tag);
}
