# CODA Collab - Implementation Details

CODA opens a document from an integrator, such as Nextcloud, and edits
it locally, on CODA's engine. The user keeps working when the network
drops, for example on a train. The COOL server does not load or render
the document while it is edited locally, which takes that load off the
server.

This document covers the platform-specific details.

In a browser, the integrator's page holds an iframe and a form that targets it.
The form posts the WOPI source and the access token to the COOL server
(coolwsd), which answers with cool.html. That page then loads its scripts,
stylesheets and icons from coolwsd. global.js then opens the `/cool/ws`
WebSocket to talk to coolwsd.

In CODA, things happen a little differently. The details differ on each
platform, because each web engine offers different tools, and each is better
at some steps and worse at others.

- Intercept the HTTP POST request that the integrator's form sends
- Find the frame the form went into
- Stop the cool.html that coolwsd sends from running its scripts
- Ask coolwsd's `/hosting/capabilities` whether it supports local editing
- If it does not, post the form again and let cool.html from coolwsd run
- Otherwise inject scripts that load CODA's cool.html into the frame
- Load the scripts, stylesheets and icons from CODA's bundle
- Get the document bytes from coolwsd over `/cool/collab`
- Upload the document to coolwsd over `/cool/collab` on save
- When another user wants to edit collaboratively, upload and switch to cool.html from coolwsd
- Never lose changes, and tell the user in a dialog what went wrong

## How JavaScript talks to native code

Each web engine gives the page its own way to send a message to native code and get a reply.

WebKit, on the Mac, provides a script message handler. The js calls
`window.webkit.messageHandlers.lok.postMessage`, and native code can return a
reply to it.  WebView2, on Windows provides `window.chrome.webview.postMessage`,
and native code gets it as a `WebMessageReceived` event.

Qt WebEngine, on Linux provides `QWebChannel`, but that only reaches the main
frame, not the editor iframe. So the frame sends each message as a GET to
`coollocal://message`, a scheme that native code serves. A POST does not seem to
carry its body to the scheme handler, because of a QtWebengine bug, so we send
the message in the URL of a GET instead. Chromium takes a URL of up to 2 MiB, so
a long message goes as several requests.

In the other direction, native code runs JavaScript in the frame on all three.

## The native - JS bridge

Each platform's start-up code in `browser/js/global.js` wraps its transport in
one `send(kind, message)` function, which returns a promise of the reply.
`setUpRemoteBridge` then turns that function into `window.bridge`, so the rest
of the page calls the same methods on every platform: `writeRemoteDocFile`,
`readLocalDocBytes`, `getAllPrefs`, `useServerEditor` and the others. The
page's messages to the engine, sent with `window.postMobileMessage`, go over
the same transport.

## Opening and saving a remote document

The page downloads and uploads the document through coolwsd over
`/cool/collab`, and coolwsd talks WOPI to the integrator. When the server is
too old, or on a switch to collaborative editing, native code posts the kept
form again and cool.html from coolwsd runs in the frame.

## QtWebengine

### Js to Native

On Qt, we first tried to send messages over `QWebChannel`, but Qt gives a web
channel only to the main frame, not to an iframe. In the account window, the
main frame is the integrator's page, so a relay through it would pass every
message through the integrator. The frame also needs CODA's scripts and style
sheets, and coolwsd's content security policy allows them only from its own
origin. So we use `coollocal:`, a custom scheme that native code serves. Qt
lets a scheme skip the content security policy, so the frame loads CODA's
files from it and sends its messages to it.

### Native side implementation details

CODA's files are served on `coollocal://bundled/`, and the frame sends each
message as a `fetch` GET to `coollocal://message/`. Native code handles both in
a `QWebEngineUrlSchemeHandler`. The reply to a message goes back as the body of
the GET's response, and messages go one at a time, each after the reply to the
one before. Native code sends the engine's output into the frame with
`QWebEngineFrame::runJavaScript`.

### Finding the frame

`EditorFormInterceptor`, a `QWebEngineUrlRequestInterceptor`, sees the
integrator's POST into the editor iframe. Qt does not say which frame a request
loads into, so the interceptor redirects the POST to the same address with a
`#coda=<uuid>` fragment. A browser never sends the
fragment to the server, and the frame keeps it in its address. Native code
looks for the frame with that address every 50 ms, for up to 10 seconds.

### Stopping cool.html from coolwsd

Blocking coolwsd's requests does not stop its page. Chromium's preload
scanner fetches the scripts and style sheets that the HTML names before the
page runs, and a page can take them from the memory cache with no request at
all. So instead, a `QWebEngineScript` at `DocumentCreation`, on subframes, runs
`document.open(); document.close();` in a frame on `/cool.html`. Chromium
creates the frame's document when coolwsd's response headers arrive, so the
script empties it before the body is parsed, and none of coolwsd's scripts
run.

### Loading coda's files

Once native code finds the emptied frame, `putCodaPageIn` runs
`PUT_CODA_PAGE_IN_SCRIPT` in it with `runJavaScript`. The script sets
`window.codaRemotePage` with the access token, the address of CODA's files and
the address for messages, so CODA's scripts know they run in an editor frame.

The script fetches `cool-qt.html` from `coollocal://bundled/` and, at the same
time, asks coolwsd's `/hosting/capabilities` whether it supports local
editing. If it does, the script replaces the frame's emptied document with
CODA's page. Moved script elements never run, so it takes the scripts out
and adds them again from `coollocal://bundled/`, with `async` off so they
run in order. CODA's start waits for the `load` event, which already fired
when the frame was emptied, so the script fires it again once CODA's last
script has loaded.

