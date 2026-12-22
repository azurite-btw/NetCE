# NetCE

NetCE is a browser-style interface for the TI-84 Plus CE, written in C with the CE C/C++ Toolchain. It has tabs, an address bar, bookmarks, per-tab history and optional session autosave.

**It does not connect to the internet.** There is no networking code or HTML renderer. The TI-Planet, Cemetech and help pages are drawn from text built into the program. Any other address opens a placeholder page that shows only its title and URL.

## Build

You need the [CE C/C++ Toolchain](https://ce-programming.github.io/toolchain/), with `cedev-config` on your `PATH`.

```bash
make
```

The output is `bin/NETCE.8xp`. The Makefile sets the program name, icon (`icon.png`), compression, link-time optimization and the archived flag.

## Test

`tests/test_state.c` checks tabs, history, bookmarks, saving and key handling on a PC, with `fileioc` and `keypadc` replaced by stubs. It needs `gcc`, not the calculator toolchain:

```bash
mkdir -p obj && gcc -Wall -Wextra -g -fsanitize=address,undefined -Itests/stub -Isrc tests/test_state.c src/browser_state.c src/input.c src/themes.c -lm -o obj/test_state && obj/test_state
```

## Install

1. Send `bin/NETCE.8xp` to the calculator with TI Connect CE or a similar tool.
2. Send `lib/clibs.8xg` if the CE C libraries are not already installed. NetCE uses `graphx`, `keypadc` and `fileioc`.
3. Run `NETCE`. OS versions that block assembly programs need a workaround such as arTIfiCE.

`lib/clibs.8xg` is the unmodified [v15.0 release](https://github.com/CE-Programming/libraries/releases/tag/v15.0) from CE-Programming, matching the toolchain version used to build NetCE. Its source is in the [toolchain repository](https://github.com/CE-Programming/toolchain/tree/v15.0). The license files from both repositories are in `lib/`.

## Controls

These keys work on every screen except the theme selector, and where noted:

| Key | Action |
|---|---|
| `MODE` | Open or close the menu |
| `TRACE` | Open or close the tab overview |
| `X,T,θ,n` (labelled LINK) | Open or close the address bar. Ignored in the menu and tab overview |

### Page view

| Key | Action |
|---|---|
| `Y=` | Back |
| `WINDOW` | Reload. Shows a message only, because there is nothing to fetch |
| `ZOOM` | Home |
| `GRAPH` | Forward |
| `UP` / `DOWN` | Select a link, or scroll if there are no more links in that direction. `UP` at the top of a page opens the address bar |
| `LEFT` / `RIGHT` | Also select a link, except on Bookmarks |
| `ENTER` | Open the selected link |
| `CLEAR` | Quit |

On the Bookmarks page, `DEL` removes the selected bookmark.

### Address bar

| Key | Action |
|---|---|
| `ALPHA` | Switch between letters (`A`) and digits/symbols (`1`) |
| `ENTER` or `STAT` | Go to the address |
| `DEL` | Delete the character before the cursor |
| `LEFT` / `RIGHT` | Move the cursor |
| `CLEAR` | Erase the text. If it is already empty, cancel |
| `DOWN` | Cancel |

Letter mode follows the letters printed on the keypad, in lowercase. It also types `?` (`3`), space (`+`), `_` (`0`), `.` and `-` (`(-)`). Use digit mode for `:` (`.`) and `/`. Addresses are limited to 127 characters.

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
| Anything containing `tiplanet.org` | Built-in TI-Planet page |
| Anything containing `cemetech.net` | Built-in Cemetech page |

Home is a separate view, not a tab or an address. Opening an address from Home creates a new tab.

## Idle exit

After about 5 minutes without a key press, NetCE shows a 30-second countdown and then quits, to save the battery. Any key cancels the countdown and does nothing else. The session is saved only if autosave is on.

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

## Code guide

| File in `src/` | Responsibility |
|---|---|
| `main.c` | Startup, main loop, save on exit, cleanup |
| `browser_state.c` | Tabs, navigation, history, bookmarks, link targets, saving and loading |
| `intro.c` | Startup and closing animations |
| `input.c` | Keypad scanning and the actions for each focus mode |
| `browser_ui.c` | All screen drawing, including built-in page content |
| `themes.c` | Theme names and color palettes |
| `font.c` | The custom 8-pixel font, including the icons, and text drawing |
| `glyph.s` | Assembly routine that draws one character |
| `config.h` | Screen dimensions, spacing and palette indices |

### Main loop

Each pass calls `input_update()`, which scans the keypad and changes `BrowserState`. If `needs_redraw` is set, `browser_ui_draw()` draws to the back buffer and `gfx_SwapDraw()` shows it. The loop then waits 16 ms. Timers such as the idle exit and key repeat count passes of this loop, so they run slightly slower than 16 ms per count.

There are two kinds of redraw, because a full page takes about 35 ms and most key presses change much less:

- `needs_redraw` alone redraws the header, the open menu or theme selector, and the two rows involved when the selected link changes.
- `browser_redraw_page()` also sets `page_changed`, which redraws everything. Call it after changing anything else, or the old page stays visible.

`FOCUS_VIEWPORT`, `FOCUS_OMNIBAR`, `FOCUS_MENU`, `FOCUS_TABS` and `FOCUS_THEMES` decide which keys are active and what is drawn. Keys act once per press. Held arrow keys repeat everywhere. Characters and `DEL` repeat only in the address bar, because elsewhere `DEL` closes tabs or removes bookmarks. Lists repeat more slowly than text (`REPEAT_RATE_LIST`).

### Animations

`intro.c` has the startup and closing animations. Any key skips them. `intro_play()` types the title with a cursor like the one in the address bar, then slides in the two bars while the page fades in. `outro_play()` slides the bars out, shows the title with a message below it and fades to black. The title has its own palette entries, so it can fade while the page is hidden. The bars slide by copying rows from the complete page in the back buffer.

The other animations never delay a key press, because each one advances a step per redraw or per main loop pass:

- `themes_fade()` blends the palette when the theme changes, after the intro and on exit. No drawing is needed. It takes small steps at the start of a screen refresh, because the display shows large color changes as a diagonal line.
- `draw_dropdown()` unrolls the menu and theme selector, and glides the highlight to the selected item.
- `draw_loading_line()` sweeps under the header when a page opens. It is only for looks: pages appear at once.
- `draw_address_or_message()` shrinks the address bar into a message, and expands it when the message ends. In the tab overview, `draw_tabs_message()` opens the message from its center.
- `draw_link_bar()` draws the accent bar of the selected link, which grows from its middle.
- The address bar cursor blinks after half a second without keys. `update_omnibar()` counts `blink_time`.

`browser_ui_draw()` leaves `needs_redraw` set until all of these except the blinking have finished. `ease()` calculates the next step of most of them.

### Font and icons

All text uses the font in `font.c`: 8 bytes per character, one per row, with the leftmost pixel in the top bit. Icons are extra characters, so they work inside strings, as in `GLYPH_HOME " Home"`. Characters have different widths, so measure text with `font_width()` and use `print_fit()` for text of unknown length. If you change a character's width, update `font_spacing` too.

`font_print()` draws only the pixels of the characters, not their background, so fill the area first. It replaces GraphX's text functions because it is about twice as fast.

### Visual design

- Shades separate areas: `COL_BG_CHROME` for the header and bottom bar, `COL_BG_PRIMARY` for pages, `COL_BG_SECONDARY` for rows and cards.
- Only tab cards, floating layers (the menu, theme selector and messages) and the field being edited have an outline.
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
3. If it has links, add them to `browser_fixed_links()` and their position to `links_top()` in `browser_ui.c`. They are drawn automatically. A page with links must fit on one screen: `select_link()` only knows how to scroll the Bookmarks and History rows.
4. In `browser_ui.c`, draw the rest of it in `draw_page()`.
5. Give it an icon in `print_page_icon()`.

### Add a menu item

Update `menu_count()` and `activate_menu_item()` in `input.c`, and the labels and height in `draw_menu()` in `browser_ui.c`. Home leaves out the bookmark item, and the item order must match in both files.

## Known issues

- **History opened from Home is nearly empty.** It opens in a new tab, so it lists only itself.
