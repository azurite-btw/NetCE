  // Part of page.js. Keeps the places where Chrome puts everything, like a text version of a screenshot. chrome.py
  // makes the page PAGE_W wide, and font.py gives it letters as wide as NetCE's, so two pixels here are one of NetCE's.
  const PAGE_W = 608, PAIR_W = 270, LINE_H = 10, ROW_H = 22, SPACE = 6; // ROW_H is one line of the page and LINE_H one of NetCE, SPACE the width of a space.
  const SAME_ROW = 13, SAME_LINE = 4, BLANK_ROW = 30; // Closer than this is the same row, the same line of text, and farther apart leaves an empty one.
  const MAX_SIZE = 9500, MAX_LINKS = 150, SAME_LINKS = 8, MAX_ROWS = 5000; // Below the limits in page.c.
  const LAYOUT_STYLE = `*, *::before, *::after { font: 16px/22px NetCE !important; letter-spacing: 0 !important; word-spacing: 0 !important;
      text-transform: none !important; animation: none !important; transition: none !important; text-indent: 0 !important;
      hyphens: none !important; -webkit-line-clamp: none !important; max-width: 100vw !important; min-width: 0 !important }
    h1, h1 *, h2, h2 *, h3, h3 *, h4, h4 *, h5, h5 *, h6, h6 * { font-weight: 700 !important }
    sup, sub { vertical-align: baseline !important } pre, pre * { white-space: pre-wrap !important }`;
  const NARROW_STYLE = "* { white-space: normal !important } pre, pre * { white-space: pre-wrap !important }"; // If the page is still too wide.
  const NOTICES = "#centralNotice, #siteNotice"; // Of Wikipedia, which fill several screens.
  const ASCII = { "Æ": "AE", "æ": "ae", "Ø": "O", "ø": "o", "ß": "ss", "Ð": "D", "ð": "d", "Þ": "T", "þ": "t", "Ł": "L", "ł": "l", "ı": "i",
    "×": "x", "÷": "/", "·": "-", "•": "-", "…": "...", "©": "(c)", "®": "(R)", "™": "TM", "€": "EUR", "°": "deg", "‘": "'", "’": "'", "“": '"',
    "”": '"', "«": '"', "»": '"', "‹": "<", "›": ">", "←": "<-", "→": "->" };
  // Bing without everything but the search box, All and Images, the results, and the page numbers.
  const BING_STYLE = `.b_scopebar li:not(#b-scopeListItem-web, #b-scopeListItem-images), #b_header #id_h, #id_sc, #b_skip_to_content, #b_a11y_feedback,
    #sb_sbi, #b_tween, #fltIdtCon, #rfPane, #miniheader, #fbpgbt, #b_footer, .b_ad, .b_algo .tpic, .b_algo .tpmeta, .b_algoReadMore, .scperslbl
    { display: none !important }`;
  // Icons for what NetCE can't do, like sending pictures and sound.
  const USELESS = /\b(search|add|create|upload)\b.*\b(images?|photos?|pictures?)\b|\bvoice\b|\bmicrophone\b|\bcamera\b|^profile picture$|\brewards$/i;
  let rows = [], starts = [0]; // starts has the first row of each part that is known.

  // As put_code() in html.c does it, so that the width is known. Leaves out icons.
  const ascii = text => plain(text).normalize("NFD").replace(/[\p{M}\p{Cf}\p{Co}\u{10000}-\u{10FFFF}]/gu, "")
    .replace(/\s/g, " ").replace(/[\u2010-\u2015]/g, "-").replace(/[^ -~]/g, c => ASCII[c] ?? "?");
  const lengthOf = (text, bold) => [...text].reduce((sum, c) => sum + (bold && /[mwMW]/.test(c) ? 9 : +WIDTHS[c.charCodeAt(0) - 32] + bold), 0);

  // Finds what is visible, and where. Returns false if this does not show enough of the page.
  function findRows() {
    const items = [];
    let shown = 0, lost = 0, skipped = 0;

    const add = (item, around) => {
      const { clip } = around;
      if (item.y < 0 || item.y < clip[1] || item.y > clip[3] || item.x + 2 < clip[0] || item.x >= clip[2] || item.right <= 0) return false;
      if (item.x >= PAGE_W) {
        lost += item.text?.length || 0;
        return false;
      }
      shown += item.text?.length || 0;
      items.push(item);
      return true;
    };

    function addText(node, around) {
      if (!node.data.trim() || around.style.visibility !== "visible") return;
      const range = document.createRange(), found = [];
      const take = (start, end) => {
        range.setStart(node, start);
        range.setEnd(node, end);
        const boxes = [...range.getClientRects()].filter(box => box.width);
        if (!boxes.length) return;
        const text = node.data.slice(start, end), y = boxes[0].top + boxes[0].height / 2 + around.top;
        if (boxes.some(box => Math.abs(box.top - boxes[0].top) > 4)) {
          const parts = /\s/.test(text.trim()) ? [...text.matchAll(/\S+/g)] : end - start > 1 && end - start < 1000 ? [...text].map((c, i) => ({ 0: c, index: i })) : [];
          for (const part of parts) take(start + part.index, start + part.index + part[0].length);
          return;
        }
        const last = found.at(-1), x = boxes[0].left, right = boxes.at(-1).right;
        if (last && Math.abs(last.y - y) < 4 && x >= last.right - 2) {
          last.text += (x - last.right > 2 && !/\s$/.test(last.text) ? " " : "") + text;
          last.right = right;
        } else found.push({ x, right, y, text });
      };
      take(node.data.search(/\S/), node.data.trimEnd().length); // The space after a word is also as wide as a letter.
      for (const { x, right, y, text } of found) {
        let letters = ascii(clean(text));
        if (!letters.trim()) continue;
        if (around.raised) letters = `^${letters}`;
        const { button } = around, first = button && !button.shown;
        if (add({ x, right, y, text: letters, node: node.parentElement, block: around.block, link: around.link, heading: around.heading, button: first && button.node }, around) && button) button.shown = true;
      }
    }

    function addPicture(node, box, style, around) {
      const link = !/^image result for /i.test(node.alt) && around.link && !around.link.textContent.trim() && !named.has(around.link) && around.link;
      let text = link && cut(ascii(clean(node.alt)), 47);
      const isLarge = box.width >= 40 && box.height >= (link ? 46 : 24) && room >= MIN_ROOM && (node.currentSrc || node.src);
      if (isLarge) add({ x: box.left, right: box.right, y: box.top + around.top + ROW_H / 2, picture: node, style, lower: link ? ROW_H : 0 }, around);
      if (!link || !isLarge && !text) return;
      named.add(link);
      if (!isLarge && lengthOf(text, false) > box.width) text = text.split(" ")[0]; // An icon.
      // Below its picture, not below the next one too.
      if (isLarge && lengthOf(text, false) * 2 > box.width) {
        while (text && lengthOf(`${text}...`, false) * 2 > box.width) text = text.slice(0, -1);
        text = text.trim() && `${text.trim()}...`;
      }
      const y = isLarge ? box.bottom - ROW_H / 2 : box.top + box.height / 2;
      add({ x: box.left, right: box.right, y: y + around.top, text: text || "Image", node, link }, around);
    }

    function addLines(box, style, around) {
      const side = name => parseFloat(style[`border${name}Width`]) && style[`border${name}Style`] !== "none" && !/, 0\)$/.test(style[`border${name}Color`]);
      if (box.width < PAGE_W / 2) return;
      if (side("Top")) add({ x: box.left, right: box.right, y: box.top + around.top, rule: true }, around);
      if (side("Bottom")) add({ x: box.left, right: box.right, y: box.bottom + around.top, rule: true }, around);
    }

    function visit(node, around) {
      if (items.length > MAX_ROWS * 4) return;
      if (node.nodeType === Node.TEXT_NODE) {
        addText(node, around);
        return;
      }
      if (node.nodeType !== Node.ELEMENT_NODE || node.namespaceURI.endsWith("svg")) return;
      const tag = node.tagName, style = getComputedStyle(node), field = isField(node);
      if (!field && (SKIP.has(tag) && tag !== "IFRAME" || style.display === "none" || isTiny(node, style))) return;
      const box = node.getBoundingClientRect(), isFixed = style.position === "fixed";
      // Text that fades in later counts, but not menus that are only transparent.
      if (style.opacity === "0" && /absolute|fixed/.test(style.position) && !field) return;
      // Of what stays on screen, only a menu at the top has a place on the page. What one can type into is too important to leave out.
      if (isFixed && (box.top > 5 || box.height > 200)
        && ![...node.querySelectorAll("input, textarea, [contenteditable]")].some(inner => fieldType(inner) === "text" && isField(inner))
        || node.matches(NOTICES)) {
        skipped += clean(node.innerText).length;
        return;
      }
      const top = isFixed ? 0 : around.top;
      around = { ...around, style, top, block: /^(inline|contents)$/.test(style.display) ? around.block : node };
      const place = { x: box.left, right: box.right, y: box.top + box.height / 2 + top, node };
      if (field) {
        const type = fieldType(node), seen = type === "text" || type === "select" ? box : target(node).getBoundingClientRect();
        // Its label is text of its own.
        const named = type !== "text" && type !== "select" && [...node.labels || []].some(isUsable);
        add({ ...place, x: seen.left, right: seen.right, y: (type === "text" ? seen.top + Math.min(ROW_H * 1.5, seen.height) / 2 : seen.top + seen.height / 2) + top, field: type, named }, around);
        return;
      }
      if (/^I?FRAME$/.test(tag)) {
        const link = /<a href=.*<\/a>/.exec(addFrame(node))?.[0];
        if (link) add({ ...place, y: box.top + top + ROW_H / 2, frame: link, text: ascii(textOf(link)) }, around);
        return;
      }
      const math = mathOf(node);
      if (math) {
        const text = style.visibility === "visible" && ascii(clean(formula(math)));
        if (text) add({ ...place, text, link: around.link, heading: around.heading }, around);
        return;
      }
      if (tag === "IMG") {
        if (style.visibility === "visible" && box.width > 1) addPicture(node, box, style, around);
        return;
      }
      if (tag === "HR") {
        add({ ...place, rule: true }, around);
        return;
      }
      if (style.visibility === "visible") addLines(box, style, around);
      if (style.display === "list-item" && style.listStyleType !== "none" && style.visibility === "visible" && node.textContent.trim()) {
        const text = /decimal/.test(style.listStyleType) ? `${node.value || [...node.parentElement.children].indexOf(node) + 1}.` : "-";
        const right = box.left - SPACE;
        add({ x: Math.max(0, right - lengthOf(text, false) * 2), right, y: box.top + top + parseFloat(style.paddingTop) + ROW_H / 2, text, node }, around);
      }
      if ((style.overflowX !== "visible" || style.overflowY !== "visible") && style.display !== "inline" && node !== root && node !== document.documentElement) {
        const [left, upper, right, lower] = around.clip;
        around.clip = [Math.max(left, box.left), Math.max(upper, box.top + top), Math.min(right, box.right), Math.min(lower, box.bottom + top)];
      }
      if (tag === "A" && node.hasAttribute("href")) {
        if (/^#/.test(node.getAttribute("href")) && /^(skip|jump) to/i.test(clean(node.textContent))) return;
        if (!isButton(node) && shortLink(node)) around.link = node;
      }
      if (/^H[1-6]$/.test(tag)) around.heading = true;
      if (tag === "SUP") around.raised = /^[-−+]?(\d{1,3}|[nxk])$/.test(clean(node.textContent)); // A power, not a footnote.
      const button = !around.button && !around.link && isButton(node) && { node, shown: false };
      if (button && !/\S\s+\S/.test(node.innerText) && USELESS.test(nameOf(node) || clean(node.title || node.querySelector("img[alt]")?.alt))) return;
      if (button) around.button = button;
      for (const child of childrenOf(node)) visit(child, around);
      if (button && !button.shown && isUsable(node)) add({ ...place, button: node }, around); // An icon, or an <input>.
    }

    named.clear();
    visit(root, { clip: [-1e9, -1e9, 1e9, 1e9], top: scrollY, link: null, button: null, heading: false, raised: false, style: rootStyle });
    const rest = clean(root.innerText).length - skipped;
    if (!shown || lost > shown / 5 || shown < rest * 0.5 || shown < 300 && skipped > shown) return false;

    items.sort((a, b) => a.y - b.y || a.x - b.x);
    rows = [];
    let row = null;
    for (const item of items) {
      const isSame = row && !item.rule && !row[0].rule && item.y - row[0].y < SAME_ROW
        && !row.some(other => item.x < other.right - 4 && other.x < item.right - 4);
      if (isSame) {
        row.push(item);
        continue;
      }
      // The start of its line may have fit next to the line above.
      const isStart = other => item.block && other.block === item.block && item.y - other.y < SAME_LINE && other.y - row[0].y >= SAME_LINE;
      const line = row?.filter(isStart) || [];
      if (line.length) rows[rows.length - 1] = row.filter(other => !isStart(other));
      rows.push(row = [...line, item]);
    }
    for (const row of rows) row.sort((a, b) => a.x - b.x);
    rows.length = Math.min(rows.length, MAX_ROWS);
    starts = [0];
    return true;
  }

  // At least the memory that NetCE needs for a row.
  function sizeOf(row, recent) {
    let size = 2;
    for (const { text, link, button, field, node, frame } of row) {
      size += 6 + (text?.length || 0);
      if (link || frame) {
        const href = link ? hrefs(link) : frame;
        if (!recent.includes(href)) size += href.length + 1;
      } else if (button) size += 14 + (text ? 0 : 30);
      else if (field) size += 60 + (field === "select" ? [...node.options].slice(0, MAX_OPTIONS).reduce((sum, option) => sum + Math.min(30, option.label.length) + 1, 0) : (node.value ?? node.innerText).length);
    }
    return size;
  }

  const known = new Map(); // The addresses of links.
  function hrefs(link) {
    if (!known.has(link)) known.set(link, shortLink(link));
    return known.get(link);
  }

  // NetCE can't open such addresses, but Chrome can if the link works like a button.
  const isLong = link => new URL(hrefs(link), document.baseURI).href.length > 127;

  // Returns the HTML of an item, and its width in NetCE's pixels.
  function draw(item, bold) {
    if (item.frame) return [item.frame, lengthOf(item.text, bold)];
    if (item.field) {
      const html = addField(item.node);
      return [item.named ? html.replace(/ label="[^"]*"/, "") : html, 13 + (item.named ? 0 : widthOf(html))];
    }
    if (item.button) {
      const html = addButton(item.button), number = /<netcebutton n=\d+>/.exec(html || "")?.[0];
      const text = item.text || number && ascii(textOf(html).split(/ and | & /)[0]);
      if (!number) return html === "" && !item.text ? ["", 0] : [escape(text || ""), lengthOf(text || "", bold)];
      return [`${number}${escape(text)}</netcebutton>`, lengthOf(text, bold) + 8];
    }
    if (item.link && isLong(item.link)) {
      controls.set(number, item.link);
      return [`<netcebutton n=${number++}>${escape(item.text)}</netcebutton>`, lengthOf(item.text, bold) + 8];
    }
    const text = escape(item.text), href = item.link && hrefs(item.link);
    return [href ? `<a href="${escape(href)}">${text}</a>` : text, lengthOf(item.text, bold)];
  }

  // The same for a field with a box, which fills the space it has on the page.
  function drawBox(item, x) {
    const w = Math.min(LINE_W - x, Math.max(24, Math.round((item.right - item.x) / 2)));
    return [addField(item.node).replace(/>$/, ` wide=${w}>`), w];
  }

  // Returns the first rows from start on that fit into NetCE's memory, and where the next part starts.
  function drawRows(start) {
    let html = "", size = 0, links = 0, line = 0, free = 0, before = null, rule = false, last = start;
    const recent = [], taken = []; // The lines that images fill.
    const end = () => { html += "<netcerow>"; line++; };
    for (; last < rows.length; last++) {
      const row = rows[last];
      if (row[0].rule) {
        rule = true;
        continue;
      }
      const more = sizeOf(row, recent), count = row.filter(item => item.link || item.button || item.field || item.frame).length;
      if (line && (size + more > MAX_SIZE || links + count > MAX_LINKS || images.length > MAX_IMAGES - 5 || fields > MAX_FIELDS - 5)) break;
      size += more;
      links += count;
      used = size;
      const isFar = before !== null && row[0].y - before > BLANK_ROW, right = item => item.right / 2, left = item => item.x / 2;
      let wanted = line + (isFar ? 1 : 0);
      const hasBox = row.some(item => item.field === "text" || item.field === "select");
      if (hasBox && line && !isFar) wanted++; // It reaches into the line above.
      wanted = Math.max(wanted, free);
      for (const { x, right: edge, until } of taken) if (row.some(item => left(item) < edge && right(item) > x)) wanted = Math.max(wanted, until);
      if (rule && line && wanted > line && !taken.some(({ until }) => until > line)) {
        html += "<HR>";
        line++;
      }
      while (line < wanted) end();
      rule = false;
      before = row.at(-1).y;
      const texts = row.filter(item => !item.picture), bold = texts.length > 0 && texts.every(item => item.heading);
      if (bold) html += "<netceh>";
      let edge = 0, wasRight = null, twin = null, block = null, wasButton = false, lastLink = null;
      for (const item of row) {
        if (item.picture) {
          const place = Math.max(0, Math.round(left(item) / 2) * 2), shrunk = Math.min(1, (item.right - item.x) / item.picture.offsetWidth);
          const picture = addImage(item.picture, item.style, 0.5 * shrunk, item.lower);
          const [, w, h] = /w=(\d+) h=(\d+)/.exec(picture) || [];
          if (!picture) continue;
          const x = Math.min(place, LINE_W - w);
          html += picture.replace(">", ` x=${x + 1}>`);
          taken.push({ x, right: x + +w, until: line + Math.ceil((+h + 2) / LINE_H) });
          continue;
        }
        if (twin && twin.text === item.text && item.text && Math.abs(item.x - twin.x) < 4) continue; // Such as a shadow.
        twin = item;
        marks.push([used, item.node || item.link || root]);
        const gap = wasRight === null ? Infinity : item.x - wasRight;
        let x = Math.max(0, Math.round((left(item) - (item.button && item.text ? 4 : 0)) / 4) * 4), space = "";
        const isBox = item.field === "text" || item.field === "select", [early, needed] = isBox ? [" ", 24] : draw(item, bold);
        if (!early) continue;
        if (gap < SPACE + 4 && !(item.button && wasButton)) {
          space = gap > 2 || item.block !== block ? " " : ""; // Cells of a table can touch.
          x = edge + (space ? 3 + bold : 0);
        } else {
          if (edge) x = Math.max(x, Math.ceil((edge + 4) / 4) * 4);
          const most = Math.max(0, Math.floor((LINE_W - needed) / 4) * 4); // Farther right, it would not fit.
          if (x > most) x = Math.max(edge && Math.ceil((edge + 4) / 4) * 4, most);
          if (edge && x + Math.min(needed, 110) > LINE_W) {
            end();
            x = most;
          }
          if (x >= 4) space = `<TD x=${x}>`;
        }
        const [part, width] = isBox ? drawBox(item, x) : [early, needed];
        if (!part) continue;
        // Words with styles of their own can be parts of one link.
        const joins = item.link && item.link === lastLink && !space.trim() && !item.button && !isLong(item.link) && html.endsWith("</a>");
        html = joins ? html.slice(0, -4) + space + part.slice(part.indexOf(">") + 1) : html + space + part;
        lastLink = item.link;
        edge = x + width;
        wasRight = item.right;
        block = item.block;
        wasButton = !!item.button;
        const href = item.link && hrefs(item.link);
        if (href && !recent.includes(href)) recent.push(href);
        if (recent.length > SAME_LINKS) recent.shift();
      }
      end();
      if (hasBox) free = line + 1; // And into the line below.
    }
    for (const { until } of taken) while (line < until) end();
    return [html, last];
  }

  // Returns the wanted part of the page for chrome.py, or the first one if the page is no longer at address.
  function drawPart(wanted, address) {
    if (address.split("#")[0] !== location.href.split("#")[0]) wanted = 0;
    let html, next, part = 0;
    for (;; part++) {
      controls.clear();
      same.clear();
      images.length = marks.length = fields = buttons = used = 0;
      [html, next] = drawRows(starts[part]);
      if (next < rows.length) starts[part + 1] = next;
      if (part === wanted || next >= rows.length) break;
    }
    host?.remove();
    const turn = (label, to) => {
      parts.set(number, to);
      controls.set(number, root); // It stays as long as the page.
      return `<netcebutton n=${number++}>${label}</netcebutton>`;
    };
    parts.clear();
    if (part) html = `${turn("Previous part", part - 1)}<netcerow><netcerow>${html}`;
    if (next < rows.length) html += `<netcerow>${turn("Next part", part + 1)}<netcerow>`;
    return { ...result(html), part };
  }

  // Returns whether this page can be shown like this. If not, it stays as it was.
  async function layOut(regular, bold) {
    if ([...document.querySelectorAll("dialog[open], [aria-modal=true]")].some(isUsable) || document.querySelector("frameset")) return false;
    const fonts = await Promise.all([[regular, "100 500"], [bold, "501 900"]].map(([data, weight]) =>
      new FontFace("NetCE", Uint8Array.from(atob(data), c => c.charCodeAt(0)).buffer, { weight }).load()));
    fonts.forEach(font => document.fonts.add(font));
    const sheets = [new CSSStyleSheet(), new CSSStyleSheet()], roots = [document];
    sheets[0].replaceSync(LAYOUT_STYLE + (/(^|\.)bing\.com$/.test(location.hostname) ? BING_STYLE : ""));
    for (const root of roots) {
      for (const node of root.querySelectorAll("*")) if (node.shadowRoot) roots.push(node.shadowRoot);
    }
    for (const root of roots) root.adoptedStyleSheets = [...root.adoptedStyleSheets, ...sheets];
    const narrowed = new Map(); // With their own styles.
    try {
      const wait = () => new Promise(end => requestAnimationFrame(() => setTimeout(end, 100))); // Some scripts place things themselves.
      await wait();
      // A page with enough text is read early, maybe before its styles are there.
      for (let i = 0; i < 10 && [...document.querySelectorAll("link[rel=stylesheet]")].some(link => !link.sheet && !link.disabled && matchMedia(link.media).matches); i++) await wait();
      if (document.documentElement.scrollWidth > PAGE_W + 8) {
        sheets[1].replaceSync(NARROW_STYLE);
        await wait();
        // What begins farther right still reaches out of the page.
        for (let i = 0; i < 4; i++) {
          const wide = [...root.querySelectorAll("*")].map(node => [node, node.getBoundingClientRect()])
            .filter(([node, { left, right }]) => left > 0 && left < PAGE_W / 2 && right > PAGE_W && !narrowed.has(node));
          if (!wide.length) break;
          for (const [node, { left }] of wide) {
            narrowed.set(node, node.getAttribute("style"));
            node.style.setProperty("max-width", `${Math.floor(PAGE_W - left)}px`, "important");
            node.style.setProperty("box-sizing", "border-box", "important");
          }
        }
      }
      // Two pictures in a row, if they are only a little too wide for that.
      const pictures = [...root.querySelectorAll("img")].filter(({ offsetWidth }) => offsetWidth > PAGE_W / 2 - 10 && offsetWidth < PAIR_W * 1.25);
      if (pictures.length > 1) {
        for (const picture of pictures) {
          for (let node = picture; node && node.offsetWidth < PAIR_W * 1.25; node = node.parentElement) {
            if (narrowed.has(node)) continue;
            narrowed.set(node, node.getAttribute("style"));
            node.style.setProperty("max-width", `${PAIR_W}px`, "important");
          }
        }
        await wait();
      }
      return findRows();
    } finally {
      for (const [node, style] of narrowed) style === null ? node.removeAttribute("style") : node.setAttribute("style", style);
      for (const root of roots) root.adoptedStyleSheets = root.adoptedStyleSheets.filter(sheet => !sheets.includes(sheet));
      fonts.forEach(font => document.fonts.delete(font));
    }
  }
