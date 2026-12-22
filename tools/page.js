// Runs in the page. Returns what is visible as plain HTML with only the tags that NetCE knows. It also
// covers the page with a sheet of its images, in the size NetCE shows them, for a screenshot. ROOM is what they may take
// in NetCE's memory, at half a byte per pixel. Fields and buttons are numbered from FIRST. netce, which stays behind
// for chrome.py, finds them again. The page can't see it, because this runs in a world of its own.
(() => {
  const MAX_IMAGES = 13, MAX_W = 280, MAX_H = 120, MAX_PIXELS = 16000, COLUMNS = 3; // As in images.h.
  const MAX_LABEL = 60, MAX_VALUE = 200, MAX_OPTIONS = 60, MAX_FIELDS = 40, MAX_BUTTONS = 40, MAX_SAME = 3;
  const images = [], controls = new Map(), same = new Map(), groups = [];
  let room = ROOM, number = FIRST, fields = 0, buttons = 0, muted = false, host, sheetReady = false;
  const MAX_USED = 10240 + 300; // The memory for a page in page.c, and a little more.
  let used = 0; // At least this much of it.
  const KEEP = new Set("H1 H2 H3 H4 H5 H6 P UL OL DL DT DD TABLE TR TD TH PRE BLOCKQUOTE".split(" "));
  const SKIP = new Set("SCRIPT STYLE TEMPLATE SELECT TEXTAREA IFRAME NOSCRIPT HEAD".split(" "));
  const escape = text => text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/"/g, "&quot;");
  // NetCE resolves links against its own address, which can't be longer than 127 characters.
  const fullLinks = location.href.length > 127, movedLinks = document.querySelector("base[href]");

  // Returns the shortest address that means the same to NetCE, or "" if NetCE can't open it.
  function shortLink(node) {
    const full = node.href.split("#")[0], own = node.getAttribute("href").trim().split("#")[0];
    if (!own || !/^https?:/.test(full)) return "";
    if (fullLinks) return full;
    const path = full.slice(location.origin.length);
    const short = full.startsWith(location.origin + "/") && !path.startsWith("//") ? path : full;
    return !movedLinks && own.length < short.length ? own : short;
  }

  function isRow(style) {
    return /flex/.test(style.display) && !/column/.test(style.flexDirection);
  }

  // Text for screen readers is often kept in a box of one pixel.
  function isTiny(element, style) {
    if (style.position !== "absolute" || style.overflow === "visible") return false;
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
    if (node.nodeType === Node.TEXT_NODE) return node.data;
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
    return (role || /^(BUTTON|SUMMARY)$/.test(node.tagName) || node.hasAttribute("onclick"))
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

  // Returns "" for what would only be clutter.
  function addButton(node) {
    if (!isUsable(node)) return "";
    const inForm = node.form || node.closest("form, dialog, [role=dialog]");
    let label = clean(node.tagName === "INPUT" ? node.value || node.alt : words(node));
    if (!/[\p{L}\p{N}]/u.test(label)) label = nameOf(node) || clean(node.title) || (node.form && node.type === "submit" ? "Submit" : "");
    const count = (same.get(label) || 0) + 1;
    // Chat boxes enable their button only when there is text.
    if (!label || isDisabled(node) && !inForm || count > MAX_SAME || buttons >= MAX_BUTTONS * (inForm ? 2 : 1)) return "";
    same.set(label, count);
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

  globalThis.netce = {
    ready: () => sheetReady,
    uncover: () => host?.remove(),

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

  function addImage(node, style) {
    const box = node.getBoundingClientRect(), src = node.currentSrc || node.src;
    if (!src || node.complete && !node.naturalWidth || box.width < 40 || box.height < 24 || images.length === MAX_IMAGES) return "";
    const scale = Math.min(1, MAX_W / box.width, MAX_H / box.height, Math.sqrt(MAX_PIXELS / (box.width * box.height)));
    const w = Math.max(8, Math.floor(box.width * scale / 2) * 2), h = Math.max(8, Math.floor(box.height * scale));
    if (w / 2 * h > room) return "";
    room -= w / 2 * h;
    images.push({ src, w, h, fit: style.objectFit });
    return `<netceimg w=${w} h=${h}>`;
  }

  // An image that does not load stays empty, because NetCE has already left room for it.
  function showSheet() {
    const colors = [document.body, document.documentElement].filter(Boolean)
      .map(element => getComputedStyle(element).backgroundColor).filter(color => !/, 0\)$/.test(color));
    host = document.createElement("div");
    host.style.cssText = `all: initial; position: fixed; inset: 0; width: 100vw; height: 100vh; z-index: 2147483647;
      background: ${colors[0] || "white"}`;
    host.popover = "manual"; // Above everything else.
    const sheet = host.attachShadow({ mode: "closed" }); // Out of reach of the page's styles.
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
    document.documentElement.append(host);
    host.showPopover();
    Promise.all(loads).then(() => { sheetReady = true; });
  }

  function walk(node, parentStyle, inPre) {
    if (used > MAX_USED) return ""; // NetCE's memory is full before this.
    if (node.nodeType === Node.TEXT_NODE) {
      if (muted || parentStyle.visibility !== "visible") return "";
      const text = inPre ? node.data : node.data.replace(/\s+/g, " ");
      used += text.trim().length;
      return escape(text);
    }
    if (node.nodeType !== Node.ELEMENT_NODE || node.namespaceURI.endsWith("svg")) return "";
    const tag = node.tagName, style = getComputedStyle(node), field = isField(node);
    if (!field && (SKIP.has(tag) || style.display === "none" || isTiny(node, style))) return "";
    if (tag === "BR" || tag === "HR") return `<${tag}>`;
    if (tag === "IMG") {
      if (muted) return "";
      const place = style.visibility === "visible" ? addImage(node, style) : "";
      // Shown only as the text of a link without other text.
      const alt = node.closest("a[href]") && (node.alt.trim() || (place && "Image"));
      return place + (alt ? `<img alt="${escape(alt)}">` : "");
    }

    let inner = "";
    if (field) inner = addField(node);
    else if (isButton(node)) inner = addButton(node);
    else {
      const before = muted;
      muted ||= isShortLabel(node);
      for (const child of childrenOf(node)) inner += walk(child, style, inPre || tag === "PRE");
      muted = before;
    }

    if (!inner.trim() && tag !== "TD" && tag !== "TH") return inner;
    const href = tag === "A" && node.hasAttribute("href") && !isButton(node) && shortLink(node);
    if (href) {
      used += href.length;
      inner = `<a href="${escape(href)}">${inner}</a>`;
    }
    if (KEEP.has(tag)) return `<${tag}>${inner}</${tag}>`;
    if (style.display.startsWith("inline")) return style.display === "inline" ? inner : ` ${inner} `;
    if (style.display === "contents") return inner;
    if (isRow(parentStyle)) return ` ${inner} `;
    return tag === "LI" ? `<li>${inner}</li>` : `<div>${inner}</div>`;
  }

  const root = document.body || document.documentElement;
  const html = walk(root, getComputedStyle(root), false);
  if (images.length) showSheet();
  return {
    url: location.href,
    next: number,
    html: `<title>${escape(document.title)}</title>${html}`,
    images: images.map(({ x, y, w, h }) => ({ x, y, w, h })),
  };
})()
