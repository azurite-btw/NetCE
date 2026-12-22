// Runs in the page. Returns what is visible as plain HTML with only the tags that NetCE knows.
(() => {
  const KEEP = new Set("H1 H2 H3 H4 H5 H6 P UL OL DL DT DD TABLE TR TD TH PRE BLOCKQUOTE".split(" "));
  const SKIP = new Set("SCRIPT STYLE TEMPLATE SELECT TEXTAREA IFRAME NOSCRIPT HEAD".split(" "));
  const escape = text => text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/"/g, "&quot;");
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

  function walk(node, parentStyle, inPre) {
    if (node.nodeType === Node.TEXT_NODE) {
      if (parentStyle.visibility !== "visible") return "";
      return escape(inPre ? node.data : node.data.replace(/\s+/g, " "));
    }
    if (node.nodeType !== Node.ELEMENT_NODE || SKIP.has(node.tagName) || node.namespaceURI.endsWith("svg")) return "";
    const tag = node.tagName, style = getComputedStyle(node);
    if (style.display === "none" || isTiny(node, style)) return "";
    if (tag === "BR" || tag === "HR") return `<${tag}>`;
    if (tag === "IMG") return node.alt.trim() ? `<img alt="${escape(node.alt)}">` : "";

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
  return { url: location.href, html: `<title>${escape(document.title)}</title>${html}` };
})()
