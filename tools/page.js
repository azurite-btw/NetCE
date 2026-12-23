// Runs in the page. Returns what is visible as plain HTML with only the tags that NetCE knows. It also
// covers the page with a sheet of its images, in the size NetCE shows them, for screenshots. ROOM is NetCE's memory for
// them, at half a byte per pixel. It loads only those near its screen, so each one may take all of it. Fields and buttons are numbered from FIRST. netce, which stays behind
// for chrome.py, finds them again. The page can't see it, because this runs in a world of its own. chrome.py puts
// layout.js into it, which keeps the places of everything. read() is for pages where that does not work.
(() => {
  const MAX_IMAGES = 40, MAX_W = 280, MAX_H = 120; // As in images.h.
  const room = ROOM, MIN_ROOM = 2048, MAX_PIXELS = Math.min(16000, room * 2), COLUMNS = Math.max(1, Math.min(3, Math.floor(innerWidth / (MAX_W + 8)))), ROWS = Math.max(1, Math.floor(innerHeight / (MAX_H + 4)));
  const MAX_LABEL = 60, MAX_VALUE = 200, MAX_OPTIONS = 60, MAX_FIELDS = 40, MAX_BUTTONS = 40, MAX_SAME = 3;
  const MAX_ALT = 40; // Longer texts only describe what the image shows.
  const MIN_FRAME_W = 200, MIN_FRAME_H = 100; // Smaller ones are rarely content.
  // Hosts of ads that come in frames. shortcut: only the common ones, use the list in chrome.py if more get through.
  const AD_HOST = /^ads?\d*\.|\.ads?\d*\.|adserver|adsystem|adnxs|doubleclick|googlesyndication|criteo|taboola|outbrain|pubmatic|rubiconproject|openx/;
  const images = [], controls = new Map(), same = new Map(), groups = [];
  let number = FIRST, fields = 0, buttons = 0, muted = false, asText = false, host, sheet, sheetReady = false;
  const MAX_USED = 10540; // A little more than the memory for a page, TEXT_SIZE in page.c.
  let used = 0; // At least this much of it.
  const done = new Set(), menus = []; // What is shown already, and what waits until the article has ended.
  const hidden = []; // By scroll(), with their own styles.
  const parts = new Map(); // The buttons that show another part of a long page.
  const marks = []; // Which element the text was from, and how much came before it.
  const named = new Set(); // Links that already have the text of an image.
  let menusWait = true, inCell = false;
  const LINE_W = 304, COLUMN_GAP = 10, MAX_COLUMN = 120, LAST_COLUMN = 90; // In NetCE's pixels.
  // The widths of the characters from the space on, as in font.c.
  const WIDTHS = "3246666233663526" + "6466666666235556" + "6666666664665666" + "6666666666636366" + "3665665662453666" + "665656666664246";
  const KEEP = new Set("H1 H2 H3 H4 H5 H6 P UL OL DL DT DD TABLE TR TD TH PRE BLOCKQUOTE CAPTION FIGCAPTION".split(" "));
  const SKIP = new Set("SCRIPT STYLE TEMPLATE SELECT TEXTAREA IFRAME NOSCRIPT HEAD".split(" "));
  // The font of NetCE has only ASCII. What is not here either turns into the closest letter, or "?".
  const SYMBOLS = { "−": "-", "±": "+/-", "∓": "-/+", "√": "sqrt ", "≠": "!=", "≤": "<=", "≥": ">=", "≈": "~", "≡": "=", "∞": "infinity", "∑": "sum",
    "∏": "product", "∫": "integral", "∂": "d", "∈": " in ", "∉": " not in ", "∪": " or ", "∩": " and ", "∴": "so", "⋅": "*", "∙": "*", "∗": "*", "∣": "|",
    "′": "'", "″": '"', "⇒": "=>", "⇔": "<=>", "↔": "<->", "↑": "^", "↓": "v", "▲": "^", "▼": "v", "►": ">", "▶": ">", "◀": "<", "●": "-", "■": "-", "▪": "-",
    "✓": "v", "✔": "v", "✗": "x", "✕": "x", "★": "*", "☆": "*", "µ": "u", "¹": "^1", "²": "^2", "³": "^3", "¼": "1/4", "½": "1/2", "¾": "3/4",
    "\u2061": "", "\u2062": "", "\u2063": " ", "\u2064": "+" };
  "alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu nu xi omicron pi rho sigma sigma tau upsilon phi chi psi omega".split(" ")
    .forEach((name, i) => {
      SYMBOLS[String.fromCharCode(0x3B1 + i)] = name;
      SYMBOLS[String.fromCharCode(0x391 + i)] = name[0].toUpperCase() + name.slice(1);
    });
  // Not in Greek text, where the names of the letters would only get in the way.
  const plain = text => /[^\x00-\xff]|[±µ¹²³¼½¾]/.test(text) && !/[Ͱ-Ͽ]{3}/.test(text)
    ? text.replace(/[\u{1D400}-\u{1D7FF}ℎℓℝℕℤℚϵϕϑ]/gu, c => c.normalize("NFKC")).replace(/[^\x00-\xb0]/g, c => SYMBOLS[c] ?? c) : text;
  const escape = text => text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/"/g, "&quot;");
  // NetCE resolves links against its own address, which can't be longer than 127 characters.
  const fullLinks = location.href.length > 127, movedLinks = document.querySelector("base[href]");

  // Returns the shortest address that means the same to NetCE, or "" if NetCE can't open it.
  function shortLink(node, name = "href") {
    let full = node[name].split("#")[0], own = (node.getAttribute(name) || "").trim().split("#")[0];
    // The results of Bing go through an address that is too long for NetCE, with the real one inside.
    const inside = /^https:\/\/www\.bing\.com\/ck\/a\?.*&u=a1([\w-]+)/.exec(full);
    if (inside) {
      try {
        const bytes = Uint8Array.from(atob(inside[1].replace(/-/g, "+").replace(/_/g, "/")), c => c.charCodeAt(0));
        own = full = new URL(new TextDecoder().decode(bytes), location.href).href;
      } catch {} // Bing changed its addresses. The link stays as it is.
    }
    if (!own || !/^https?:/.test(full)) return "";
    if (fullLinks) return full;
    const path = full.slice(location.origin.length);
    const short = full.startsWith(location.origin + "/") && !path.startsWith("//") ? path : full;
    return !movedLinks && own.length < short.length ? own : short;
  }

  function isRow(style) {
    return /flex/.test(style.display) && !/column/.test(style.flexDirection);
  }

  // Text for screen readers is often kept in a box of one pixel, or cut down to one.
  function isTiny(element, style) {
    if (style.position !== "absolute") return false;
    const [top, right, bottom, left] = (style.clip.match(/-?[\d.]+(?=px)/g) || []).map(Number);
    if (right - left <= 1 || bottom - top <= 1) return true;
    if (style.overflow === "visible") return false;
    const box = element.getBoundingClientRect();
    return box.width <= 1 && box.height <= 1;
  }

  function childrenOf(node) {
    if (node.shadowRoot) return node.shadowRoot.childNodes;
    const assigned = node.tagName === "SLOT" ? node.assignedNodes({ flatten: true }) : [];
    return assigned.length ? assigned : node.childNodes;
  }

  const clean = text => (text || "").replace(/\s+/g, " ").trim();
  const cut = (text, length) => text.length > length ? text.slice(0, length - 3) + "..." : text;

  // The text of a label, also if only screen readers get it.
  function words(node) {
    if (node.nodeType === Node.TEXT_NODE) return plain(node.data);
    if (node.nodeType !== Node.ELEMENT_NODE || SKIP.has(node.tagName) || node.namespaceURI.endsWith("svg")) return "";
    if (node.tagName === "IMG") return node.alt;
    const { display } = getComputedStyle(node);
    if (display === "none") return "";
    const text = [...childrenOf(node)].map(words).join("");
    return display === "inline" ? text : ` ${text} `;
  }

  function fieldType(node) {
    const role = node.getAttribute("role");
    if (node.tagName === "SELECT") return "select";
    if (node.tagName === "TEXTAREA") return node.readOnly ? "" : "text";
    if (node.tagName === "INPUT") {
      if (node.type === "checkbox") return "check";
      if (node.type === "radio") return "radio";
      return /^(text|search|email|url|tel|number|date|time|month|week|datetime-local)$/.test(node.type) && !node.readOnly
        ? "text" : "";
    }
    if (node.isContentEditable) return node.parentElement?.isContentEditable ? "" : "text";
    if (role === "checkbox" || role === "switch") return "check";
    return role === "radio" ? "radio" : "";
  }

  function isButton(node) {
    if (node.tagName === "INPUT") return /^(submit|button|reset|image)$/.test(node.type);
    const role = /^(button|tab|menuitem|option)$/.test(node.getAttribute("role")), href = node.getAttribute("href");
    if (node.tagName === "A" && href !== null) return /^(#?$|javascript:)/i.test(href) || role && href[0] === "#";
    // Many pages listen for clicks on a box around their whole text. A short box is more likely a card to press.
    const isItem = node.hasAttribute("onclick") && node !== document.body
      && (clean(node.textContent).length <= MAX_VALUE || !node.querySelector("p, h1, h2, h3, h4, h5, h6, ul, ol, li, dl, table, tr, pre, blockquote"));
    return (role || /^(BUTTON|SUMMARY)$/.test(node.tagName) || isItem)
      && !node.parentElement?.closest("a[href]") && !node.querySelector("a[href], button, input, select, textarea");
  }

  // Leaves out what a person can't see or use, such as links that only appear for the keyboard.
  function isUsable(node) {
    const box = node.getBoundingClientRect();
    return box.width > 1 && box.height > 1 && box.right > 0 && box.bottom + scrollY > 0
      && node.checkVisibility({ opacityProperty: true, visibilityProperty: true })
      && !node.closest("[inert], [aria-hidden=true]");
  }

  // Of the radio buttons that belong together.
  function groupOf(node) {
    const isInput = node.tagName === "INPUT", name = isInput ? node.name : "";
    const owner = isInput ? name ? node.form || document : node : node.closest("[role=radiogroup]") || document;
    const found = groups.findIndex(group => group.owner === owner && group.name === name);
    return found >= 0 ? found : groups.push({ owner, name }) - 1;
  }

  // Styled checkboxes are often invisible, with a label that is drawn as one.
  const target = node => [node, ...node.labels || []].find(isUsable);
  const isOn = node => node.tagName === "INPUT" ? node.checked : node.getAttribute("aria-checked") === "true";
  const isDisabled = node => node.matches(":disabled, [aria-disabled=true]");
  const isField = node => fieldType(node) && !isDisabled(node) && target(node);

  // Such a label is shown with its field instead of in the text.
  const isShortLabel = node => node.tagName === "LABEL" && node.control && isField(node.control)
    && !node.querySelector("a[href], button") && clean(words(node)).length <= MAX_LABEL;

  function nameOf(node) {
    const ids = (node.getAttribute("aria-labelledby") || "").split(/\s+/).filter(Boolean);
    return clean(ids.map(id => node.getRootNode().getElementById(id)).filter(Boolean).map(words).join(" "))
      || clean(node.getAttribute("aria-label"));
  }

  function addField(node) {
    if (++fields > MAX_FIELDS) return "";
    const type = fieldType(node), attribute = name => clean(node.getAttribute(name));
    let label = clean([...node.labels || []].map(words).join(" ")) || nameOf(node) || attribute("placeholder")
      || attribute("aria-placeholder") || attribute("data-placeholder")
      || clean(node.querySelector("[data-placeholder]")?.dataset.placeholder) || attribute("title");
    if (!label && (type === "text" || type === "select")) label = attribute("name");
    let value = "", more = "";
    if (type === "select") {
      const options = [...node.options].map(option => cut(clean(option.label).replace(/\|/g, "/"), 30));
      value = options[node.selectedIndex] || "";
      more = ` opts="${escape(options.slice(0, MAX_OPTIONS).join("|"))}"`;
    } else if (type === "text") value = clean(node.value ?? node.innerText).slice(0, MAX_VALUE);
    else value = isOn(node) ? "1" : "0";
    if (type === "radio") more = ` group=${groupOf(node)}`;
    controls.set(number, node);
    return `<netcefield n=${number++} type=${type} value="${escape(value)}" label="${escape(cut(label, MAX_LABEL))}"${more}>`;
  }

  // Returns "" for what would only be clutter, and null for what must be shown as text, because there are too many buttons.
  function addButton(node) {
    if (!isUsable(node)) return "";
    const inForm = node.form || node.closest("form, dialog, [role=dialog]");
    let label = clean(node.tagName === "INPUT" ? node.value || node.alt : words(node));
    if (!/[\p{L}\p{N}]/u.test(label)) label = nameOf(node) || clean(node.title) || (node.form && node.type === "submit" ? "Submit" : "");
    const count = (same.get(label) || 0) + 1;
    // Chat boxes enable their button only when there is text.
    if (!label || isDisabled(node) && !inForm || count > MAX_SAME) return "";
    const isFull = buttons >= MAX_BUTTONS * (inForm ? 2 : 1);
    if (isFull && /^(BUTTON|INPUT|SUMMARY)$/.test(node.tagName)) return "";
    same.set(label, count);
    if (isFull) return null;
    buttons++;
    controls.set(number, node);
    const tag = text => `<netcebutton n=${number++}>${escape(text)}</netcebutton>`;
    return label.length > MAX_LABEL ? `${escape(label)} ${tag(cut(label, 20))}` : tag(label);
  }

  // Returns where to click, or clicks by itself if something is in the way.
  function click(node) {
    const shown = target(node) || node;
    shown.scrollIntoView({ block: "center", behavior: "instant" });
    const box = shown.getClientRects()[0];
    if (box) {
      const x = box.x + box.width / 2, y = box.y + box.height / 2;
      if (shown.contains(shown.getRootNode().elementFromPoint(x, y))) return [x, y];
    }
    node.click();
    return null;
  }

  function change(node) {
    node.dispatchEvent(new Event("input", { bubbles: true, composed: true }));
    node.dispatchEvent(new Event("change", { bubbles: true }));
  }

  // What a large picture shows: its middle, in parts of the whole, and the scale. NetCE's zoom levels are 0 to 4.
  const look = { x: 0.5, y: 0.5, scale: 1 };

  // Changes look. visible returns which part of the width and height fits on the screen at a scale. Returns how far a move
  // would go past the edge.
  function aim(where, visible) {
    if (where.startsWith("zoom")) look.scale = 1.6 ** where.slice(4);
    else if (/\d/.test(where)) Object.assign(look, { x: 0.5, y: 0.5, scale: 1 });
    const [w, h] = visible(look.scale).map(part => Math.min(1, part));
    const x = look.x + w * ({ left: -0.8, right: 0.8 }[where] || 0);
    const y = { top: 0, bottom: 1 }[where] ?? look.y + h * ({ up: -0.8, down: 0.8 }[where] || 0);
    look.x = Math.min(1 - w / 2, Math.max(w / 2, x));
    look.y = Math.min(1 - h / 2, Math.max(h / 2, y));
    return [x - look.x, y - look.y];
  }

  globalThis.netce = {
    layOut, drawPart, read,
    partOf: n => parts.get(n) ?? null,
    ready: () => sheetReady,
    uncover: () => host?.remove(),

    // Covers the page with one image, as large as it fits, or the part of it that look has after where, which is as in
    // scroll(). Returns its place on the page, which may be scrolled, and its size, or null.
    async enlarge(n, maxW, maxH, where) {
      if (!images[n]) return null;
      const copy = document.createElement("img");
      let loaded = false;
      for (const src of new Set([.../^\d/.test(where) ? [] : [images[n].largest], images[n].large, images[n].src])) {
        copy.src = src;
        // Chrome must answer chrome.py in time.
        if (loaded = await Promise.race([copy.decode().then(() => true, () => false), new Promise(end => setTimeout(end, 2000))])) break;
      }
      if (!loaded && !copy.naturalWidth) return null; // It would be blank.
      const w = copy.naturalWidth || images[n].w, h = copy.naturalHeight || images[n].h;
      const fit = Math.min(maxW / w, maxH / h, 3); // Tiny ones would only get blurry.
      aim(where, scale => [maxW / (w * fit * scale), maxH / (h * fit * scale)]);
      const full = [w, h].map(length => Math.max(1, Math.round(length * fit * look.scale)));
      const size = [Math.min(maxW, full[0]), Math.min(maxH, full[1])];
      copy.style.cssText = `position: absolute; left: ${Math.round(size[0] / 2 - look.x * full[0])}px; top: ${Math.round(size[1] / 2 - look.y * full[1])}px;
        width: ${full[0]}px; height: ${full[1]}px; max-width: none; max-height: none`;
      host.remove();
      cover().append(copy);
      return [scrollX, scrollY, ...size];
    },
    unhide() {
      for (const [node, css] of hidden.splice(0)) node.style.cssText = css;
    },

    // Scrolls the page itself. where is "up", "down", "left", "right", "top", "bottom", "zoom" and a level, or "at" and a
    // percentage of NetCE's text. Returns the part to show, and its scale.
    async scroll(where) {
      this.unhide();
      document.documentElement.style.setProperty("scrollbar-width", "none", "important");
      let box = document.scrollingElement || document.documentElement;
      if (box.scrollHeight <= box.clientHeight + 10) { // Some pages scroll in a box of their own.
        const inner = [...document.querySelectorAll("body *")].filter(node => node.scrollHeight > node.clientHeight + 10
          && node.clientHeight > innerHeight / 2 && /auto|scroll/.test(getComputedStyle(node).overflowY));
        box = inner.sort((a, b) => b.clientWidth - a.clientWidth)[0] || box;
      }
      const [restX, restY] = aim(where, scale => [1 / scale, 1 / scale]), isMove = /^(up|down|left|right)$/.test(where);
      const percent = +where.slice(2), mark = marks.findLast(([before]) => before <= used * percent / 100);
      if (isMove) box.scrollBy({ left: innerWidth * restX, top: innerHeight * restY, behavior: "instant" });
      else if (where.startsWith("zoom")) ; // It stays where it is.
      else if (where === "top" || !percent) box.scrollTo({ top: where === "bottom" ? box.scrollHeight : 0, behavior: "instant" });
      else if (mark?.[1].isConnected) {
        mark[1].scrollIntoView({ block: "start", behavior: "instant" });
        box.scrollBy({ top: -innerHeight / 4, behavior: "instant" }); // Below menus that stay at the top.
      }
      // Menus and banners that stay on screen would fill most of NetCE's. They show only at the top of the page.
      if (box.scrollTop > innerHeight / 2) {
        for (const node of document.querySelectorAll("body *")) {
          if (/fixed|sticky/.test(getComputedStyle(node).position) && !node.contains(box) && !node.querySelector("main, article")) {
            hidden.push([node, node.style.cssText]);
            node.style.setProperty("visibility", "hidden", "important");
            node.style.setProperty("opacity", "0", "important"); // For what is visible inside.
          }
        }
      }
      const near = [...document.images].filter(image => {
        const { top, bottom } = image.getBoundingClientRect();
        return bottom > 0 && top < innerHeight;
      });
      await new Promise(end => requestAnimationFrame(() => requestAnimationFrame(end)));
      await Promise.race([Promise.all(near.map(image => image.decode().catch(() => {}))), new Promise(end => setTimeout(end, 1000))]);
      const w = innerWidth / look.scale, h = innerHeight / look.scale;
      return [scrollX + look.x * innerWidth - w / 2, scrollY + look.y * innerHeight - h / 2, w, h, look.scale];
    },
    turn: page => { sheet.style.top = `${-page * ROWS * (MAX_H + 4)}px`; },

    // Returns what is wrong with a request, before anything is changed.
    problem(changes, go) {
      const nodes = [...changes.map(([n]) => n), ...go ? [go] : []].map(n => controls.get(n));
      if (nodes.some(node => !node?.isConnected)) return "gone";
      return changes.some(([, value], i) => {
        const type = fieldType(nodes[i]);
        if (type === "select") return !/^\d{1,5}$/.test(value) || +value >= nodes[i].options.length;
        return !type || type !== "text" && !/^[01]$/.test(value);
      }) ? "bad" : "";
    },

    // Returns "type" if the text must be typed now, or where to click.
    set(n, value) {
      const node = controls.get(n), type = fieldType(node);
      if (type === "select") {
        node.selectedIndex = value;
        change(node);
      } else if (type !== "text") {
        return isOn(node) !== (value === "1") && (type === "check" || value === "1") ? click(node) : null;
      } else if (/^(date|time|month|week|datetime-local)$/.test(node.type)) {
        node.value = value;
        change(node);
      } else {
        node.focus();
        if (node.select) node.select();
        else getSelection().selectAllChildren(node);
        return "type";
      }
      return null;
    },

    // Returns "enter" if ENTER must be pressed now, or where to click.
    go(n) {
      const node = controls.get(n), type = fieldType(node);
      if (!type) return click(node);
      if (type !== "text") return null;
      if (!node.matches(":focus")) node.focus();
      return "enter";
    },
  };

  // The smallest version for sharp screens that fills NetCE's, or the largest one.
  function largeSource(node, least = 640) {
    const found = [...(node.srcset || "").matchAll(/(\S*[^\s,])\s+([\d.]+)([wx])/g)]
      .map(([, src, size, unit]) => ({ src, w: unit === "w" ? +size : size * node.getBoundingClientRect().width })).sort((a, b) => a.w - b.w);
    const best = found.find(({ w }) => w >= least) || found.at(-1);
    return best && new URL(best.src, document.baseURI).href;
  }

  // Of the image's own size, most is how much NetCE shows, without the lowest pixels.
  function addImage(node, style, most = 1, lowest = 0) {
    const { width, height } = node.getBoundingClientRect(), box = { width, height: height - lowest }, src = node.currentSrc || node.src;
    if (!src || node.complete && !node.naturalWidth || box.width < 40 || box.height < 24 || room < MIN_ROOM || images.length === MAX_IMAGES) return "";
    const scale = Math.min(most, MAX_W / box.width, MAX_H / box.height, Math.sqrt(MAX_PIXELS / (box.width * box.height)));
    const w = Math.max(8, Math.floor(box.width * scale / 2) * 2), h = Math.max(8, Math.floor(box.height * scale));
    if (w / 2 * h > room) return "";
    images.push({ src, large: largeSource(node) || src, largest: largeSource(node, 2000) || src, w, h, fit: style.objectFit });
    return `<netceimg w=${w} h=${h}>`;
  }

  // Hides the page behind an empty sheet, and returns that.
  function cover() {
    const colors = [document.body, document.documentElement].filter(Boolean)
      .map(element => getComputedStyle(element).backgroundColor).filter(color => !/, 0\)$/.test(color));
    host = document.createElement("div");
    host.style.cssText = `all: initial; position: fixed; inset: 0; width: 100vw; height: 100vh; z-index: 2147483647;
      background: ${colors[0] || "white"}`;
    host.popover = "manual"; // Above everything else.
    sheet = document.createElement("div");
    sheet.style.cssText = "position: absolute; left: 0; top: 0";
    host.attachShadow({ mode: "closed" }).append(sheet); // Out of reach of the page's styles.
    document.documentElement.append(host);
    host.showPopover();
    return sheet;
  }

  // Has several pages if not all images fit in the window. An image that does not load stays empty, because NetCE has already left room for it.
  function showSheet() {
    sheetReady = false;
    cover();
    const loads = images.map((image, i) => {
      image.x = i % COLUMNS * (MAX_W + 8);
      image.y = Math.floor(i / COLUMNS) * (MAX_H + 4);
      const copy = document.createElement("img");
      copy.style.cssText = `position: absolute; left: ${image.x}px; top: ${image.y}px; width: ${image.w}px;
        height: ${image.h}px; object-fit: ${image.fit}`;
      copy.src = image.src;
      sheet.append(copy);
      return copy.decode().catch(() => {});
    });
    Promise.all(loads).then(() => { sheetReady = true; });
  }

  const textOf = html => clean(html.replace(/<netcefield[^>]* label="([^"]*)"[^>]*>/g, "xx $1").replace(/<[^>]*>/g, "").replace(/&(amp|lt|quot);/g, "&"));
  const widthOf = html => [...textOf(html)].reduce((sum, c) => sum + +(WIDTHS[c.charCodeAt(0) - 32] || 6), 0);

  // A cell is one paragraph.
  const flat = (html, keepLines) => html.replace(/<\/li>\s*<li>/g, ", ")
    .replace(/<\/?(div|p|[uod]l|li|d[td]|h\d|pre|blockquote|figcaption)>/gi, " ").replace(/<BR>/g, keepLines ? "<BR>" : " ").trim();

  const isLayout = table => /^(presentation|none)$/.test(table.getAttribute("role")) || table.querySelector("table, h1, h2, h3, form");

  function readRows(table) {
    const rows = [], taken = []; // For how many more rows a cell from above fills each column.
    for (const row of table.rows) {
      if (used > MAX_USED) break;
      const cells = [];
      let column = 0;
      for (const cell of getComputedStyle(row).display === "none" ? [] : row.cells) {
        while (taken[column] > 0) column++;
        const style = getComputedStyle(cell), span = Math.min(cell.colSpan, 100);
        inCell = true;
        const html = style.display === "none" ? "" : inside(cell, style, false).trim();
        inCell = false;
        if (html) cells.push({ column, span, html, isHead: cell.tagName === "TH" });
        for (let i = 0; i < span; i++) taken[column++] = cell.rowSpan || Infinity;
      }
      taken.forEach((count, i) => { taken[i] = count - 1; });
      if (cells.length) rows.push(cells);
    }
    return rows;
  }

  // Returns where each column starts, or null if they don't fit next to each other.
  function placeColumns(rows) {
    const widths = [];
    for (const { column, span, html, isHead } of rows.filter(row => row.length > 1).flat()) {
      if (span === 1) widths[column] = Math.max(widths[column] || 0, widthOf(html) + (isHead ? textOf(html).length : 0)); // Bold is wider.
    }
    let x = 0, end = 0;
    const starts = [];
    for (let i = 0; i < widths.length; i++) {
      starts[i] = x;
      if (!widths[i]) continue;
      end = x + Math.min(widths[i], LAST_COLUMN);
      x = Math.ceil((x + Math.min(widths[i], MAX_COLUMN) + COLUMN_GAP) / 4) * 4;
    }
    return end <= LINE_W ? starts : null;
  }

  // Only a table's own rows. Wide ones become a list, with the name of the column before each value.
  function addTable(table) {
    const rows = readRows(table), starts = placeColumns(rows);
    const isHead = row => row.every(cell => cell.isHead);
    const names = !starts && rows.length > 1 && isHead(rows[0]) ? rows.shift() : [];
    const lines = rows.map(row => {
      const head = isHead(row) ? "<NETCEHEAD>" : "";
      if (row.length === 1 && !starts?.[row[0].column]) return `<TR>${head}${row[0].html}</TR>`;
      if (row.some(({ html }) => /<netce(img|field)/.test(html))) return row.map(({ html }) => `<div>${html}</div>`).join("");
      if (starts) {
        return `<TR>${head}${row.map(({ column, html }, i) =>
          `<TD${starts[column] ? ` x=${starts[column]}` : ""}>${flat(html, i === row.length - 1)}</TD>`).join("")}</TR>`;
      }
      return row.map(({ column, html }, i) => {
        if (!i) return `<TR><NETCEHEAD>${flat(html)}</TR>`;
        const name = names.find(cell => cell.column <= column && column < cell.column + cell.span);
        const label = name ? `${escape(cut(textOf(name.html), 30))}: ` : "";
        used += label.length;
        return `<DD>${label}${flat(html)}</DD>`;
      }).join("");
    });
    return (table.caption ? walk(table.caption, getComputedStyle(table), false) : "") + lines.join("");
  }

  // Returns a formula as one would type it into a calculator.
  function formula(node) {
    const parts = [...node.children], [a, b, c] = parts.map(part => part.localName === "none" ? "" : formula(part).trim());
    const group = text => /^([\w.]*|\([^()]*\))$/.test(text) ? text : `(${text})`;
    const low = text => !text || /^[⎵⏟⏞_]$/.test(text) ? "" : / /.test(text) ? ` (${text})` : `_${group(text)}`, high = text => !text ? "" : /^'+$/.test(text) ? text : `^${group(text)}`;
    switch (node.localName) {
      case "mfrac": return `${group(a)}/${/^(\d+|\w|\([^()]*\))$/.test(b) ? b : `(${b})`}`;
      case "msqrt": return `sqrt(${parts.map(formula).join("").trim()})`;
      case "mroot": return `${group(a)}^(1/${group(b)})`;
      case "msup": return group(a) + high(b);
      case "mover": return /^[\w(]/.test(b) ? a + high(b) : a; // Not a line or an arrow.
      case "msub": case "munder": return a + low(b);
      case "msubsup": case "munderover": return a + low(b) + high(c);
      case "mtable": return parts.map(formula).join("; ");
      case "mtr": return parts.map(formula).join(" ").trim();
      case "mfenced": return `(${parts.map(formula).join(", ")})`;
      case "mspace": return " ";
      case "mphantom": case "annotation": case "annotation-xml": return "";
      case "semantics": return a || "";
    }
    if (parts.length) return parts.map(formula).join("");
    const text = plain(clean(node.textContent));
    // A sign at the start belongs to its number.
    if (node.localName === "mo" && /^([-−+=<>*×÷]|\+\/-|[!<>]=|~|[=-]>)$/.test(text)) {
      const before = node.previousElementSibling;
      return before && (before.localName !== "mo" || /[)\]|!%]/.test(before.textContent)) || !/^([-−+]|\+\/-)$/.test(text) ? ` ${text} ` : text;
    }
    if (node.localName === "mo" && /^[,;]$/.test(text)) return `${text} `;
    return node.localName === "mi" && text.length > 1 && node.nextElementSibling || node.localName === "mtext" ? ` ${text} ` : text;
  }

  // The formula of an element that draws one. MathJax, KaTeX and Wikipedia keep it next to their drawing.
  const mathOf = node => node.localName === "math" ? node : node.matches("mjx-container, .katex, .mwe-math-element") && node.querySelector("math");

  // Without the boxes around it. Returns "" if it is more than one short line.
  function oneLine(html) {
    for (let found; (found = /^\s*<(div|li|P|D[DT])>(.*)<\/\1>\s*$/s.exec(html));) html = found[2];
    return /<(\/?(div|li|P|D[LDT]|[UO]L|H\d|T\w+|PRE|BLOCKQUOTE|\w*CAPTION)|BR|HR|netceimg|netcefield n=\d+ type=(text|select))\b/.test(html) ? "" : html.trim();
  }

  // Boxes that Chrome shows next to each other stay so if they fit.
  function joinRow(row, parent) {
    const lines = row.map(({ html }) => oneLine(html)), widths = lines.map(widthOf);
    if (row.length < 2 || lines.includes("")) return row.map(({ html }) => html).join("");
    const scale = Math.min(1, LINE_W / parent.getBoundingClientRect().width), start = row[0].box.left;
    const places = row.map(({ box }) => Math.round((box.left - start) * scale / 4) * 4);
    const fits = widths.every((w, i) => places[i] + w + COLUMN_GAP <= (places[i + 1] ?? LINE_W - 6)); // With room for an indent.
    if (fits && !inCell) return `<TR>${lines.map((line, i) => `<TD${places[i] ? ` x=${places[i]}` : ""}>${line}</TD>`).join("")}</TR>`;
    const total = widths.reduce((sum, w) => sum + w + 6, 0);
    return total <= LINE_W || widths.every(w => w <= 100) ? `<div>${lines.join(" ")}</div>` : row.map(({ html }) => html).join("");
  }

  function inside(node, style, inPre) {
    let inner = "", row = [];
    for (const child of childrenOf(node)) {
      const html = walk(child, style, inPre);
      if (!html.trim()) {
        if (!row.length) inner += html;
        continue;
      }
      const box = /^<(div|li|P|D[DT])>/.test(html) && child.nodeType === Node.ELEMENT_NODE && child.getBoundingClientRect(), last = row.at(-1)?.box;
      if (last && !(box && box.left >= last.right - 2 && Math.min(box.bottom, last.bottom) - Math.max(box.top, last.top) > Math.min(box.height, last.height) / 2)) {
        inner += joinRow(row, node);
        row = [];
      }
      if (box) {
        row.push({ html, box });
        continue;
      }
      // Space that only the page's style makes, as between page numbers.
      const before = child.previousSibling;
      if (before?.nodeType === Node.ELEMENT_NODE && /\S$/.test(inner) && html.startsWith("<a ") && child.getBoundingClientRect().left - before.getBoundingClientRect().right > 2) inner += " ";
      inner += html;
    }
    return inner + joinRow(row, node);
  }

  // NetCE shows no frames, only links to them. Those of a frameset are the whole page.
  function addFrame(node) {
    const href = shortLink(node, "src"), box = node.getBoundingClientRect();
    if (!href || node.tagName === "IFRAME" && (box.width < MIN_FRAME_W || box.height < MIN_FRAME_H || !isUsable(node)
      || AD_HOST.test(new URL(node.src).hostname))) return "";
    const text = cut(plain(clean(node.title) || clean(node.name) || href), MAX_LABEL);
    used += href.length + text.length;
    return `<div><a href="${escape(href)}">${escape(text)}</a></div>`;
  }

  function walk(node, parentStyle, inPre) {
    if (used > MAX_USED || done.has(node)) return ""; // NetCE's memory is full before this.
    if (node.nodeType === Node.TEXT_NODE) {
      if (muted || parentStyle.visibility !== "visible") return "";
      const text = plain(inPre ? node.data : node.data.replace(/\s+/g, " "));
      if (text.trim()) marks.push([used, node.parentElement]);
      used += text.trim().length;
      return escape(text);
    }
    if (node.nodeType !== Node.ELEMENT_NODE || node.namespaceURI.endsWith("svg")) return "";
    const math = mathOf(node);
    if (math) {
      if (muted || parentStyle.visibility !== "visible" || getComputedStyle(node).display === "none") return "";
      const text = clean(formula(math));
      used += text.length;
      const isBlock = math.getAttribute("display") === "block";
      return isBlock ? `<div>${escape(text)}</div>` : ` ${escape(text)} `;
    }
    const tag = node.tagName, style = getComputedStyle(node), field = isField(node);
    if (/^I?FRAME$/.test(tag)) return addFrame(node);
    if (!field && (SKIP.has(tag) || style.display === "none" || isTiny(node, style))) return "";
    if (menusWait && node.matches("nav, [role=navigation]")) {
      menus.push(node);
      return "";
    }
    if (tag === "BR" || tag === "HR") return `<${tag}>`;
    if (tag === "IMG") {
      if (muted) return "";
      const place = style.visibility === "visible" ? addImage(node, style) : "";
      // Shown only as the text of a link without other text.
      const text = clean(node.alt), link = node.closest("a[href]"), alt = link && !link.textContent.trim() && (place && (!text || text.length > MAX_ALT) ? "Image" : text);
      if (!alt || named.has(link) || !shortLink(link)) return place;
      named.add(link);
      return place + escape(plain(alt).slice(0, 47)); // As text, because NetCE does not decode the attribute.
    }

    const button = !field && !asText && isButton(node);
    let inner = field ? addField(node) : button ? addButton(node) : null;
    if (inner === null) {
      const before = [muted, asText];
      muted ||= isShortLabel(node);
      asText ||= button; // What is inside belongs to the same item.
      inner = tag === "TABLE" && !isLayout(node) ? addTable(node) : inside(node, style, inPre || tag === "PRE");
      [muted, asText] = before;
    }

    if (!inner.trim() && tag !== "TD" && tag !== "TH") return inner;
    const href = tag === "A" && node.hasAttribute("href") && !isButton(node) && shortLink(node);
    if (href) {
      used += href.length;
      inner = `<a href="${escape(href)}">${oneLine(inner) || inner.replace(/^\s*<div>([^<]*)<\/div>/, "$1<BR>")}</a>`; // Starts next to its bullet.
    }
    if (tag === "SUP" && /^[-−+]?(\d{1,3}|[nxk])$/.test(inner)) return `^${inner}`;
    if (KEEP.has(tag)) return `<${tag}>${inner}</${tag}>`;
    if (style.display.startsWith("inline")) return style.display === "inline" ? inner : ` ${oneLine(inner) || inner} `;
    if (style.display === "contents") return inner;
    // Such short labels are placed next to each other, as in a time scale.
    if (isRow(parentStyle) || style.position === "absolute" && !/<netce/.test(inner) && textOf(inner).length < 20) return ` ${inner} `;
    return tag === "LI" ? `<li>${inner}</li>` : `<div>${inner}</div>`;
  }

LAYOUT
  const root = document.body || document.documentElement, rootStyle = getComputedStyle(root);

  // Returns the page for chrome.py. Its images are ready soon after.
  function result(html) {
    if (images.length) showSheet();
    return {
      url: location.href,
      next: number,
      html: `<title>${escape(document.title)}</title>${html}`,
      images: images.map(({ x, y, w, h }, i) => {
        const page = Math.floor(i / COLUMNS / ROWS);
        return { page, x, y: y - page * ROWS * (MAX_H + 4), w, h };
      }),
      part: 0,
    };
  }

  // An open dialog comes first, then the article, then everything around it, and the menus last.
  function read() {
    named.clear();
    const biggest = selector => [...document.querySelectorAll(selector)].filter(isUsable)
      .sort((a, b) => b.innerText.length - a.innerText.length)[0];
    const dialog = biggest("dialog[open], [aria-modal=true]");
    let main = biggest("main, [role=main]") || biggest("article");
    if (main && main.innerText.length < 200) main = null;
    const show = node => {
      const html = node ? walk(node, rootStyle, false) : "";
      done.add(node);
      return html.trim() && html;
    };
    const first = show(dialog) + show(main || root);
    const rest = main ? show(root) : "";
    menusWait = false;
    const around = rest + menus.map(show).join("");
    return result(first && around ? `${first}<HR>${around}` : first + around);
  }
})()
