# Developing NetCE

How to build, test and change NetCE. [README.md](README.md) explains how to use it, and [TODO.md](TODO.md) lists ideas.

## Build

You need the [CE C/C++ Toolchain](https://ce-programming.github.io/toolchain/), with `cedev-config` on your `PATH`. You also need `lwip.zip` from the [lwIP-CE 4.0.4 release](https://github.com/cagscalclabs/lwip-ce/releases/tag/v4.0.4). Unpack it in this folder, which creates `lwip/`. Git ignores that folder.

```bash
make
```

The output is `bin/NETCE.8xp`. The Makefile sets the program name, icon (`icon.png`), compression, link-time optimization and the archived flag. It also stops with an error if NetCE needs more RAM at launch than `MAX_PROGRAM_RAM`.

## Test

`tests/test_state.c` checks tabs, history, bookmarks, saving and key handling on a PC, with `fileioc` and `keypadc` replaced by stubs. It needs `gcc`, not the calculator toolchain:

```bash
mkdir -p obj && gcc -Wall -Wextra -g -fsanitize=address,undefined -Duint24_t=uint32_t -Itests/stub -Isrc tests/test_state.c src/browser_state.c src/input.c src/themes.c src/page.c src/url.c -lm -o obj/test_state && obj/test_state
```

`tests/test_web.c` checks addresses, HTTP, HTML, line wrapping, images and page loading, with lwIP-CE replaced by a stub that gives scripted answers:

```bash
mkdir -p obj && gcc -Wall -Wextra -g -fsanitize=address,undefined -Duint24_t=uint32_t -Itests/stub -Isrc tests/test_web.c src/browser_state.c src/web.c src/page.c src/images.c src/html.c src/http.c src/url.c src/unpack.c -o obj/test_web && obj/test_web
```

`tests/test_installer.c` checks what the app installer writes and erases, on simulated flash memory, and when it refuses:

```bash
mkdir -p obj && gcc -Wall -Wextra -g -fsanitize=address,undefined -Duint24_t=uint32_t -Itests/stub -Iinstaller/src tests/test_installer.c -o obj/test_installer && obj/test_installer
```

`python3 tests/test_helper.py` tests the helper, and Chrome if it is installed. `python3 tests/test_page.py` tests `tools/page.js` and `tools/layout.js`, and needs Chrome.

## Install a build

As a program: send `bin/NETCE.8xp`, and `lib/clibs.8xg` if the CE C libraries are missing, then run `NETCE`. It needs about 100 KB of free RAM.

As an app: `make app` builds it into `bin/app/`. Send all files in there and run `NETCEINS`. To update, first delete `NETCE` under `2ND` `MEM` > `2` > `Apps`. The app runs from the archive, so it needs about 31 KB of free RAM, but it draws a little slower. The program and the app share their tabs, bookmarks and theme.

`make bundle` puts the app, the libraries and lwIP-CE into `bin/NETCE.b84`. If you publish it, include the licenses in `lib/`.

`installer/` comes from [app_tools](https://github.com/CE-Programming/app_tools) by CE-Programming, commit `0fb268f`. The names in its `makefile` are changed, and `main.c` has more checks before it writes: only the installer's own AppVars may be in the space of the app, and the part of a sector that it shares with the last app must be blank.

`lib/clibs.8xg` is the unmodified [v15.0 release](https://github.com/CE-Programming/libraries/releases/tag/v15.0) from CE-Programming, matching the toolchain version used to build NetCE. Its source is in the [toolchain repository](https://github.com/CE-Programming/toolchain/tree/v15.0). The license files from both repositories are in `lib/`.

## Publish a release

1. Run `make`, `make bundle` and all tests above. `make bundle` builds the app too.
2. Install `bin/NETCE.b84` on a calculator and try it.
3. Commit the source together with `bin/`, which Git tracks except for the bundle, and push `main`.
4. Tag that commit, for example with `git tag -a v1.4 -m "NetCE 1.4"`, and push the tag.
5. Create the GitHub release from the tag. Attach `bin/NETCE.b84`, `LICENSE` and the three license files in `lib/`.
6. In the notes, say whether the helper changed, because then users must update the source code on the computer too.
7. Download the files again and compare them with yours.

## Internet access without the helper

NetCE is built for lwIP-CE 4.0.4, whose [documentation](https://cagscalclabs.github.io/lwip-ce/getting-started.html) covers other connections, such as an ESP32 Wi-Fi bridge. NetCE uses the helper only on the bridge's network, where the gateway is `10.84.0.1`. If the helper isn't running, the calculator loads pages itself:

- `https://` sites need TLS 1.3 and must wait about 45 seconds for the calculator. In December 2026, sites such as chatgpt.com, tiplanet.org and example.com hung up after 15 seconds, which shows as `(16:3534)`. The calculator's clock must be right, because certificates have dates.
- Some valid sites are refused as "not trusted". lwIP-CE 4.0.4 accepts a site only if the issuer of the last certificate it sends is in `lwIPCERT`. Sites that also send a cross-signed root fail if the older root behind it is missing.
- The code after a secure connection error, as in `(2:1461)`, is the file number from lwIP-CE's `logging.h` and the line in that file.
- The program does not react to keys during parts of a secure connection's setup.

After `--setup`, the calculator reaches only the helper, not the internet. To use lwIP-CE's bridge without the helper, first run `sudo systemctl stop netce-network`. `web_helper.py --no-bridge` runs only the helper, and `--no-chrome` loads every page without scripts.

`--log` prints after each transfer how many packets were sent again, how long NetCE's window was full, which means that the calculator was busy, and how the data arrived over time. It needs Linux.

## Limits

| Item | Maximum | Constant |
|---|---|---|
| Tabs | 10 | `MAX_TABS` |
| Bookmarks | 10 | `MAX_BOOKMARKS` |
| History entries per tab | 6 | `MAX_HISTORY` |
| URL buffer | 128 bytes, including terminator | `MAX_URL_LEN` |
| Title buffer | 32 bytes, including terminator | `MAX_TITLE_LEN` |
| Text and link addresses of a web page | 10 KB | `TEXT_SIZE` |
| Links, fields and buttons on a web page | 160 | `MAX_LINKS` |

## Code guide

| File in `src/` | Responsibility |
|---|---|
| `main.c` | Startup, main loop, save on exit, cleanup |
| `browser_state.c` | Tabs, navigation, history, bookmarks, link targets, saving and loading |
| `intro.c` | Startup and closing animations |
| `input.c` | Keypad scanning and the actions for each focus mode |
| `browser_ui.c` | All screen drawing, including built-in page content |
| `web.c` | Loading web pages through lwIP-CE, redirects and errors |
| `http.c` | Reading HTTP responses |
| `html.c` | Turning HTML into text and links |
| `page.c` | The text of the current web page, line wrapping and its links |
| `url.c` | Splitting addresses and resolving links |
| `images.c` | Images of web pages: receiving, keeping those near the screen and drawing them |
| `unpack.c` | Unpacking pages from the helper |
| `themes.c` | Theme names and color palettes |
| `font.c` | The custom 8-pixel font, including the icons, and text drawing |
| `glyph.s` | Assembly routine that draws one character |
| `image.s` | Assembly routine that draws one row of an image |
| `copy.s` | Assembly routine that copies unpacked data |
| `user_memory.s` | Takes free memory from the OS for the app's largest variable |
| `config.h` | Screen dimensions, spacing and palette indices |

### Main loop

Each pass calls `input_update()`, which scans the keypad and changes `BrowserState`. If `needs_redraw` is set, `browser_ui_draw()` draws to the back buffer and `gfx_SwapDraw()` shows it. The loop then waits 16 ms, or spends that time in `web_update()` while a page loads. Timers such as the idle exit and key repeat count passes of this loop, so they run slightly slower than 16 ms per count.

There are two kinds of redraw, because a full page takes 25 to 70 ms and most key presses change much less:

- `needs_redraw` alone redraws the header, the open menu, theme selector or closing question, and the two rows involved when the selected link changes.
- While you type in a field of a web page or choose from its list, `needs_redraw` also redraws that field.
- `browser_redraw_page()` also sets `page_changed`, which redraws everything. Call it after changing anything else, or the old page stays visible.

After only scrolling or selecting a link, call `browser_move_page()` instead. On a web page it copies what stays visible from the screen and draws only the rest, which takes about half as long for a screen full of text.

The values of `UIFocusMode` decide which keys are active and what is drawn. Keys act once per press. Held arrow keys repeat everywhere. Characters and `DEL` repeat only while typing, because elsewhere `DEL` closes tabs or removes bookmarks. Lists repeat more slowly than text (`REPEAT_RATE_LIST`).

### Animations

`intro.c` has the startup and closing animations. Any key skips them. `intro_play()` types the title with a cursor like the one in the address bar, lets it blink twice, then slides in the two bars while the page fades in. `outro_play()` slides the bars out while the page and its images fade, shows the title with a message below it and fades to black. The title has its own palette entries, so it can fade while the page is hidden. The bars slide by copying rows from the complete page in the back buffer.

The other animations never delay a key press, because each one advances a step per redraw or per main loop pass:

- `themes_fade()` blends the palette when the theme changes, after the intro and on exit. No drawing is needed. It takes small steps at the start of a screen refresh, because the display shows large color changes as a diagonal line.
- `draw_dropdown()` unrolls the menu and theme selector, rolls them up again, and glides the highlight to the selected item.
- `draw_close_question()` unrolls the question whether to close from its middle, and folds it up again, also before `outro_play()`. While it folds, the page is redrawn as a whole for each step, because it appears from behind.
- `draw_loading_line()` sweeps under the header when a page opens. For web pages it stops at `loading_target`, which `web.c` moves forward as loading proceeds. For built-in pages it is only for looks.
- `draw_address_or_message()` shrinks the address bar into a message, and expands it when the message ends. In the tab overview, `draw_tabs_message()` opens the message from its center.
- `draw_link_bar()` draws the accent bar of the selected link, which grows from its middle.
- The address bar cursor blinks after half a second without keys. `update_typing()` counts `blink_time`.

`browser_ui_draw()` leaves `needs_redraw` set until all of these except the blinking have finished. `ease()` calculates the next step of most of them.

### Web pages

`show_page()` gives web addresses the type `PAGE_WEB` if lwIP-CE is installed, and calls `web_show()`. The connection starts in the next `web_update()`, after the change is drawn. From then on, `web_update()` runs once per pass of the main loop and never waits, except for lwIP-CE's own calculations.

Data goes from the socket through `http_take()`, which leaves only the body, and `html_take()`, which calls `page.c` for each character and tag. None of them needs more than the current piece of data, so the page's HTML is never stored. `page.c` wraps lines as text arrives. Each stored line is a style byte, the text and a zero. `LINK_START` and `LINK_END` mark links in the text. `COLUMN` and the byte after it tell where the next cell of a table starts. Link addresses are stored as written in the page, from the end of the same buffer, and `browser_link_url()` resolves them.

Fields and buttons are entries in the same list as the links. Instead of an address they store their parts, such as number, label and value, as `page.h` describes. Typed text goes into the page's own buffer after each key, so leaving a field in any way keeps it, and 256 bytes stay free for it. `web_submit()` sends the changed values to the helper as `POST netce:act`. The page stays in memory until the answer arrives. An answer with another address gets a history entry. The history only has addresses, so Back, Reload and a restored session load the address and never send a form again. If the helper no longer has the page, it answers 410 and NetCE loads the address again.

NetCE asks the helper for pages with `Accept-Encoding: netce`. The helper then sends the text in the same compressed format as the images, at about half the size. `unpack.c` keeps only the last 4 KB of it, and gives the rest straight to `html.c`. Answers to forms are not compressed, because the images of the old page still use the memory then.

The page has only the sizes of its images. After the text, `load_images()` in `web.c` asks `images_want()` for the next image near the screen and gets it with `GET netce:images/<number>`. One connection serves all images of a page, and the helper closes it after 30 idle seconds. Loaded images are in the heap, up to `IMAGES_ROOM`. Each has 16 palette entries, so at most 13 are loaded. The least hidden images come first, and an image only takes the place of one that is hidden more. The large view comes from `GET netce:images/<number>/large`, for which the helper shows the image in the open page again. `images.c` unpacks it straight to the screen, so it needs no memory except for the 416 bytes of colors that it replaces.

`start()` first connects to `tools/web_helper.py` and sends it the full address, as to a proxy. `step()` connects directly instead if the helper refuses, does not answer within 5 seconds, or the gateway is not the bridge. In the helper, `Pages` decides who loads the page:

- `chrome.py` controls Chrome through a pipe, with one tab per page. The last page stays open for input: `POST netce:act` changes its fields and presses a button with real events, waits for the result for 20 seconds at most, and sends the page again. It waits for the page to load and its text to stop changing, for 15 seconds at most. An image that still loads does not delay the text: images are made while the text is sent. A newer request ends the waiting for the page before. Then `layout.js` or `page.js` turns what is visible into HTML with only the tags that `html.c` knows. See below for `layout.js`. `page.js` puts the article first and decides where the columns of a table start, because only it sees the whole table. Short boxes that Chrome shows next to each other stay on one line, and formulas become text such as `x = (-b +/- sqrt(b^2 - 4ac))/(2a)`. For pictures of a page, NetCE asks for `netce:images/<where>/large`, such as `down`. `take_view()` scrolls the page in Chrome and sends a screenshot in the format of the large images. Each one uses the half of the palette that the one before did not, because it is drawn over that one. If the address changed, NetCE first gets a redirect to the new one, and the loaded page is kept for its next request.
- `fetch()` loads the page without scripts if Chrome is missing, fails or gets an answer in `REFUSED`. It removes scripts, styles, drawings and comments. Its own errors are pages with status 502.

`layout.js` keeps everything where Chrome puts it, like a text version of a screenshot. Chrome shows the page 608 pixels wide, twice the width of NetCE's text area, with a font from `font.py` that has the widths of NetCE's letters and no shapes. So lines break where they fit on the calculator. The script then collects the places of all text, links, fields, buttons, images and long lines, sorts them into rows of 10 pixels and shortens empty space to one row. NetCE gets each row with the column of each item (`<TD x=60>`) and `<netcerow>` at its end. `<netceh>` makes a row a heading, `x` places an image (one more than its column), and `wide` a field. Rows that don't fit into NetCE's memory form the next part of the page, for which `layout.js` adds a button. The answer to that button has the status 201, so NetCE goes to its top.

Bing gets the extra rules in `BING_STYLE`, which hide everything but the search box, All and Images, the results and the page numbers. They use Bing's own class names and no test covers them, so look there first if Bing's results look wrong.

`page.js` is still used if a dialog is open, if less than half of the text would be visible, or if much of it is too far right. NetCE up to 1.2 does not send `X-NetCE-Layout` and always gets the pages of `page.js`. Lines of the same link share its address in `page.c`, so they are selected together.

Zooming works the same way for an image and a picture of the page: `web.c` asks for `netce:images/zoom<level>/large`, from `zoom0` to `zoom4`, and then moves with `up`, `down`, `left`, `right`, `top` and `bottom`. The request has the level and not a step, because a new key press can cancel a request before it arrives. The helper remembers what is open (`large_image`), and `aim()` in `page.js` the place and the scale, which is 1.6 to the power of the level. Chrome draws each picture again at that scale, so details get sharper.

`Bridge` keeps the bridge running, and waits for it to clean up at the end.

A restored web page is not loaded: `browser_state_init()` calls `web_hold()`, and the page asks first. Without a network, a load fails after 10 seconds, or after 20 if the cable's link is up but no address arrives.

Memory is tight. lwIP-CE takes its memory from the program's heap and needs at least 24 KB for TLS. The heap is what remains after NetCE's own variables. With 29 KB the calculator ran out of memory during a handshake, so the largest variables are marked `IN_PROGRAM` and the heap is about 50 KB. lwIP-CE leaves about 36 KB of it once it runs, which images may use because pages from the helper need no TLS. They are freed before the next page loads. NetCE needs about 100 KB of free RAM to start because of this, and `ERROR: MEMORY` appears if there is less. Open tabs are on the heap too, with 0.9 KB each. In the app, `IN_PROGRAM` does nothing. Its page text comes from `user_memory_take()`, and the heap is about 43 KB. Functions and tables marked `HOT` are copied to RAM, because code in flash is slower. `tools/fix_app.py` stops the OS from copying the app's data as well, which overwrote the stack. Check `___heap_low` and `___heap_high` in `bin/NETCE.map` after adding large variables. `BSSHEAP_LOW` in the Makefile keeps NetCE out of the memory that lwIP-CE reserves, and `LIBLOAD_OPTIONAL` lets NetCE start without lwIP-CE.

### Font and icons

All text uses the font in `font.c`: 8 bytes per character, one per row, with the leftmost pixel in the top bit. Icons are extra characters, so they work inside strings, as in `GLYPH_HOME " Home"`. Characters have different widths, so measure text with `font_width()` and use `print_fit()` for text of unknown length. If you change a character's width, update `font_spacing` too.

`font_print()` draws only the pixels of the characters, not their background, so fill the area first. It replaces GraphX's text functions because it is about twice as fast.

### Visual design

- Shades separate areas: `COL_BG_CHROME` for the header and bottom bar, `COL_BG_PRIMARY` for pages, `COL_BG_SECONDARY` for rows and cards.
- Only tab cards, floating layers (the menu, theme selector and messages) and the fields of web pages have an outline. That of the field being edited has the accent color.
- `draw_surface()` draws every row and menu item, with one selection style: a raised fill and an accent bar. Tab cards instead fill the selected card's title strip with the accent color.
- `COL_ACCENT` marks only selected, focused or active things. The logo is the exception.
- Text on the raised fill uses `COL_TEXT_PRIMARY`, because secondary text is too faint there.
- Spacing follows a 4-pixel grid. List positions come from `LIST_TOP`, `ROW_H` and `ROW_PITCH` in `config.h`, which drawing and scrolling share.
- Bottom bar buttons that would do nothing are greyed out with `COL_BORDER`, and pressing them shows no message.
- Messages briefly replace the address bar, so they do not cover the page and menus do not cover them. In the tab overview they appear in the middle of the header.

### Themes

A theme is one row of `palettes` in `themes.c`, with a color for each role in `config.h`. Drawing code uses only these roles, so changing the palette recolors the whole screen. The main loop passes `state->theme` to `themes_fade()`, which loads its palette.

Colors come from the official palettes, except where one was changed because it failed the contrast test in `tests/test_state.c`. The test needs 4.5:1 for text and 3:1 for icons and markers, using colors rounded to what the screen can show.

### Active tab state

`BrowserState.tab` points to what is on screen: the active entry of `tabs[]`, or an empty tab on Home. In `browser_state.c`, call `show_page()` after changing which tab that is or its URL; it updates the pointer, the page type and the selected link.

The address bar edits a separate buffer, `edit_url`. The tab's URL changes only when the address is submitted, so canceling needs no cleanup.

### Save format

`NETCESV` is a raw dump of C structs: a header, the open tabs, the bookmark count and the bookmarks. The header starts with the magic `NCE6` and a version. NetCE writes version 8. It also reads version 7, which always held all 10 tab and 10 bookmark slots.

`load_save()` first renames a leftover `NETCETMP` if `NETCESV` is missing, which recovers a save interrupted between the delete and the rename.

`BrowserTab` is packed because toolchain v15.0 aligns `int16_t` to 2 bytes, which would otherwise change the layout.

Changing `BrowserTab`, `BookmarkItem` or a limit in the table above changes this layout. If you do, increase `SAVE_VERSION` and handle or reject older versions in `load_save()`.

`NETCESET` holds two bytes: a format version and the position of the theme in `theme_names`.

### Add a theme

Add its name and a `THEME()` row at the end of both lists in `themes.c`, increase `THEME_COUNT` in `themes.h`, then run the PC test. Adding it anywhere else changes which theme existing users have saved. The selector has room for 10 themes.

### Add a built-in page

1. Add a value to `BrowserPageType` in `browser_state.h`.
2. In `browser_state.c`, match its address in `browser_page_type()` and set its title in `browser_title_from_url()`.
3. If it has links, add them to `browser_fixed_links()` and their position to `browser_links_top()`, both in `browser_state.c`. They are drawn automatically, and `select_link()` scrolls to them.
4. In `browser_ui.c`, draw the rest of it in `draw_page()`.
5. Give it an icon in `print_page_icon()`.

### Add a menu item

Update `menu_count()` and `activate_menu_item()` in `input.c`, and the labels and height in `draw_menu()` in `browser_ui.c`. Home leaves out the bookmark item, and the item order must match in both files.
