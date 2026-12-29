<!-- build-doc-start -->
# Build Collabora Office

This is the Collabora Office macOS desktop app (`macos/`).

## Requirements

* Homebrew - install Homebrew from https://brew.sh/ to make getting all the dependencies easier.
* Node.js — needed for building the JavaScript parts in `browser/`. Install
  Node.js (20.x) by downloading the macOS `.pkg` from the `Prebuilt installer`
  tab at https://nodejs.org/en/download. It provides the `npm` and `node`
  commands.
* Install various build dependencies by running
    ```bash
    brew install automake autoconf libtool make gperf meson ninja pkg-conf
    ```
* Python 3 plus the `lxml` and `polib` modules, used by the Python build
  helpers:
    ```bash
    brew install python3
    /opt/homebrew/bin/pip3 install --break-system-packages lxml polib
    ```
    Modern pip (23+) treats the Homebrew Python environment as externally
    managed (PEP 668), so `--break-system-packages` is required; alternatively,
    install the two modules into a virtual environment.
* The Command Line Tools for Xcode:
    * `xcode-select --install`
    * Afterwards you might need to update them in System Settings > General > Software Update.

## Clone the monorepo

All the source code now lives in a single Gerrit monorepo; the former Collabora Office core is the `engine/` subdirectory of the `online` repo, so there is no separate repository to clone any more. Code review happens on [Gerrit](https://gerrit.collaboraoffice.com/), not GitHub pull requests; see the [first contribution guide](https://forum.collaboraonline.com/t/your-first-pull-request/41) for the full workflow.

For an anonymous read-only clone:
```bash
git clone https://gerrit.collaboraoffice.com/online collabora-office
cd collabora-office
```

If you have a Gerrit account and plan to push changes for review, clone over SSH instead:
```bash
git clone ssh://YOUR_USERNAME@gerrit.collaboraoffice.com:29418/online collabora-office
cd collabora-office
```

## Build the engine

Move into the `engine/` subdirectory of the monorepo and build the `main` branch with the following `autogen.input`.

If you want a localized (translated) user interface, also clone the translations repository into `engine/translations` from the top of the clone before building, and replace `--without-lang` with `--with-lang` (see the `autogen.input` below); the engine picks up the `.po` files from there:

```bash
git clone -b main https://gerrit.collaboraoffice.com/translations engine/translations
```

`autogen.input`:

    # See footnote [0]
    PKG_CONFIG=/opt/homebrew/bin/pkgconf
    # See footnote [1]
    GNUMAKE=gmake
    # Distro
    --with-distro=CPMacOS-LOKit
    --disable-mergelibs

    # Overrides for the debug builds
    --enable-debug
    #--enable-dbgutil

    --enable-werror
    --enable-symbols
    # For an en-US-only build (no localizations):
    --without-lang
    # For a localized UI, drop the line above and list the languages instead, e.g.:
    #--with-lang=de fr es

Save the above as `engine/autogen.input`, then run the build from within
`engine/`:

```bash
cd engine
./autogen.sh
make
cd ..
```

The first build takes a long time and downloads a number of third-party
tarballs. When it finishes, the built app bundle is under `engine/instdir/`.

## Build Collabora Office

### Configure

Run this from the top of the monorepo (one level up from `engine/`):

    ./autogen.sh && ./configure \
    --enable-macosapp \
    --enable-experimental \
    --with-app-name="Collabora Office" \
    --with-app-package-name=com.yourpackage.name \
    --with-vendor="Your Name"

POCO, zstd and libpng are built as part of the engine and taken from its
workdir, so they no longer need to be installed (via Homebrew or otherwise) or
passed on the configure line.

The engine you built in `engine/` is found by default, together with the app
bundle it produced in `engine/instdir/` (`CollaboraOffice.app` with the
`CPMacOS-LOKit` distro above). Add `--with-lo-builddir=/path/to/engine/builddir`
only when the engine was built in another directory.

### Build the JavaScript bits

Just run `make` from the terminal.

### Build the Desktop Edition

Open the `macos/coda/coda.xcodeproj` project in Xcode and choose `Build and Run current scheme`.
(Or run `make -C macos app`.)

That's it!

### Localize the app's own strings

The web editor is translated through `browser/po`, and the engine through its own
translations. The strings of the macOS shell itself, the storyboard menus and the strings in the
Swift sources, are translated on Weblate (the `collabora-office-macos-app` component) through
the gettext files in `macos/coda/coda/po/`.

* Mark a string in Swift code with `NSLocalizedString`. The key is the English text, as one
  literal on one line, and the comment tells the translators what the string is and what each
  placeholder stands for. Arguments go through `String(format:)` with positional specifiers,
  so a translation can reorder them:
  ```swift
  let title = NSLocalizedString("Account not opened", comment: "Title of the alert when a cloud account's address redirects elsewhere")
  let text = String(format: NSLocalizedString("%1$@ redirected to %2$@, so the account was not opened.", comment: "%1$@ is the account's address, %2$@ the address it redirected to"), accountOrigin, targetOrigin)
  ```
  A key built with string interpolation or concatenation cannot be extracted, and the app's
  name is passed as an argument, not as the `ProductName` placeholder of the storyboard.
* After adding or changing strings, run `make -C macos l10n`, which regenerates
  `Base.lproj/Main.strings` and `Base.lproj/Localizable.strings`, the `po/Main.pot` template,
  and merges the template into every `po/*.po`. Commit all of them together; Weblate picks the
  new strings up and, where the Qt app has the same English text, suggests its translation.
* The build turns the PO files into `<lang>.lproj/Main.strings` and
  `<lang>.lproj/Localizable.strings`, which the Xcode build copies into the bundle. The
  languages that ship are the ones in `engine/distro-configs/Langs.conf` that have a PO file;
  a new language is added on Weblate.
* To try a language, start the app with `-AppleLanguages '(de)'` as an argument.

## Managed configuration (MDM)

On a managed Mac, engine settings (macro security, trusted locations, autosave,
and so on) are deployed with a configuration profile whose `PayloadType` is the
app's bundle identifier, i.e. the `--with-app-package-name` value. The engine
reads those preferences through its `macosprefs` configuration layer; a setting
marked `Final` is locked for the user. The key format, a sample profile and a
`defaults write` recipe for trying it without an MDM are documented in
`engine/configmgr/README.md`, section "macOS Managed Preferences Layer".

The kit lists the layer in `CONFIGURATION_LAYERS` in `kit/SetupKitEnvironment.hpp`,
after the shipped defaults and before the user's own settings, which the engine
keeps in `user/registrymodifications.xcu` under the app's Application Support
directory. A managed value therefore overrides the shipped default and, when
marked `Final`, the user's own value too, and the affected options are read-only
in dialogs. Preferences are read once at startup: restart the app after
installing or changing a profile.

## Pre-built download

If you just want a pre-built macOS version instead of building locally, please use
the **TestFlight preview build**:
👉 https://testflight.apple.com/join/sbkwMzMt

## Footnotes

[0] Without PKG_CONFIG=... in autogen.input, our configure.ac gets a little confused and tries to build internal python, which is
    both unwanted, and will fail.

[1] by default, autogen.sh finds /usr/bin/make instead of the newer version of make that brew installs (brew calls it gmake),
    and complains that the version is too old.

<!-- build-doc-end -->
