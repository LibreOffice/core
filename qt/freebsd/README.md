# FreeBSD port

`editors/collabora-office` is the FreeBSD port of the Collabora Office desktop
app, kept here as a ports overlay until it is in the FreeBSD ports tree. It
builds the engine and the Qt app from one release source tarball, with the
engine configured through `engine/distro-configs/CPFreeBSDQt.conf`.
Everything the ports tree carries is taken from packages, fonts included; the
few engine externals it still builds are listed in `DISTFILES` and fetched from
their upstream sites. The build itself runs without network access, as
poudriere requires; the browser build installs its npm packages from the
shrinkpack in `browser/node_shrinkpack`.

## Release source tarball

The port builds `collabora-office-<version>.tar.xz`, made from the release tag
with `scripts/make-source-tarball.sh`. The tarball is the monorepo tree at the
tag plus the translations repository, which carries the same tag, at
`engine/translations`. Run it from a checkout that has the translations cloned
there:

```sh
scripts/make-source-tarball.sh coda-26.04.4.1-1 /tmp/out
```

The tag's product prefix is dropped for the version, so the example gives
`collabora-office-26.04.4.1-1.tar.xz`, and the port's `DISTVERSION` is
`26.04.4.1-1`. Publish the tarball under
`https://pkgs.collaboraoffice.com/downloads/collabora-office/src/`, the
`MASTER_SITES` entry the port fetches from.

## Branding

The app is Collabora Office, so the build applies the CODA theme from
`browser/branding` in the source tarball by itself: an app build without the
server gets it by default, release or debug, see `browser/branding/README.md`.
The theme's CSS and images land in the browser bundle, the welcome slideshow is
part of the product and the widget theme comes with the engine. Nothing is
fetched for the branding.

## Fonts

The engine is built with `--without-fonts`, so the package ships none of the
bundled fonts. The families they covered come from ports packages listed as
`RUN_DEPENDS`, the way the LibreOffice port does it.

## Using the overlay

The directory is laid out as a ports overlay, so it works next to a normal
ports tree without being copied into it. With a ports tree at `/usr/ports`:

```sh
cd qt/freebsd/editors/collabora-office
make makesum                     # after any change to DISTFILES or DISTVERSION
make stage
make makeplist > pkg-plist       # then review the header line
make package
```

Pass `PORTSDIR=/path/to/ports` when the tree is elsewhere. For a clean package
build, point poudriere at the overlay:

```sh
poudriere bulk -j 151amd64 -p default -O /path/to/online/qt/freebsd editors/collabora-office
```

To test a tarball that is not published yet, put it into
`${DISTDIR}/collabora-office/` by hand; fetch skips files that are already
there, and `makesum` records their checksums. Override the version on the
command line, `make DISTVERSION=26.04.4-test1 ...`, when the tarball is not a
release. Two more things worth knowing for local tests outside poudriere:

- `make stage` installs missing run-time dependencies from source, which
  needs root; pass `NO_DEPENDS=yes` to skip that when the build tools are
  already installed. Packages built that way only record the dependencies
  that happen to be installed, so judge the dependency list from a poudriere
  build.
- `check-plist` and `package` read the temporary packing list generated
  during `stage`. After changing `pkg-plist`, run `make generate-plist` before
  them, and remove `work/.package_done.*` to rebuild the package.

## Layout of the installed package

- `bin/coda-qt`, the app, plus the desktop file, icons, metainfo and Qt
  translations from the app's `make install`.
- `share/coolwsd/browser/dist`, the web user interface the app shows, with the
  CODA theme applied.
- `lib/collaboraoffice`, the engine installation the app points at through
  `--with-lo-path`, produced by the engine's `distro-pack-install`, with the
  `online` theme definition added.

## Keeping it current

- **Release.** Set `DISTVERSION` to the new version, publish the tarball, run
  `makesum`.
- **Externals.** After a change to `engine/download.lst`, regenerate the
  tarball list from an engine tree configured with `--with-distro=CPFreeBSDQt`
  with
  `gmake -f config_host.mk -f Makefile.fetch BUILDDIR=$PWD gb_Side=host fetch-names`
  (the top-level makefile leaves the fetch rules out when fetching is
  disabled, as the distro-config does) and update `ENGINE_SRC_TARBALLS` and
  the other `DISTFILES` entries, then run `makesum`. Every external comes from
  our own mirror now, the opens___.ttf font and POCO included.
- **Ports libraries.** The `LIB_DEPENDS` entries use the versioned library
  names the ports packages install, so a major bump of a port such as
  liborcus needs the entry updated.

## Releasing

`RELEASE.md` next to this file describes the release process end to end: the
FreeBSD concepts a reader without background needs, the one-time setup of a
submission machine with poudriere, the first submission to the FreeBSD ports
tree, and the routine for later releases.

## Not done yet

- `distinfo` is generated once the first release tarball is published;
  `pkg-plist` was last updated from a poudriere run on a test tarball of
  co-26.04 in November 2026 and needs updating whenever the installed file set
  changes, from the check-plist output of a poudriere run or with
  `makeplist`.
- Submission to the FreeBSD ports tree as `editors/collabora-office`, with
  releng@collaboraoffice.com as maintainer.
