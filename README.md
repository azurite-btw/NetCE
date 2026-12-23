# NetCE

NetCE is a browser-style interface for the TI-84 Plus CE, written in C with the CE C/C++ Toolchain. It has tabs, an address bar, bookmarks, per-tab history and optional session autosave.

With [lwIP-CE](https://cagscalclabs.github.io/lwip-ce/index.html) installed, it opens real web pages as text, links and small images. See [Internet access](#internet-access). Without it, NetCE still runs: the TI-Planet, Cemetech and help pages are drawn from text built into the program, and any other address opens a placeholder page that shows only its title and URL.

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

## Install

The easiest way is `NETCE.b84` from the [latest release](https://github.com/azurite-btw/NetCE/releases/latest). It holds the app, the libraries and lwIP-CE, and the release describes how to install it. To install a build of your own:

1. Send `bin/NETCE.8xp` to the calculator with TI Connect CE or a similar tool.
2. Send `lib/clibs.8xg` if the CE C libraries are not already installed. NetCE uses `graphx`, `keypadc` and `fileioc`.
3. Run `NETCE`. OS versions that block assembly programs need a workaround such as arTIfiCE.

### As an app

The app runs from the archive, so it needs about 31 KB of free RAM to start instead of about 100 KB. It opens from the `APPS` menu and works like the program. Drawing is a little slower.

`make app` builds it into `bin/app/`. To install it:

1. Back up the calculator. The installer writes to its flash memory, so do not reset it while it works.
2. Send all files in `bin/app/` and run `NETCEINS`.
3. Choose `Yes` to delete the installer files, and open `NETCE` from the `APPS` menu.

`make bundle` puts the app, the libraries and lwIP-CE into one file, `bin/NETCE.b84`. Send it, run `INSTALL` for lwIP-CE and then `NETCEINS`. If you publish the bundle, include the licenses in `lib/`.

To update it, first delete `NETCE` under `2ND` `MEM` > `2` > `Apps`. The program and the app share their tabs, bookmarks and theme.

`installer/` comes from [app_tools](https://github.com/CE-Programming/app_tools) by CE-Programming, commit `0fb268f`. Only the names in its `makefile` are changed.

`lib/clibs.8xg` is the unmodified [v15.0 release](https://github.com/CE-Programming/libraries/releases/tag/v15.0) from CE-Programming, matching the toolchain version used to build NetCE. Its source is in the [toolchain repository](https://github.com/CE-Programming/toolchain/tree/v15.0). The license files from both repositories are in `lib/`.

## Internet access

NetCE uses lwIP-CE, a network stack that runs on the calculator, including TLS. It is built for version 4.0.4.

1. Send these files from `lwip/` to the calculator: everything in `appinst/`, `lwip.8xv` and `lwIPCERT.8xv`. They need about 1.5 MB of free archive during the installation.
2. Run `prgmINSTALL`. It installs lwIP-CE as an app. Afterwards the installer and its `LWIP` AppVars can be deleted, but keep `lwip.8xv` and `lwIPCERT.8xv`.
3. Connect the calculator to a network. lwIP-CE supports a Linux or macOS computer over the normal USB cable, an ESP32 Wi-Fi bridge, or a USB Ethernet adapter. Its [documentation](https://cagscalclabs.github.io/lwip-ce/getting-started.html) covers all three.

For a Linux computer, install `pyusb` and, to run the scripts of pages, Google Chrome or Chromium. Images also need `python-pillow`. Plug in the calculator and run this once, as a normal user. It asks for your password:

```bash
python3 tools/web_helper.py --setup
```

It installs a rule that lets you use NetCE's USB connection, and a service that adds the network interface `lwipce0` at every start of the computer. From then on, run only this, without `sudo`:

```bash
python3 tools/web_helper.py
```

It runs lwIP-CE's bridge and a helper that loads web pages. The bridge stops whenever NetCE closes. The program shows whether it sees the calculator, and starts the bridge again when NetCE is back. Run it only once: a second one stops by itself. Ctrl+C stops everything. `--no-bridge` runs only the helper.

Without `--setup`, the bridge creates the network each time NetCE connects and asks for your password. NetCE waits only 10 seconds for that, so the first page often fails.

After `--setup`, the calculator reaches only the helper, not the internet. To use lwIP-CE's bridge without the helper, first run `sudo systemctl stop netce-network`. To undo the setup:

```bash
sudo systemctl disable --now netce-network; sudo rm /etc/systemd/system/netce-network.service /etc/udev/rules.d/70-netce.rules
```

Then start NetCE and open an address. An address without `http://` or `https://` uses `http://`, and most sites redirect that to `https://`.

NetCE asks the helper for every page. The helper loads it in an invisible Chrome, waits for its scripts, and sends back only the visible text and links. The images follow, while you can already read and scroll. It prints how long each page took to load and to send. Good to know:

- Chrome starts with an empty profile, which is deleted when the helper stops. It never sees your own logins.
- cemetech.net and chatgpt.com both load through the helper. On chatgpt.com you can only read the page: there is currently no way to start a chat.
- Some sites, including these two in December 2026, refuse automated browsers. The helper then loads the page itself, without scripts, so its text fields and buttons are missing. `--no-chrome` does this for every page.
- Ads and trackers are not loaded, which halves the time of some news sites. `ADS` in `tools/chrome.py` lists them.
- The computer checks certificates and can see the pages. They cross the USB cable unencrypted.
- The helper answers only the calculator. NetCE uses it only on the bridge's network, where the gateway is `10.84.0.1`. If it isn't running, the calculator loads pages itself.

What to expect:

- Pages show text, headings, lists, quotes, tables, links and images. There are no colors. The article comes first. What is around it follows below a line, with the menus last, so on a long page they can be cut off. This order and the columns of tables come from the helper with Chrome. A table that is too wide becomes a list, with the column's name before each value. Characters outside ASCII become the closest match, or `?`.
- Text fields, checkboxes, lists and buttons work only through the helper with Chrome, which uses them in the page it keeps open. Without it, pages have none. If the helper stops while a page is open, NetCE says that nothing was sent and keeps the page with your text.
- Images come only through the helper with Chrome. A page shows up to 40, each with 16 colors and at most 280 x 120 pixels. Icons, background images and videos are left out. NetCE keeps only the images near the screen in memory. It loads one about a quarter of a second after you stop scrolling, and frees those that are far away. Until then, an image is a gray box. They have 24 KB of the memory that NetCE already uses, enough for three of the largest, so programs in RAM make no difference. The large view has up to 208 colors and 320 x 196 pixels, and uses a sharper version if the page offers one. Most take 2 to 7 seconds to arrive.
- Long pages are cut off after about 10 KB of text or 160 links. NetCE then stops the download.
- Without the helper, `https://` sites need TLS 1.3 and must wait about 45 seconds for the calculator. In December 2026, sites such as chatgpt.com, tiplanet.org and example.com hung up after 15 seconds, which shows as `(16:3534)`. The calculator's clock must be right, because certificates have dates.
- Without the helper, some valid `https://` sites are refused as "not trusted". lwIP-CE 4.0.4 accepts a site only if the issuer of the last certificate it sends is in `lwIPCERT`. Sites that also send a cross-signed root fail if the older root behind it is missing, as on tiplanet.org and example.com in December 2026.
- The code after a secure connection error, as in `(2:1461)`, is the file number from lwIP-CE's `logging.h` and the line in that file.
- Only one page is kept in memory, so switching between tabs loads the page again.
- Without the helper, the program does not react to keys during parts of a secure connection's setup.

- After a restart, NetCE asks before it opens the last web page again. Press ENTER to load it. Nothing connects until then.

### Screenshots

For debugging, `tools/screenshot.py` saves what the calculator shows. It needs Pillow and runs in a second terminal, next to `web_helper.py`:

```sh
python3 tools/screenshot.py
```

Load any page in NetCE first, which starts the network. Then each press of `VARS`, on any screen, saves a PNG in `screenshots/`. NetCE pauses until it has arrived.

## Controls

These keys work on every screen except the theme selector, the large view of an image and the question whether to close NetCE, and where noted:

| Key | Action |
|---|---|
| `MODE` | Open or close the menu |
| `TRACE` | Open or close the tab overview |
| `X,T,θ,n` (labelled LINK) | Open or close the address bar. Ignored in the menu and tab overview |

### Page view

| Key | Action |
|---|---|
| `Y=` | Back |
| `WINDOW` | Reload. On built-in pages this only shows a message |
| `ZOOM` | Home |
| `GRAPH` | Forward |
| `UP` / `DOWN` | Select a link, or scroll if there are no more links in that direction. `UP` at the top of a page opens the address bar |
| `LEFT` / `RIGHT` | Also select a link, except on Bookmarks. On web pages this scrolls to the next link |
| `+` / `-` | Scroll down or up by one screen. Two lines stay visible |
| `(` / `)` | Go to the top or bottom of the page |
| `*` / `/` | On web pages: go to the next or previous heading |
| `COS` (F) | On web pages: find text |
| `ALPHA` | On web pages: show the address of the selected link |
| `1` to `9` | On Home: open that bookmark, in the order of the Bookmarks page |
| `ENTER` | Open the selected link, or use the selected field or button |
| `VARS` | For debugging: send the screen to [`tools/screenshot.py`](#screenshots) |
| `STAT` | On pages with fields or buttons: apply your changes and read the page again, without pressing a button |
| `CLEAR` | Stop loading, or ask whether to close NetCE |

On the Bookmarks page, `DEL` removes the selected bookmark.

While you scroll, the scroll bar has the accent color and the address bar shows how far down you are in percent. Both end about a second after you stop.

### Finding text on web pages

| Key | Action |
|---|---|
| `ENTER` or `DOWN` | Go to the next match, starting from what is on screen |
| `UP` | Go to the previous match |
| `CLEAR` | Leave after a search. While typing, erase the text, or leave if it is empty |

Typing works as in the address bar, with up to 31 characters. Upper and lower case are the same. The search includes only the text that NetCE has loaded, and continues at the other end of the page. The numbers beside the text show which match this is and how many there are. NetCE remembers the text until it closes.

### Closing NetCE

| Key | Action |
|---|---|
| `LEFT`/`RIGHT` | Select "Stay" or "Close" |
| `ENTER` | Do what is selected. At first, that is "Close" |
| `CLEAR` | Stay on the page |

### Images on web pages

| Key | Action |
|---|---|
| `PRGM` | Show the page as a picture, the way Chrome draws it. See [Pages as pictures](#pages-as-pictures) |
| `2ND` | Select the first image on screen or below, then the next one in the order of the page |
| `ENTER` | Show the selected image as large as the page area allows |
| `Y=` or `CLEAR` | Return from the large image to the same place on the page |

With an image selected, `CLEAR` only removes the selection. Any other key removes it and does its usual work.

### Pages as pictures

`PRGM` on a web page shows it as Chrome draws it in a window 480 pixels wide, at two thirds of the size. It starts near the part that the text view shows. Each picture takes a few seconds.

| Key | Action |
|---|---|
| `UP` / `DOWN` or `-` / `+` | Scroll by most of a screen |
| `LEFT` / `RIGHT` | Move sideways on pages that are wider |
| `(` / `)` | Top or bottom of the page |
| `PRGM`, `Y=` or `CLEAR` | Return to the text |

Links, buttons and fields work only in the text view. Menus and banners that stay on screen are hidden, except at the top of the page. It needs the helper with Chrome and Pillow.

### Fields on web pages

`UP` and `DOWN` select fields and buttons together with the links. `ENTER` presses a button, switches a checkbox or radio button, and opens a text field or list. Changes are sent only with a button, `ENTER` in a text field, or `STAT`.

| Key | In a text field |
|---|---|
| `ENTER` or `STAT` | Send the form |
| `DOWN` / `UP` | Keep the text and go to the next or previous field |
| `CLEAR` | Erase the text. If it is already empty, leave the field |
| Others | As in the address bar |

In a list, `UP` and `DOWN` choose, and `ENTER` or `CLEAR` closes it. A field takes 127 characters. Longer text on a page can't be edited, because it would be cut off.

### Address bar

| Key | Action |
|---|---|
| `ALPHA` | Type the next character as a digit or symbol (`1`), then return to letters (`A`). Press it again to cancel |
| `ENTER` or `STAT` | Go to the address, or search for the words |
| `DEL` | Delete the character before the cursor |
| `LEFT` / `RIGHT` | Move the cursor |
| `CLEAR` | Erase the text. If it is already empty, cancel |
| `DOWN` | Cancel |

Letter mode follows the letters printed on the keypad, in lowercase. It also types `?` (`3`), space (`+`), `_` (`0`), `.` and `-` (`(-)`). Press `ALPHA` first for digits, `:` (`.`) and `/`. Holding the key repeats the character. Text that isn't an address, such as `black cat` or a word without a dot, is searched for on Bing. That needs the helper. Bing sometimes gives automated browsers worse results than it gives people. Addresses are limited to 127 characters.

### Tab overview

| Key | Action |
|---|---|
| Arrow keys | Select a tab |
| `ENTER`, `CLEAR` or `TRACE` | Go to the selected tab |
| `Y=` or `DEL` | Close the selected tab |
| `GRAPH` or `+` | New tab |
| `WINDOW` twice | Close **all** tabs. Any other key, or waiting a few seconds, cancels |
| `ZOOM` | Home |

With no tabs open, `CLEAR` and `TRACE` return Home.

### Menu

Use `UP` and `DOWN` to select, `ENTER` to activate and `CLEAR` to close. The items are Autosave, Theme, New tab, Bookmarks, Bookmark page/Remove bookmark (hidden on Home) and History.

### Theme selector

| Key | Action |
|---|---|
| `UP` / `DOWN` | Preview the previous or next theme |
| `ENTER` | Keep the theme |
| `CLEAR` or `MODE` | Close and return to the previous theme |

The themes are Catppuccin Mocha (the default) and Latte, Everforest Dark and Light, Nord, Gruvbox Dark and Light, and Tokyo Night. The choice is saved in a small AppVar, `NETCESET`, even when autosave is off. A RAM reset erases it.

## Icons

A filled star in the address bar means the page is bookmarked; an outlined star means it is not. On the History page, a dot marks the current page.

## Long text

Text that does not fit ends in `...`. While you edit an address, it scrolls instead: an arrow at either end shows that there is more text that way, and the characters next to it fade out. A thin bar below the text shows which part is visible.

## Built-in addresses

| Address | Page |
|---|---|
| `home://start`, `netce://newtab` | Blank new tab |
| `chrome://bookmarks` | Bookmarks |
| `chrome://history` | History of the current tab |
| `about:help`, `help` | Controls |
| Anything containing `tiplanet.org` | Built-in TI-Planet page, only without lwIP-CE |
| Anything containing `cemetech.net` | Built-in Cemetech page, only without lwIP-CE |

Home is a separate view, not a tab or an address. Opening an address from Home creates a new tab.

## Idle exit

After about 5 minutes without a key press, NetCE shows a 30-second countdown and then quits without asking, to save the battery. Any key cancels the countdown and does nothing else. The session is saved only if autosave is on.

## Autosave

Autosave is off by default. When it is on, NetCE saves tabs, tab history and bookmarks to the `NETCESV` AppVar after most changes and again on exit. If a valid save exists at startup, NetCE restores it and turns autosave on.

- Turning autosave off deletes the save. So does quitting with autosave off.
- With autosave off, bookmark changes are lost on exit.
- Each save is written to a temporary AppVar, `NETCETMP`, which then replaces `NETCESV`. A save takes about 0.9 KB per open tab, plus 0.2 KB per bookmark, and needs that much free RAM besides the existing save. If there is not enough, NetCE shows a message and keeps the previous save.
- The AppVar is created in RAM and NetCE never archives it, so a RAM reset erases it.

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
| `unpack.c` | Unpacking pages from the helper |
| `themes.c` | Theme names and color palettes |
| `font.c` | The custom 8-pixel font, including the icons, and text drawing |
| `glyph.s` | Assembly routine that draws one character |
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
- `draw_dropdown()` unrolls the menu and theme selector, and glides the highlight to the selected item.
- `draw_close_question()` unrolls the question whether to close from its middle, and folds it up again, also before `outro_play()`. While it folds, the page is redrawn as a whole for each step, because it appears from behind.
- `draw_loading_line()` sweeps under the header when a page opens. For web pages it stops at `loading_target`, which `web.c` moves forward as loading proceeds. For built-in pages it is only for looks.
- `draw_address_or_message()` shrinks the address bar into a message, and expands it when the message ends. In the tab overview, `draw_tabs_message()` opens the message from its center.
- `draw_link_bar()` draws the accent bar of the selected link, which grows from its middle.
- The address bar cursor blinks after half a second without keys. `update_omnibar()` counts `blink_time`.

`browser_ui_draw()` leaves `needs_redraw` set until all of these except the blinking have finished. `ease()` calculates the next step of most of them.

### Web pages

`show_page()` gives web addresses the type `PAGE_WEB` if lwIP-CE is installed, and calls `web_show()`. The connection starts in the next `web_update()`, after the change is drawn. From then on, `web_update()` runs once per pass of the main loop and never waits, except for lwIP-CE's own calculations.

Data goes from the socket through `http_take()`, which leaves only the body, and `html_take()`, which calls `page.c` for each character and tag. None of them needs more than the current piece of data, so the page's HTML is never stored. `page.c` wraps lines as text arrives. Each stored line is a style byte, the text and a zero. `LINK_START` and `LINK_END` mark links in the text. `COLUMN` and the byte after it tell where the next cell of a table starts. Link addresses are stored as written in the page, from the end of the same buffer, and `browser_link_url()` resolves them.

Fields and buttons are entries in the same list as the links. Instead of an address they store their parts, such as number, label and value, as `page.h` describes. Typed text goes into the page's own buffer after each key, so leaving a field in any way keeps it, and 256 bytes stay free for it. `web_submit()` sends the changed values to the helper as `POST netce:act`. The page stays in memory until the answer arrives. An answer with another address gets a history entry. The history only has addresses, so Back, Reload and a restored session load the address and never send a form again. If the helper no longer has the page, it answers 410 and NetCE loads the address again.

NetCE asks the helper for pages with `Accept-Encoding: netce`. The helper then sends the text in the same compressed format as the images, at about half the size. `unpack.c` keeps only the last 4 KB of it, and gives the rest straight to `html.c`. Answers to forms are not compressed, because the images of the old page still use the memory then.

The page has only the sizes of its images. After the text, `load_images()` in `web.c` asks `images_want()` for the next image near the screen and gets it with `GET netce:images/<number>`. One connection serves all images of a page, and the helper closes it after 30 idle seconds. Loaded images are in the heap, up to `IMAGES_ROOM`. Each has 16 palette entries, so at most 13 are loaded. The least hidden images come first, and an image only takes the place of one that is hidden more. The large view comes from `GET netce:images/<number>/large`, for which the helper shows the image in the open page again. `images.c` unpacks it straight to the screen, so it needs no memory except for the 416 bytes of colors that it replaces.

`start()` first connects to `tools/web_helper.py` and sends it the full address, as to a proxy. `step()` connects directly instead if the helper refuses, does not answer within 5 seconds, or the gateway is not the bridge. In the helper, `Pages` decides who loads the page:

- `chrome.py` controls Chrome through a pipe, with one tab per page. The last page stays open for input: `POST netce:act` changes its fields and presses a button with real events, waits for the result for 20 seconds at most, and sends the page again. It waits for the page to load and its text to stop changing, for 15 seconds at most. An image that still loads does not delay the text: images are made while the text is sent. A newer request ends the waiting for the page before. Then `page.js` turns what is visible into HTML with only the tags that `html.c` knows. It also puts the article first and decides where the columns of a table start, because only it sees the whole table. Short boxes that Chrome shows next to each other stay on one line, and formulas become text such as `x = (-b +/- sqrt(b^2 - 4ac))/(2a)`. For pictures of a page, NetCE asks for `netce:images/<where>/large`, such as `down`. `take_view()` scrolls the page in Chrome and sends a screenshot in the format of the large images. Each one uses the half of the palette that the one before did not, because it is drawn over that one. If the address changed, NetCE first gets a redirect to the new one, and the loaded page is kept for its next request.
- `fetch()` loads the page without scripts if Chrome is missing, fails or gets an answer in `REFUSED`. It removes scripts, styles, drawings and comments. Its own errors are pages with status 502.

`Bridge` keeps the bridge running, and waits for it to clean up at the end. `python3 tests/test_helper.py` tests all of this.

A restored web page is not loaded: `browser_state_init()` calls `web_hold()`, and the page asks first. Without a network, a load fails after 10 seconds, or after 20 if the cable's link is up but no address arrives.

Memory is tight. lwIP-CE takes its memory from the program's heap and needs at least 24 KB for TLS. The heap is what remains after NetCE's own variables. With 29 KB the calculator ran out of memory during a handshake, so the largest variables are marked `IN_PROGRAM` and the heap is about 50 KB. lwIP-CE leaves about 36 KB of it once it runs, which images may use because pages from the helper need no TLS. They are freed before the next page loads. NetCE needs about 100 KB of free RAM to start because of this, and `ERROR: MEMORY` appears if there is less. Open tabs are on the heap too, with 0.9 KB each. In the app, `IN_PROGRAM` does nothing. Its page text comes from `user_memory_take()`, and the heap is about 45 KB. Functions and tables marked `HOT` are copied to RAM, because code in flash is slower. `tools/fix_app.py` stops the OS from copying the app's data as well, which overwrote the stack. Check `___heap_low` and `___heap_high` in `bin/NETCE.map` after adding large variables. `BSSHEAP_LOW` in the Makefile keeps NetCE out of the memory that lwIP-CE reserves, and `LIBLOAD_OPTIONAL` lets NetCE start without lwIP-CE.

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

`BrowserState.tab` points to what is on screen: the active entry of `tabs[]`, or the empty `home_tab` on Home. In `browser_state.c`, call `show_page()` after changing which tab that is or its URL; it updates the pointer, the page type and the selected link.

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

## Known issues

- **History opened from Home is nearly empty.** It opens in a new tab, so it lists only itself.

Planned features are in [TODO.md](TODO.md).

## License

Copyright (C) 2026 azurite-btw. NetCE is free software under version 3 of the [GNU General Public License](LICENSE). It comes without any warranty.

This does not cover the work of others:

- `installer/` comes from [app_tools](https://github.com/CE-Programming/app_tools). Its readme allows copying the sources to make your own installer.
- `lib/clibs.8xg`, and lwIP-CE in the release bundle, have their own licenses, which are in `lib/`.
