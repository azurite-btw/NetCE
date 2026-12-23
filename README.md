# NetCE

NetCE is a web browser for the TI-84 Plus CE. It shows real web pages as text, links and images, or as pictures of the whole page. It has tabs, bookmarks, history, search and themes.

A computer connected with the USB cable loads the pages. Without it, NetCE only opens a few simple sites.

## Install

1. Download `NETCE.b84` from the [latest release](https://github.com/azurite-btw/NetCE/releases/latest) and send it to the calculator with TI Connect CE. It holds NetCE, the C libraries and [lwIP-CE](https://cagscalclabs.github.io/lwip-ce/index.html), which connects the calculator.
2. Back up the calculator. The installers write to its flash memory, so do not reset it while they work.
3. Run `INSTALL`, then `NETCEINS`. OS versions that block assembly programs need a workaround such as arTIfiCE.
4. Open `NETCE` from the `APPS` menu.

To update, first delete `NETCE` under `2ND` `MEM` > `2` > `Apps`.

## Connect to a Linux computer

You need Python with `pyusb` and `pillow`, and Google Chrome or Chromium. Download this repository, and unpack `lwip.zip` from [lwIP-CE 4.0.4](https://github.com/cagscalclabs/lwip-ce/releases/tag/v4.0.4) in its folder. Plug in the calculator and run this once, as a normal user. It asks for your password:

```bash
python3 tools/web_helper.py --setup
```

From then on, run this whenever you use NetCE, and stop it with Ctrl+C:

```bash
python3 tools/web_helper.py
```

Then open NetCE and type an address or words to search for.

To undo the setup:

```bash
sudo systemctl disable --now netce-network; sudo rm /etc/systemd/system/netce-network.service /etc/udev/rules.d/70-netce.rules
```

## Keys

`about:help` shows the most important ones on the calculator.

| On a page | Action |
|---|---|
| `X,T,θ,n` | Address bar |
| `MODE` | Menu, with autosave, themes, bookmarks and history |
| `TRACE` | Tabs |
| `Y=` `WINDOW` `ZOOM` `GRAPH` | Back, Reload, Home, Forward |
| `UP` / `DOWN` | Select links, fields and buttons, or scroll |
| `LEFT` / `RIGHT` | Previous or next link, from what is on screen |
| `ENTER` | Open the link, or use the field or button |
| `+` / `-` | One screen down or up |
| `(` / `)` | Top or bottom |
| `*` / `/` | Next or previous heading |
| `COS` | Find text. `DOWN` and `UP` go to the next and previous match |
| `ALPHA` | Switch `UP` and `DOWN` between links and fast scrolling |
| `VARS` | Show the address of the selected link |
| `2ND` | Select an image. `ENTER` opens it on the whole screen |
| `PRGM` | Show the page as a picture |
| `STAT` | Apply changed fields without a button |
| `1` to `9` | On Home: open a bookmark |
| `DEL` | On the Bookmarks page: remove the bookmark |
| `CLEAR` | Stop loading the page or its images, or close NetCE |

| In a picture of the page, or an image on the whole screen | Action |
|---|---|
| `2ND` / `ALPHA` | Zoom in or out |
| `UP` / `DOWN` or `-` / `+` | Scroll. Images move only when zoomed in |
| `LEFT` / `RIGHT` | Move sideways on wide pages, or when zoomed in |
| `(` / `)` | Top or bottom |
| `PRGM`, `Y=` or `CLEAR` | Return to the text, where links and fields work |

| While typing | Action |
|---|---|
| Letter keys | Type the letter printed above the key |
| `ALPHA` | Type the next character as a digit or symbol |
| `(-)` `0` `+` `3` | Type `-`, `_`, a space or `?` |
| `ALPHA`, then `.` | Type `:` |
| `ENTER` or `STAT` | Open, search or send |
| `DEL` | Delete a character |
| `CLEAR` | Erase the text, or leave if it is empty |

| In the tab overview | Action |
|---|---|
| Arrow keys, `ENTER` | Select and open a tab |
| `Y=` or `DEL` | Close the tab |
| `GRAPH` or `+` | New tab |
| `WINDOW` twice | Close all tabs |

## Good to know

- **Saving:** autosave is off at first. Without it, tabs and bookmarks are lost when NetCE closes. A RAM reset also erases them.
- **Idle:** NetCE closes after about 5 minutes without a key, to save the battery.
- **Long pages** come in parts of about 10 KB of text or 150 links. The last line opens the next part. Without the helper or Chrome, they are cut off there.
- **Limits:** 10 tabs, 10 bookmarks, and addresses of 127 characters.
- **Some sites refuse automated browsers.** They then load without scripts, fields and buttons. chatgpt.com loads, but you can't start a chat.
- **Privacy:** pages load in an empty Chrome profile without your logins. They cross the USB cable unencrypted, so don't type passwords.

## Problems

- **`ERROR: MEMORY`:** the app needs about 31 KB of free RAM.
- **Pages don't load:** check that the helper runs and says "NetCE is connected". Run it only once at a time.
- **"No secure connection":** the calculator tried to load the page itself. Start the helper and reload. Otherwise, check the calculator's clock.

[DEVELOPING.md](DEVELOPING.md) explains how to build and change NetCE. Ideas are in [TODO.md](TODO.md).

## License

Copyright (C) 2026 azurite-btw. NetCE is free software under version 3 of the [GNU General Public License](LICENSE). It comes without any warranty.

This does not cover the work of others:

- `installer/` comes from [app_tools](https://github.com/CE-Programming/app_tools). Its readme allows copying the sources to make your own installer.
- `lib/clibs.8xg`, and lwIP-CE in the release bundle, have their own licenses, which are in `lib/`.
