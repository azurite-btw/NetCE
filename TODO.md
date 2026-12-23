# To do

Ideas for NetCE that are not built yet. Move one out of here when it is done.

## Next

- [ ] **Search from the address bar.** Typing words instead of an address opens search results. NetCE now treats everything typed there as an address. The search site must accept automated browsers: Wikipedia does, but DuckDuckGo answers with a bot check.
- [ ] **Reopen the last closed tab.** For a wrong `F1` in the tab overview.
- [ ] **Fix History from Home.** It opens in a new tab, so it lists only itself.

## Test on a calculator

- [ ] **`NETCE.b84`.** Send it with TI Connect CE to a calculator without NetCE.
- [ ] **Many tabs in the app.** Open close to 10 tabs and a page with images. The app has about 5 KB less memory for them than the program.

## Later

- [ ] **AI chat.** chatgpt.com loads, but no chat can be started there. The helper could use an official API instead, with the user's own key, which stays on the computer.
- [ ] **Faster secure pages without the helper.** The bridge's `--accelerate-crypto` lets the computer do the math. It needs Python's `cryptography`, and the computer then sees the connection's secrets.
- [ ] **Wi-Fi without a computer.** lwIP-CE supports an ESP32 as a Wi-Fi bridge. Pages would have no images, scripts or forms.
- [ ] **Faster page loading in the app.** One page took about 2.6 seconds to arrive, and 1.7 in one earlier run of the program. The cause is not known. Code in flash is slower than in RAM.
- [ ] **Page colors.** Only where a color means something. Images and themes already use much of the palette.
- [ ] **Zoom further into an image,** and move around in it.
- [ ] **Password fields.** What is typed crosses the USB cable unencrypted.

## Decided against

- **Getting past captchas and bot checks.** Sites that refuse automated browsers stay limited.
- **Larger packets on the USB cable.** With 458 instead of 360 bytes, the same page took 2.6 instead of 2.7 seconds.
- **Smooth scrolling and sliding pages.** A page takes too long to draw, so scrolling would look choppy and feel slower.
- **Arrows for "more below".** The scroll bar shows it already.
