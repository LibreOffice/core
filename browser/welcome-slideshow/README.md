# Welcome slideshow

The slideshow that Collabora Office shows at the first start and after an
update, and from Help > Latest Updates. Every desktop app build bundles it as
`welcome/welcome-slideshow.odp`, translated at build time from `po/` with the
introdocs tooling (`../introdocs/create_l10n_intro_docs.py`). `welcome.svg` is
shown while the slideshow loads. A debug build does not start it by itself,
only from Help > Latest Updates.

The translations are maintained on Weblate (project collabora-online,
component welcome-presentation).

## Adding strings

Prefix every translatable paragraph in `welcome-slideshow.odp` with "_", for
example "_This looks beautiful", one marker per paragraph (see
`../introdocs/l10n_odf.py` for the rules). Then update the template and the
translations:

    browser/introdocs/update_pot_and_pos.sh browser/welcome-slideshow

`make check-introdocs` in `browser/` verifies that the template is current.

## Background videos

Each slide has a master page of its own, named after the slide, with a looping,
muted video that covers the page, as Impress's Background Video command makes
it. The videos are stored in the ODP as `Media/writer.mp4`, `calc.mp4`,
`impress.mp4` and `draw.mp4`. The colour of each slide is on its master page and
not on the slide, because a slide with a background of its own shows that
background in place of the video. To replace a video, open the slide in Impress
and choose the new file with the Background Video command. While a slide is
edited, Impress shows the background colour in place of the video.

The Calc slide enters with a morph transition, the others with a shape wipe. The
icon of the Calc slide sits lower and further right, so the Writer icon moves into
its place. Both icons are named "!!icon", which makes the morph pair them although
their pictures differ.
