# NetCE

NetCE is a browser-style interface for the TI-84 Plus CE, written in C with the CE C/C++ Toolchain. It has tabs, an address bar, bookmarks, per-tab history and optional session autosave.

**It does not connect to the internet.** There is no networking code or HTML renderer. The TI-Planet, Cemetech and help pages are drawn from text built into the program. Any other address opens a placeholder page that shows only its title and URL. The Makefile's description, "Browse the Internet", describes the goal, not the current behavior.

## Build

You need the [CE C/C++ Toolchain](https://ce-programming.github.io/toolchain/), with `cedev-config` on your `PATH`.

```bash
make
```

The output is `bin/NETCE.8xp`. The Makefile sets the program name, icon (`icon.png`), compression, link-time optimization and the archived flag.

## Test

`tests/test_state.c` checks tabs, history, bookmarks and saving on a PC, with `fileioc` replaced by an in-memory stub. It needs `gcc`, not the calculator toolchain:

```bash
mkdir -p obj && gcc -Wall -Wextra -g -fsanitize=address,undefined -Itests/stub -Isrc tests/test_state.c src/browser_state.c -o obj/test_state && obj/test_state
```

## Install

1. Send `bin/NETCE.8xp` to the calculator with TI Connect CE or a similar tool.
2. Send the CE C libraries if they are not already installed. NetCE uses `graphx`, `keypadc` and `fileioc`.
3. Run `NETCE`. OS versions that block assembly programs need a workaround such as arTIfiCE.

## Controls

These keys work on every screen, except where noted:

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
| `UP` / `DOWN` | Scroll. `UP` at the top of a page opens the address bar |
| `LEFT` / `RIGHT` | Select a link |
| `ENTER` | Open the selected link |
| `CLEAR` | Quit |

On the Bookmarks page, `UP` and `DOWN` select a bookmark instead of scrolling. While that list has entries, use `X,T,θ,n` to open the address bar.

### Address bar

| Key | Action |
|---|---|
| `ALPHA` | Switch between letters (`A`) and digits/symbols (`1`) |
| `ENTER` or `STAT` | Go to the address |
| `DEL` | Delete the character before the cursor |
| `LEFT` / `RIGHT` | Move the cursor |
| `CLEAR` | Erase the text. If it is already empty, cancel |
| `DOWN` | Cancel |

Letter mode follows the letters printed on the keypad, in lowercase. It also types `?` (`3`), space (`+`), `_` (`0`), `:` (`.`) and `-` (`(-)`). Use digit mode for `.` and `/`. Addresses are limited to 127 characters.

### Tab overview

| Key | Action |
|---|---|
| Arrow keys | Select a tab |
| `ENTER`, `CLEAR` or `TRACE` | Go to the selected tab |
| `Y=` or `DEL` | Close the selected tab |
| `GRAPH` or `+` | New tab |
| `WINDOW` | Close **all** tabs, without confirmation |
| `ZOOM` | Home |

With no tabs open, `CLEAR` and `TRACE` return Home.

### Menu

Use `UP` and `DOWN` to select, `ENTER` to activate and `CLEAR` to close. The items are Autosave, New tab, Bookmarks, Bookmark page/Remove bookmark (hidden on Home) and History.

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

## Autosave

Autosave is off by default. When it is on, NetCE saves tabs, tab history and bookmarks to the `NETCESV` AppVar after most changes and again on exit. If a valid save exists at startup, NetCE restores it and turns autosave on.

- Turning autosave off deletes the save. So does quitting with autosave off.
- With autosave off, bookmark changes are lost on exit.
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
| `input.c` | Keypad scanning and the actions for each focus mode |
| `browser_ui.c` | All screen drawing, including built-in page content |
| `layout.c` | Screen rectangles for the header, viewport and bottom bar |
| `themes.c` | The 16-entry color palette |
| `icons.c`, `logo.c` | Icons and the Home wordmark |
| `config.h` | Screen dimensions, spacing and palette indices |

### Main loop

Each pass calls `input_update()`, which scans the keypad and changes `BrowserState`. If `needs_redraw` is set, `browser_ui_draw()` redraws the full screen to the back buffer and `gfx_SwapDraw()` shows it. The loop then waits 16 ms. Code that changes something visible must set `needs_redraw`.

`FOCUS_VIEWPORT`, `FOCUS_OMNIBAR`, `FOCUS_MENU` and `FOCUS_TABS` decide which keys are active and what is drawn. Keys act once per press and do not repeat when held.

### Active tab state

`BrowserState` holds a working copy of the active tab (`url`, `title`, `history`, `scroll_y` and so on) alongside the stored `tabs[]` array. `browser_sync_active_tab()` writes the working copy back to `tabs[]`. The static `load_active_tab()` does the reverse.

After changing `state->url`, call `browser_refresh_url_cache()`. It updates `url_length` and `page_type`.

### Save format

`NETCESV` is a raw dump of C structs: a header, all 10 tab slots, the bookmark count and all 10 bookmark slots. The header starts with the magic `NCE6` and a version. NetCE writes version 7 and reads versions 6 and 7. The header field `reserved_theme_mode` now stores whether Home was active.

`BrowserTab` is packed because toolchain v15.0 aligns `int16_t` to 2 bytes, which would otherwise change the layout.

Changing `BrowserTab`, `BookmarkItem` or any limit in the table above changes this layout. If you do, increase `SAVE_VERSION` and handle or reject older versions in `browser_load_from_ram()`.

### Add a built-in page

1. Add a value to `BrowserPageType` in `browser_state.h`.
2. In `browser_state.c`, match its address in `browser_refresh_url_cache()` and set its title in `update_title_from_url()`.
3. If it has links, add them to `browser_get_page_link_count()` and `browser_get_page_link_url()`.
4. In `browser_ui.c`, draw it in `draw_viewport()` and set `content_h`, which controls scrolling. Keep the drawn links in the same order as step 3.
5. Optionally, give it a display name in `format_location()`.

### Add a menu item

Update `current_menu_count()` and `execute_menu_selection()` in `input.c`, and the count and labels in `draw_menu_dropdown()` in `browser_ui.c`. Home and page view have separate item lists, and the item order must match in both files.

## Known issues

These come from reading the code and have not been reproduced on a calculator.

- **Unsubmitted address text can stick.** Pressing `MODE` while editing, then `CLEAR`, leaves the typed text as the current address without navigating. Submitting an empty address blanks the current page. Canceling an edit on Home with no tabs open also keeps the typed text.
- **Hidden links on Home.** If tabs are open, canceling an address edit on Home, or closing the menu there with `MODE`, loads the active tab's address behind Home. `ENTER` can then open a link that is not visible.
- **Full bookmark list fails silently.** Adding an 11th bookmark does nothing and shows no message.
- **Some messages are not shown.** Status messages are not drawn in the tab overview or while editing an address.
- **History opened from Home is nearly empty.** It opens in a new tab, so it lists only itself.
- **Failed autosaves are not reported.** Only turning autosave on checks the result. Later saves, including the one on exit, ignore errors.