If coolwsd does not support local editing, the script sends a `serverEditor`
message instead. Native code then posts the kept form into the frame again,
with `#coda-server` in the address. The emptying script leaves a frame with
that fragment alone, so cool.html from coolwsd runs as in a browser. A switch
to collaborative editing takes the same path.

## WebKit, on the Mac

### JS to native

WebKit can serve a custom scheme with a `WKURLSchemeHandler`, as Qt does, but
coolwsd's content security policy would still refuse scripts from it. Letting a
scheme skip the policy needs WebKit's private API, which we avoid. So native
code puts CODA's cool.html into the frame as text, and runs CODA's JS with
`evaluateJavaScript`. That JS runs in a `WKContentWorld` named "coda", and the
message handlers exist only in that world. Any other JS in the frame runs in
WebKit's default world, where the message handlers do not exist, so it cannot
call native code.

### Native side implementation details

The JS side posts every message to `window.webkit.messageHandlers.lok`, with
the kind in front of the text. Native code takes it with the reply variant of
`WKScriptMessageHandlerWithReply`, which WebKit calls for each message in turn,
and answers through its reply handler. WebKit provides the information about
which frame sent each message, in `WKScriptMessage.frameInfo`, so native code
refuses any message that is not from the editor frame. The engine's output goes
into the frame with `evaluateJavaScript`, in the "coda" world.

### Finding the frame

WebKit tells native code which frame a navigation is for, so
`decideFrameNavigation` sees the integrator's POST and keeps the form and its
address. WebKit does not say when an iframe has loaded, so each frame sends a
`frameLoaded` message to native code once its document has loaded. Native
code compares the frame's request address with the address of the kept POST,
and puts CODA's cool.html in only when they match.

### Stopping cool.html from coolwsd

Before the POST goes out, a `WKContentRuleList` blocks scripts, style sheets,
images, fonts and "other" from coolwsd. WebKit checks these rules before it
looks in its caches, so the preload scanner and the memory cache load nothing
either. A second rule lets the users' avatars from `/cool/collab/avatar`
through. Fetches and WebSockets stay open, for `/cool/collab`.

### Loading CODA's files

The capabilities check and the fallback to cool.html from coolwsd are the same
as on Qt. On the fallback, native code also lifts the rules that block
coolwsd's files.

`putCodaPageIn` reads `cool.html` from the app bundle and passes it to a
script with `callAsyncJavaScript`. The script replaces the frame's document
with CODA's cool.html, without its scripts and style sheets, and returns their
paths.

Native code then builds each style sheet in the frame as a `CSSStyleSheet` and
sets `document.adoptedStyleSheets`, as coolwsd's policy refuses a `<style>`
element. Images named in the CSS become `data:` URLs, which the policy
allows. Each script runs as its own program with `evaluateJavaScript`, in the
order of `cool.html`. `DOMContentLoaded` and `load` fired before CODA's
scripts ran, so native code fires both again after the last one.

## WebView2, on Windows

### JS to native

WebView2 lets native code answer an http or https request itself, through its
`WebResourceRequested` event. Native code injects a script into the frame that
fetches CODA's cool.html from `/coollocal/bundled/` on coolwsd's origin, and
points its scripts and style sheets there too, such as
`https://<coolwsd>/coollocal/bundled/global.js`. These requests never reach
coolwsd: native code catches them and answers from CODA's files. To coolwsd's
content security policy they come from coolwsd's own origin, so it lets them
load.

### Native side implementation details

The JS side posts each message with `chrome.webview.postMessage`, and native
code takes it on the frame's `WebMessageReceived`, after checking the frame's
id and origin. WebView2 has no built-in reply, so a message that needs one
carries an id, and native code answers with `PostWebMessageAsJson`. The
engine's output goes into the frame with the frame's `ExecuteScript`.

### Finding the frame

We watch every request with `WebResourceRequested`, also those from iframes,
and look at the ones whose address has `/cool.html` or `/coollocal/bundled/` in
it. When the integrator posts its form to `/cool.html`, we keep the form and let
the request go on to coolwsd. WebView2 does not say which frame a request is
for, so we watch each frame as it is created (`FrameCreated`) and note where it
goes (`NavigationStarting`). When a navigation completes, the frame whose
address is the same as that of the kept form is the editor frame, once we have
checked in it that its `location.origin` is the form's origin.

### Stopping cool.html from coolwsd

We add the same emptying script as on Qt, with
`AddScriptToExecuteOnDocumentCreated`. WebView2 adds it asynchronously, so we
load the integrator's site only after WebView2 confirms the script is in.

### Loading CODA's files

We run a script in the frame (`fillEditorFrame`) that fetches CODA's cool.html
from `/coollocal/bundled/`, replaces the emptied document and adds the scripts
again, as on Qt. We answer those requests (`serveBundledFile`) only for an
origin that has an editor frame, from CODA's `cool` folder, with
`Cache-Control: no-store`. WebView2's memory cache is out of
`WebResourceRequested`'s sight, so a cached file would get past that check.

# TODO

## Network reconnects
## Task workers
## Security: the checks in place
## Performance
## Unsaved edits when the frame closes
## A new access token
## The fallback to cool.html from coolwsd on Windows
