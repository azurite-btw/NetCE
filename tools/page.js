// Runs in the page. Returns what is visible as plain HTML with only the tags that NetCE knows. Then it covers
// the page with a sheet of its images, in the size NetCE shows them, for a screenshot. ROOM is what they may take
// in NetCE's memory, at half a byte per pixel.
(async () => {
  const MAX_IMAGES = 13, MAX_W = 280, MAX_H = 120, MAX_PIXELS = 16000, COLUMNS = 3; // As in images.h.
  const images = [];
  let room = ROOM;
  const KEEP = new Set("H1 H2 H3 H4 H5 H6 P UL OL DL DT DD TABLE TR TD TH PRE BLOCKQUOTE".split(" "));
  const SKIP = new Set("SCRIPT STYLE TEMPLATE SELECT TEXTAREA IFRAME NOSCRIPT HEAD".split(" "));
  const escape = text => text.replace(/\x01/g, "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/"/g, "&quot;");
  // NetCE resolves links against its own address, which can't be longer than 127 characters.
  const fullLinks = document.querySelector("base[href]") || location.href.length > 127;

  function isRow(style) {
    return /flex/.test(style.display) && !/column/.test(style.flexDirection);
  }

  // Text for screen readers is often kept in a box of one pixel.
  function isTiny(element, style) {
    if (style.position !== "absolute" || style.overflow === "visible") return false;
    const box = element.getBoundingClientRect();
    return box.width <= 1 && box.height <= 1;
  }

  // Returns a mark that becomes a tag when the image has loaded.
  function addImage(node, style) {
    const box = node.getBoundingClientRect(), src = node.currentSrc || node.src;
    if (!src || box.width < 40 || box.height < 24 || images.length === MAX_IMAGES) return "";
    const scale = Math.min(1, MAX_W / box.width, MAX_H / box.height, Math.sqrt(MAX_PIXELS / (box.width * box.height)));
    const w = Math.max(8, Math.floor(box.width * scale / 2) * 2), h = Math.max(8, Math.floor(box.height * scale));
    if (w / 2 * h > room) return "";
    room -= w / 2 * h;
    images.push({ src, w, h, fit: style.objectFit });
    return `\x01${images.length - 1}\x01`;
  }

  async function showSheet() {
    const colors = [document.body, document.documentElement].filter(Boolean)
      .map(element => getComputedStyle(element).backgroundColor).filter(color => !/, 0\)$/.test(color));
    const host = document.createElement("div");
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
      return copy.decode().then(() => { image.loaded = true; }, () => {});
    });
    document.documentElement.append(host);
    host.showPopover();
    await Promise.race([Promise.all(loads), new Promise(done => setTimeout(done, 4000))]);
  }

  function walk(node, parentStyle, inPre) {
    if (node.nodeType === Node.TEXT_NODE) {
      if (parentStyle.visibility !== "visible") return "";
      return escape(inPre ? node.data : node.data.replace(/\s+/g, " "));
    }
    if (node.nodeType !== Node.ELEMENT_NODE || SKIP.has(node.tagName) || node.namespaceURI.endsWith("svg")) return "";
    const tag = node.tagName, style = getComputedStyle(node);
    if (style.display === "none" || isTiny(node, style)) return "";
    if (tag === "BR" || tag === "HR") return `<${tag}>`;
    if (tag === "IMG") {
      const place = style.visibility === "visible" ? addImage(node, style) : "";
      const alt = node.alt.trim() || (place && "Image"); // Shown only as the text of a link without other text.
      return place + (alt ? `<img alt="${escape(alt)}">` : "");
    }

    let children = node.childNodes;
    if (node.shadowRoot) children = node.shadowRoot.childNodes;
    else if (tag === "SLOT" && node.assignedNodes().length) children = node.assignedNodes({ flatten: true });
    let inner = "";
    for (const child of children) inner += walk(child, style, inPre || tag === "PRE");

    if (!inner.trim() && tag !== "TD" && tag !== "TH") return inner;
    const href = tag === "A" && node.getAttribute("href");
    if (href) inner = `<a href="${escape(fullLinks ? node.href : href)}">${inner}</a>`;
    if (KEEP.has(tag)) return `<${tag}>${inner}</${tag}>`;
    if (style.display.startsWith("inline")) return style.display === "inline" ? inner : ` ${inner} `;
    if (style.display === "contents") return inner;
    if (isRow(parentStyle)) return ` ${inner} `;
    return tag === "LI" ? `<li>${inner}</li>` : `<div>${inner}</div>`;
  }

  const root = document.body || document.documentElement;
  const html = walk(root, getComputedStyle(root), false);
  if (images.length) await showSheet();
  return {
    url: location.href,
    html: `<title>${escape(document.title)}</title>` + html.replace(/\x01(\d+)\x01/g, (_, i) =>
      images[i].loaded ? `<netceimg w=${images[i].w} h=${images[i].h}>` : ""),
    images: images.filter(image => image.loaded).map(({ x, y, w, h }) => ({ x, y, w, h })),
  };
})()
