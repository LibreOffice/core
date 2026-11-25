m4_dnl -*- Mode: HTML -*-x
m4_changequote([,])m4_dnl
m4_dnl# m4_foreachq(x, `item_1, item_2, ..., item_n', stmt)
m4_dnl# quoted list, alternate improved version
m4_define([m4_foreachq],[m4_ifelse([$2],[],[],[m4_pushdef([$1])_$0([$1],[$3],[],$2)m4_popdef([$1])])])m4_dnl
m4_define([_m4_foreachq],[m4_ifelse([$#],[3],[],[m4_define([$1],[$4])$2[]$0([$1],[$2],m4_shift(m4_shift(m4_shift($@))))])])m4_dnl
m4_define(_YEAR_,m4_esyscmd(date +%Y|tr -d '\n'))m4_dnl
m4_dnl------------------------------------------------------------------------
m4_dnl# Define APP as true for a page that an app loads from file://, rather than one coolwsd serves
m4_define([APP],[])m4_dnl
m4_ifelse(IOSAPP,[true],[m4_define([APP],[true])])m4_dnl
m4_ifelse(MACOSAPP,[true],[m4_define([APP],[true])])m4_dnl
m4_ifelse(WINDOWSAPP,[true],[m4_define([APP],[true])])m4_dnl
m4_ifelse(ANDROIDAPP,[true],[m4_define([APP],[true])])m4_dnl
m4_ifelse(QTAPP,[true],[m4_define([APP],[true])])m4_dnl
m4_dnl
m4_dnl# FIXME: This is temporary and not what we actually eventually want.
m4_dnl# What we really want is not a separate HTML file (produced with M4 conditionals on the below
m4_dnl# EMSCRIPTENAPP) for a "WASM app". What we want is that the same cool.html page adapts on demand to
m4_dnl# instead run locally using WASM, if the connection to the COOL server breaks. (And then
m4_dnl# re-connects to the COOL server when possible.)
m4_dnl
m4_ifelse(EMSCRIPTENAPP,[true],[m4_define([APP],[true])])m4_dnl
m4_dnl------------------------------------------------------------------------
<!DOCTYPE html>
m4_ifelse(IOSAPP,[true],
<!-- Related to issue #5841: the iOS app sets the base text direction via the "dir" parameter -->
<html dir="" data-app-type="mobile"><head><meta http-equiv="Content-Type" content="text/html; charset=UTF-8" data-theme="%UI_THEME%">
,
<html %UI_RTL_SETTINGS%m4_ifelse(APP,[],[%DARK_THEME_ATTR%],[ data-app-type="mobile"]) %CLOSE_BUTTON_ENABLED_ATTR%><head><meta http-equiv="Content-Type" content="text/html; charset=UTF-8">
)m4_dnl
<!--
  SPDX-License-Identifier: MPL-2.0

  Copyright the Collabora Office contributors.
  Copyright Collabora Productivity Limited.

  This Source Code Form is subject to the terms of the Mozilla Public
  License, v. 2.0. If a copy of the MPL was not distributed with this
  file, You can obtain one at http://mozilla.org/MPL/2.0/.
-->
m4_ifelse(APP, [true],
[<title>MOBILEAPPNAME</title>],
[<title>Online Editor</title>])
<meta charset="utf-8">
m4_dnl# coolwsd sends the Content-Security-Policy as a header with the page it serves. An app loads
m4_dnl# the page from a local file, so the policy is in this meta tag. It comes before every script
m4_dnl# and stylesheet, because a meta policy covers only what follows it. The Android app loads
m4_dnl# stylesheets from cool: on WebViews without :has(), see js/polyfills-android.js.
m4_ifelse(APP, [true], [m4_ifelse(EMSCRIPTENAPP, [true], [],
[<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'self' file: m4_ifelse(QTAPP, [true], [qrc: ])'unsafe-eval'; style-src 'self' file:m4_ifelse(ANDROIDAPP, [true], [ cool:]); font-src 'self' file:; img-src 'self' file: data: blob: cool: https://www.collaboraoffice.com/; media-src 'self' file: blob: cool:m4_ifelse(WINDOWSAPP, [true], [ https://coda-media.invalid]); connect-src 'self' file: cool: https: wss:; frame-src 'self' file: blob: https:; object-src 'none'">
])])m4_dnl
m4_dnl# The apps apply the loading screen theme with this script. It goes here, at the top of
m4_dnl# <head>, for two reasons: it has to run before the stylesheets below so that the very
m4_dnl# first paint is already in the right palette, and it has to come before the hidden
m4_dnl# <input> elements, which are not allowed in <head> and close it, so that anything after
m4_dnl# them lands in <body> and only runs once the page has painted. It is a file of its own
m4_dnl# because the Content-Security-Policy above allows no inline script, and it follows that
m4_dnl# meta tag, which covers only what comes after it.
m4_ifelse(APP, [true], [<script src="app-dark-theme.js"></script>
])m4_dnl
m4_ifelse(APP, [true],
[
  <meta name="viewport" content="width=device-width, initial-scale=1, minimum-scale=1, maximum-scale=1, user-scalable=no, interactive-widget=resizes-content">
],
[
  %BROWSER_VIEWPORT%
]
)
<meta name="previewImg" content="data:image/svg+xml;base64,PHN2ZyB4bWxucz0naHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmcnIHZpZXdCb3g9JzAgMCAyMDAgMjAwJz4KICAgPGNpcmNsZSB0cmFuc2Zvcm09J3JvdGF0ZSgwKScgdHJhbnNmb3JtLW9yaWdpbj0nY2VudGVyJyBmaWxsPSdub25lJyBzdHJva2U9JyNCNkI2QjYnIHN0cm9rZS13aWR0aD0nMTUnIHN0cm9rZS1saW5lY2FwPSdyb3VuZCcgc3Ryb2tlLWRhc2hhcnJheT0nMjMwIDEwMDAnIHN0cm9rZS1kYXNob2Zmc2V0PScwJyBjeD0nMTAwJyBjeT0nMTAwJyByPSc3MCc+CiAgICAgPGFuaW1hdGVUcmFuc2Zvcm0KICAgICAgICAgYXR0cmlidXRlTmFtZT0ndHJhbnNmb3JtJwogICAgICAgICB0eXBlPSdyb3RhdGUnCiAgICAgICAgIGZyb209JzAnCiAgICAgICAgIHRvPSczNjAnCiAgICAgICAgIGR1cj0nMicKICAgICAgICAgcmVwZWF0Q291bnQ9J2luZGVmaW5pdGUnPgogICAgICA8L2FuaW1hdGVUcmFuc2Zvcm0+CiAgIDwvY2lyY2xlPgo8L3N2Zz4=">
<meta name="previewSmile" content="data:image/svg+xml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIGhlaWdodD0iMjRweCIgdmlld0JveD0iMCAtOTYwIDk2MCA5NjAiIHdpZHRoPSIyNHB4IiBmaWxsPSIjNWY2MzY4Ij48cGF0aCBkPSJtNDI0LTI5NiAyODItMjgyLTU2LTU2LTIyNiAyMjYtMTE0LTExNC01NiA1NiAxNzAgMTcwWm01NiAyMTZxLTgzIDAtMTU2LTMxLjVUMTk3LTE5N3EtNTQtNTQtODUuNS0xMjdUODAtNDgwcTAtODMgMzEuNS0xNTZUMTk3LTc2M3E1NC01NCAxMjctODUuNVQ0ODAtODgwcTgzIDAgMTU2IDMxLjVUNzYzLTc2M3E1NCA1NCA4NS41IDEyN1Q4ODAtNDgwcTAgODMtMzEuNSAxNTZUNzYzLTE5N3EtNTQgNTQtMTI3IDg1LjVUNDgwLTgwWm0wLTgwcTEzNCAwIDIyNy05M3Q5My0yMjdxMC0xMzQtOTMtMjI3dC0yMjctOTNxLTEzNCAwLTIyNyA5M3QtOTMgMjI3cTAgMTM0IDkzIDIyN3QyMjcgOTNabTAtMzIwWiIvPjwvc3ZnPg==">

m4_ifelse(APP, [true],
[
  <input type="hidden" id="init-app-type" value="mobile" />
  <input type="hidden" id="init-help-file" value="m4_syscmd([cat ]HELP_HTML[ | sed 's/"/\&quot;/g'])" />
  <input type="hidden" id="init-product-branding-url" value="INFO_URL" />
],
[
  <input type="hidden" id="init-welcome-url" value="%WELCOME_URL%" />
  <input type="hidden" id="init-feedback-url" value="%FEEDBACK_URL%" />
  <input type="hidden" id="init-accessibility-statement-url" value="%ACCESSIBILITY_STATEMENT_URL%" />
  <input type="hidden" id="init-buy-product-url" value="%BUYPRODUCT_URL%" />
  <input type="hidden" id="init-app-type" value="browser" />
  <input type="hidden" id="init-css-vars" value="<!--%CSS_VARIABLES%-->" />
  <input type="hidden" id="init-product-branding-url" value="%PRODUCT_BRANDING_URL%" />
  <input type="hidden" id="init-product-branding-name" value="%PRODUCT_BRANDING_NAME%" />
  <input type="hidden" id="init-logo-url" value="%LOGO_URL%" />
]
)

<input type="hidden" id="init-uri-prefix" value="m4_ifelse(APP, [], [%SERVICE_ROOT%/browser/%VERSION%/])" />
<input type="hidden" id="init-branding-name" value="%BRANDING_THEME%" />

m4_dnl# A data block is no script, so the Content-Security-Policy allows it.
<script type="application/json" id="init-uno-shortcuts">m4_syscmd([cat ]m4_defn([UNO_SHORTCUTS]))</script>

m4_dnl# For use in conditionals in JS:
m4_ifelse(IOSAPP, [true], [<input type="hidden" id="init-mobile-app-os-type" value="IOS" />])
m4_ifelse(MACOSAPP, [true], [<input type="hidden" id="init-mobile-app-os-type" value="MACOS" />])
m4_ifelse(WINDOWSAPP, [true], [<input type="hidden" id="init-mobile-app-os-type" value="WINDOWS" />])
m4_ifelse(ANDROIDAPP, [true], [<input type="hidden" id="init-mobile-app-os-type" value="ANDROID" />])
m4_ifelse(EMSCRIPTENAPP, [true], [<input type="hidden" id="init-mobile-app-os-type" value="EMSCRIPTEN" />])
m4_ifelse(QTAPP, [true], [<input type="hidden" id="init-mobile-app-os-type" value="QT" />])

m4_ifelse(EMSCRIPTENAPP, [true], [<script type="text/javascript" src="online.js"></script>])
m4_ifelse(QTAPP, [true], [<script type="text/javascript" src="qrc:///qtwebchannel/qwebchannel.js"></script>])

m4_ifelse(BUNDLE,[],
  <!-- Using individual CSS files -->
  m4_foreachq([fileCSS],[COOL_CSS],[<link rel="stylesheet" href="][m4_ifelse(APP,[],[%SERVICE_ROOT%/browser/%VERSION%/])][fileCSS" />
]),
[<link rel="stylesheet" href="][m4_ifelse(APP,[],[%SERVICE_ROOT%/browser/%VERSION%/])][bundle.css" />])
m4_dnl
m4_dnl Add branding.css for apps, or the placeholder for server processing
m4_ifelse(APP, [true], [<link rel="stylesheet" href="m4_ifelse(IOSAPP, [true], [Branding/])branding.css" />],
  [<!--%BRANDING_CSS%--> <!-- add your logo here -->])
m4_dnl
m4_dnl Handle localization. App pages take their strings from l10n-all.js instead of maps,
m4_dnl whose entries only resolve when coolwsd serves them.
m4_ifelse(APP,[true],[],
  [<link rel="localizations" href="%SERVICE_ROOT%/browser/%VERSION%/l10n/localizations.json" type="application/vnd.oftn.l10n+json"/>
   <link rel="localizations" href="%SERVICE_ROOT%/browser/%VERSION%/l10n/help-localizations.json" type="application/vnd.oftn.l10n+json"/>
   <link rel="localizations" href="%SERVICE_ROOT%/browser/%VERSION%/l10n/uno-localizations.json" type="application/vnd.oftn.l10n+json"/>]
)m4_dnl
m4_dnl# In the browser the loading screen theme is applied server-side: coolwsd fills in the
m4_dnl# %DARK_THEME_ATTR% attribute on <html> and this placeholder. The apps apply it with
m4_dnl# app-dark-theme.js, at the top of <head> above.
m4_ifelse(APP, [true], [], [<!--%DARK_THEME_CSS%-->])
</head>

  <body[]m4_ifelse(QTAPP, [true], [ class="qt-app"])>
    <!--The "controls" div holds map controls such as the Zoom button and
        it's separated from the map in order to have the controls on the top
        of the page all the time.

        The "document-container" div is the actual display of the document, is
        what the user sees and it should be no larger than the screen size.

        The "map" div is the actual document and it has the document's size
        and width, this being inside the smaller "document-container" will
        cause the content to overflow, creating scrollbars -->

    <dialog id="content-keeper">
      <nav class="main-nav" role="navigation">
        <!-- Mobile menu toggle button (hamburger/x icon) -->
        <input id="main-menu-state" type="checkbox" tabindex="-1" aria-hidden="true" />
        <ul id="main-menu" class="sm sm-simple lo-menu readonly"></ul>
        <div id="document-titlebar">
          <div class="document-title">
            <label class="visuallyhidden" for="document-name-input">Document name</label>
            <input id="document-name-input" type="text" spellcheck="false" disabled="true" />
            <span id="document-last-saved" hidden></span>
            <div class="loading-bar-container">
              <div id="document-name-input-loading-bar"></div>
            </div>
            <progress id="document-name-input-progress-bar" class="progress-bar" value="0" max="99"></progress>
          </div>
        </div>

        <div id="userListHeader">
          <div id="followingChipBackground">
            <div id="followingChip"></div>
          </div>
          <div id="userListSummaryBackground"><button id="userListSummaryButton"></button></div>
        </div>
        <div id="viewMode">
        </div>
        <div id="closebuttonwrapperseparator"></div>
        <div id="closebuttonwrapper">
          <button class="closebuttonimage" id="closebutton" accesskey="ZC"></button>
        </div>
      </nav>

m4_ifelse(PREVIEW, [true],
    [],
    [
      <div id="toolbar-wrapper" role="toolbar" aria-orientation="horizontal">
          <div id="toolbar-row" class="toolbar-row">
            <div id="toolbar-logo"></div>
            <div id="toolbar-mobile-back" class="editmode-off"></div>
            <div class="jsdialog ui-spacer"></div>
            <div id="toolbar-up"></div>
            <div id="toolbar-hamburger">
              <label class="main-menu-btn" for="main-menu-state" id="main-menu-btn" role="button" tabindex="0">
                <span class="main-menu-btn-icon" id="main-menu-btn-icon"></span>
              </label>
            </div>
          </div>
        <div id="formulabar-row" class="hidden">
          <div id="addressInput"></div>
          <div id="formulabar"></div>
        </div>
        <progress id="mobile-progress-bar" class="progress-bar" value="0" max="99"></progress>
      </div>

      <input id="insertgraphic" aria-hidden="true" type="file" accept="image/*" tabindex="-1">
      <input id="insertmultimedia" aria-hidden="true" type="file" accept="audio/*, video/*" tabindex="-1">
      <input id="selectbackground" aria-hidden="true" type="file" accept="image/*" tabindex="-1">
      <input id="videobackground" aria-hidden="true" type="file" accept="video/*" tabindex="-1">
      <input id="comparedocuments" aria-hidden="true" type="file" accept="application/*" tabindex="-1">
      <input id="filepicker" aria-hidden="true" type="file" tabindex="-1">
    ]
)
    </dialog>

    <div id="main-document-content">
      <nav id="navigation-sidebar">
        <div id="presentation-controls-wrapper" class="readonly">
          <div id="slide-sorter"></div>
          <div id="presentation-toolbar"></div>
        </div>
        <div id="navigator-dock-wrapper">
          <div id="navigator-panel" class="sidebar-panel"></div>
        </div>
        <div id="quickfind-dock-wrapper">
          <div id="quickfind-panel" class="sidebar-panel"></div>
        </div>
      </nav>
      <div id="slide-import-dock-wrapper">
        <div id="slide-import-panel"></div>
      </div>
      <div id="navigator-floating-icon"></div>
      <div id="document-and-notes">
        <div id="document-container" class="readonly" dir="ltr">
          <div id="map"></div>
        </div>
        <div id="notespanel-dock-wrapper">
          <div id="notespanel-splitter" role="separator" aria-orientation="horizontal"></div>
          <div id="notespanel-container"></div>
        </div>
      </div>
      <div id="sidebar-dock-wrapper">
        <div id="sidebar-panel" class="sidebar-panel"></div>
      </div>
      <div id="aichat-dock-wrapper">
        <div id="aichat-panel"></div>
      </div>
    </div>

m4_ifelse(PREVIEW, [true],
    [],
    [
    <div id="spreadsheet-toolbar" class="hidden"></div>

    <div id="mobile-edit-button">
      <div id="mobile-edit-button-image"></div>
    </div>

    <div id="toolbar-down"></div>
    <div id="toolbar-search"></div>
    <div id="mobile-wizard">
      <div id="mobile-wizard-tabs"></div>
      <table id="mobile-wizard-titlebar" class="mobile-wizard-titlebar" width="100%">
        <tr>
          <td id="mobile-wizard-back" class="mobile-wizard-back"></td>
          <td id="mobile-wizard-title" class="mobile-wizard-title ui-widget"></td>
        </tr>
      </table>
      <div id="mobile-wizard-content"></div>
    </div>

    <!-- Remove if you don't want the About dialog -->
    <dialog>
      <div id="about-dialog" tabIndex="0">
        <div id="about-dialog-header">
          <fig id="integrator-logo"></fig>
          <h1 id="product-name">Collabora Office</h1>
        </div>
        <hr/>
        <div id="about-dialog-container">
          <div id="about-dialog-logos">
            <fig id="product-logo"></fig>
          </div>
          <div id="about-dialog-info-container">
            <div id="about-dialog-info">
            </div>
          </div>
        </div>
      </div>
    </dialog>
]
)

    <div id="snackbar-live-region" class="visuallyhidden" role="status" aria-live="polite" aria-atomic="true"></div>
    <div id="user-list-live-region" class="visuallyhidden" role="status" aria-live="polite" aria-atomic="true"></div>

m4_ifelse(APP, [true],
     [
      <input type="hidden" id="initial-variables"
      m4_ifelse(EMSCRIPTENAPP, [true],
        [
          data-access-token='%ACCESS_TOKEN%'
          data-access-token-ttl='%ACCESS_TOKEN_TTL%'
          data-no-auth-header='%NO_AUTH_HEADER%'
          data-access-header='%ACCESS_HEADER%'
        ]
      )
      data-mobile-app-name='MOBILEAPPNAME'
      data-copyright-year='_YEAR_'
      data-enable-experimental-features='ENABLE_EXPERIMENTAL'
      data-vendor='VENDOR'
      />
      ],
     [
      <input type="hidden" id="initial-variables"
      data-access-header = "%ACCESS_HEADER%"
      data-access-token = "%ACCESS_TOKEN%"
      data-access-token-ttl = "%ACCESS_TOKEN_TTL%"
      data-ai-ethical-rating-message = "%AI_ETHICAL_RATING_MESSAGE%"
      data-ai-first-use-notice = "%AI_FIRST_USE_NOTICE%"
      data-show-ai-sidebar = "%SHOW_AI_SIDEBAR%"
      data-show-ai-notebookbar = "%SHOW_AI_NOTEBOOKBAR%"
      data-allow-update-notification = "%ENABLE_UPDATE_NOTIFICATION%"
      data-auto-show-feedback = "%AUTO_SHOW_FEEDBACK%"
      data-auto-show-welcome = "%AUTO_SHOW_WELCOME%"
      data-canvas-slideshow-enabled = "%CANVAS_SLIDESHOW_ENABLED%"
      data-check-file-info-override = "%CHECK_FILE_INFO_OVERRIDE%"
      data-cool-logging = "%BROWSER_LOGGING%"
      data-coolwsd-version = "%COOLWSD_VERSION%"
      m4_ifelse(PREVIEW, [true],
        [
          data-cool-preview = "true"
        ]
      )
      data-copyright-year = _YEAR_
      data-translation-enabled = "%TRANSLATION_ENABLED%"
      data-default-zoom = "%DEFAULT_ZOOM%"
      data-document-signing-enabled = "%DOCUMENT_SIGNING_ENABLED%"
      data-enable-accessibility = "%ENABLE_ACCESSIBILITY%"
      data-enable-debug = "%ENABLE_DEBUG%"
      data-enable-experimental-features = "%EXPERIMENTAL_FEATURES%"
      data-enable-macros-execution = "%ENABLE_MACROS_EXECUTION%"
      data-enable-onboarding-tour = "%ENABLE_ONBOARDING_TOUR%"
      data-enable-welcome-message = "%ENABLE_WELCOME_MSG%"
      data-extra-export-formats = "%EXTRA_EXPORT_FORMATS%"
      data-frame-ancestors = "%FRAME_ANCESTORS%"
      data-hexify-url = "%HEXIFY_URL%"
      data-hide-legacy-script-warning = "%HIDE_LEGACY_SCRIPT_WARNING%"
      data-host = "%HOST%"
      data-idle-timeout-secs = "%IDLE_TIMEOUT_SECS%"
      data-indirection-url = "%INDIRECTION_URL%"
      data-min-saved-message-timeout-secs = "%MIN_SAVED_MESSAGE_TIMEOUT_SECS%";
      data-no-auth-header = "%NO_AUTH_HEADER%"
      data-out-of-focus-timeout-secs = "%OUT_OF_FOCUS_TIMEOUT_SECS%"
      data-post-message-origin-ext = "%POSTMESSAGE_ORIGIN%"
      data-protocol-debug = "%PROTOCOL_DEBUG%"
      data-relay-origin = "%RELAY_ORIGIN%"
      data-remote-links-enabled = "%REMOTE_LINKS_ENABLED%"
      data-saved-ui-state = "%SAVED_UI_STATE%"
      data-service-root = "%SERVICE_ROOT%"
      data-smart-zoom = "%SMART_ZOOM%"
      data-socket-proxy = "%SOCKET_PROXY%"
      data-statusbar-save-indicator = "%STATUSBAR_SAVE_INDICATOR%"
      data-ui-defaults = "%UI_DEFAULTS%"
      data-use-integration-theme = "%USE_INTEGRATION_THEME%"
      data-user-interface-mode = "%USER_INTERFACE_MODE%"
      data-vendor = "VENDOR"
      data-version-path = "%VERSION%"
      data-view-mode-switching = "%VIEW_MODE_SWITCHING%"
      data-wasm-enabled = "%WASM_ENABLED%"
      data-wopi-host-id = "%WOPI_HOST_ID%"
      data-wopi-setting-base-url = "%WOPI_SETTING_BASE_URL%"
      data-zotero-enabled = "%ZOTERO_ENABLED%"
      />
    ])

m4_dnl The branding script declares the branded product name and URL globals. In app builds it
m4_dnl runs before initialization.js, which then sets the name to APP_NAME, the app's only name. When
m4_dnl the qt app shares browser/dist with a server built from the same tree, branding.js is the
m4_dnl server's and the app loads branding-app.js.
m4_ifelse(APP, [true], [<script src="m4_ifelse(IOSAPP, [true], [Branding/])m4_ifelse(BRANDING_APP_JS, [true], [branding-app.js], [branding.js])"></script>])

m4_ifelse(APP,[true],
  m4_ifelse(BUNDLE, [], m4_foreachq([fileJS], [m4_include(INITIALIZATION_JS.m4)], [<script src="fileJS"></script>]), [<script src="initialization.js"></script>]),
  m4_ifelse(BUNDLE, [], m4_foreachq([fileJS], [m4_include(INITIALIZATION_JS.m4)],
        [<script src="%SERVICE_ROOT%/browser/%VERSION%/fileJS"></script>
        ]), [<script src="%SERVICE_ROOT%/browser/%VERSION%/initialization.js"></script>
        ])
)m4_dnl

m4_dnl Templates manifest (loaded as JS to avoid CORS issues with file:// protocol):
m4_ifelse(APP, [true],
  [<script type="text/javascript" src="templates/templates.js"></script>],
  [<script type="text/javascript" src="%SERVICE_ROOT%/browser/%VERSION%/templates/templates.js"></script>]
)

m4_ifelse(APP, [true],
  [<script type="text/javascript" src="introdocs/introdocs.js"></script>])

m4_ifelse(APP,[true],
  <!-- This is for a mobile app so the script files are in the same folder -->
  m4_ifelse(QTAPP, [true], [<script src="l10n-all.js" defer></script>])
  m4_ifelse(BUNDLE, [], m4_foreachq([fileJS], [m4_include(COOL_JS.m4)], [<script src="fileJS" defer></script>]), [<script src="bundle.js" defer></script>]),
  m4_ifelse(BUNDLE, [], m4_foreachq([fileJS], [m4_include(COOL_JS.m4)],
        [<script src="%SERVICE_ROOT%/browser/%VERSION%/fileJS" defer></script>
        ]), [<script src="%SERVICE_ROOT%/browser/%VERSION%/bundle.js" defer></script>
        ])
)m4_dnl

m4_ifelse(APP, [], [<!--%BRANDING_JS%--> <!-- logo onclick handler -->])
</body></html>
