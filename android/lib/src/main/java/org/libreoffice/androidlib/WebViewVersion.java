/* -*- Mode: Java; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

package org.libreoffice.androidlib;

import android.content.Context;
import android.content.pm.PackageInfo;
import android.util.Log;
import android.webkit.WebSettings;
import android.webkit.WebView;

import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * The Chromium version of the system WebView, which runs the document UI.
 *
 * The version of the WebView package itself cannot be used: some vendors ship their own WebView
 * with their own version numbering (e.g. com.huawei.webview 12.1.2.326 is Chromium 92), so the
 * Chromium major version is taken from the WebView's user agent instead.
 */
public final class WebViewVersion {
    private static final String TAG = "WebViewVersion";
    private static final Pattern CHROME_VERSION = Pattern.compile("Chrome/(\\d+)\\.");

    /** Chromium major version of the WebView, or 0 when it cannot be determined. */
    public final int chromiumMajor;
    /** Package providing the WebView, or null when it cannot be determined. */
    public final PackageInfo provider;

    private WebViewVersion(int chromiumMajor, PackageInfo provider) {
        this.chromiumMajor = chromiumMajor;
        this.provider = provider;
    }

    public static WebViewVersion detect(Context context) {
        int major = 0;
        PackageInfo provider = null;
        try {
            provider = WebView.getCurrentWebViewPackage();
            String userAgent = WebSettings.getDefaultUserAgent(context);
            Matcher matcher = CHROME_VERSION.matcher(userAgent);
            if (matcher.find())
                major = Integer.parseInt(matcher.group(1));
            else
                Log.w(TAG, "No Chrome version in the WebView user agent: " + userAgent);
        } catch (RuntimeException e) {
            // e.g. no WebView installed at all
            Log.w(TAG, "Cannot get the WebView user agent", e);
        }
        return new WebViewVersion(major, provider);
    }

    /** False only when the version is known and older than what the document UI supports. */
    public boolean isSupported() {
        return chromiumMajor == 0 || chromiumMajor >= BuildConfig.MIN_WEBVIEW_VERSION;
    }

    /** User visible name of the WebView, falling back to its package name. */
    public String providerLabel(Context context) {
        if (provider == null)
            return "WebView";
        if (provider.applicationInfo != null) {
            CharSequence label = provider.applicationInfo.loadLabel(context.getPackageManager());
            if (label != null && label.length() > 0)
                return label.toString();
        }
        return provider.packageName;
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
