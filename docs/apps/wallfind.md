# Wallpaper Finder

Shows a random e-ink wallpaper from a few free wallpaper sites. SAVE keeps it
as a sleep screen; NEXT shows another. Asked for on 2026-12-15, after the SD
plugin that listed wallpapers gave pictures the reader could not open.

## What it does

Opening the app asks for Wi-Fi, then picks one of the sources that are on,
fetches that site's list, keeps five of its pictures at random, and shows one
of them across the whole screen in four greys. A bar along the bottom has four
cells:

| Cell | Key | What it does |
| --- | --- | --- |
| BACK | Back | Leaves. The device restarts to the home screen, as after Weather, to give the Wi-Fi memory back. |
| SOURCES | Left side key | The list of sites, each ON or OFF. Tap a row (or move with the side keys and press Confirm) to turn it over. |
| NEXT | the other side keys | Another picture: the next of the five kept from a site, or a new list when a site's five are used. |
| SAVE | Confirm | Copies the picture into `/sleep/` on the card. |

The line over the cells says where the picture came from (`From einkwall.ink`),
or what SAVE did.

## The sources

All four are on to begin with. Which are on is kept in
`/.crosspoint/wallfind/sources.cfg`, one `name=1` or `name=0` a line.

| Source | What the app reads | What it downloads |
| --- | --- | --- |
| E-InkWall (einkwall.ink) | `data/wallpapers.json`, the list the site's own pages load, about 360 KB | the black-and-white category's PNG and JPEG pictures; its WebP ones are passed over |
| EinkDeck (einkdeck.com) | ten random public pictures from its image list | each through the site's image host at 480x800 as a JPEG, about 50 KB, rather than the 3 MB original |
| EinkDashboard (einkdashboard.com) | the `e-ink-wallpaper` page | the full JPEG behind each gallery and evergreen thumbnail (`-240.webp` becomes `.jpg`) |
| ReaderBackdrops (readerbackdrop.com) | the home page's picture pages, then one picture page | the full picture named in that page's `contentUrl` |

ReaderBackdrops' download button goes through `/api/`, which the site's
`robots.txt` asks robots to stay out of, so the app reads the picture pages a
browser would show instead.

A site that answers with nothing usable is not asked again until the app is
opened again or the site is turned off and on. NEXT tries up to eight pictures
before it gives up and says so.

## Turning a picture into a sleep screen

A picture is downloaded to `/.crosspoint/wallfind/`, checked by its first bytes
(PNG or JPEG; anything else, WebP included, is passed over), and turned into a
480x800 four-grey BMP by the converters the reader uses for book covers: cropped
to fill the screen, dithered. Pictures larger than 2048x3072 are passed over,
as covers are. A PNG with transparency is drawn on white, the paper's colour;
this changed in `lib/PngToBmpConverter` for every PNG the reader converts,
covers included, which used to come out black where they were clear.

SAVE copies that BMP to `/sleep/<site>-<name>.bmp`. The sleep screen setting
called Custom shows a random picture from `/sleep/` each time the device sleeps.
If the sleep screen was Dark, Light or Blank, which show none of them, SAVE sets
it to Custom and says so. Any other setting is left alone. A `/sleep.bmp` at the
root of the card is shown instead of the folder; SAVE says that too.

## Privacy

Nothing is fetched until the app is opened, and nothing in the background. The
app sends no account, no identifier and no cookies: each request is a plain
HTTPS GET for a list or a picture, the same a browser would send for the page.
The four sites are other people's; turn off any you would rather not reach.

## The code

| File | |
| --- | --- |
| `src/apps_local/wallfind/WallFindCore.{h,cpp}` | each site's list reader, the five kept per site, the saved file's name, the sources file. No device code; tested on the host. |
| `src/apps_local/wallfind/WallFindActivity.{h,cpp}` | Wi-Fi, downloads, conversion, the screen. |
| `host-tests/wallfind/run.sh` | the list readers against cut-down copies of each site's answer, fed whole and a byte at a time. |

The directory is `wallfind`, not `wallpapers`: CrossPlay's Wallpapers app, a
different thing removed in December 2026, is kept out by `host-tests/forkguard`.
