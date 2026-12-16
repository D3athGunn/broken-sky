
(function () {
  const NAV = window.WIKI_NAV || { title: 'Wiki', sections: [] };
  let INDEX = window.WIKI_SEARCH || null;    // the search's words: loaded after the first page, or when needed
  if (INDEX) INDEX.forEach(doc => { if (Array.isArray(doc.text)) doc.text = doc.text.join(''); });

  try {
    if (window.parent !== window && window.parent.WIKI_SHELL) { window.parent.location.hash = location.hash || '#home'; return; }
  } catch (e) {  }
  window.WIKI_SHELL = true;

  const ICONS = NAV.icons || {};
  const icon = name => `<svg viewBox="0 0 24 24" aria-hidden="true">${ICONS[name] || ICONS.compass || ''}</svg>`;
  document.querySelectorAll('[data-icon]').forEach(el => { el.innerHTML = icon(el.dataset.icon); });

  const routes = new Map();
  NAV.sections.forEach(s => {
    routes.set(s.route, { id: s.route, title: s.title, href: s.href, section: s, index: -1 });
    s.pages.forEach((p, i) => routes.set(p.id, { id: p.id, title: p.title, href: p.href, section: s, index: i }));
  });
  const first = NAV.sections[0] ? NAV.sections[0].route : null;
  const alias = { home: first };
  NAV.sections.forEach(s => { if (!routes.has(s.id)) alias[s.id] = s.route; });

  const $ = id => document.getElementById(id);
  const navigation = $('navigation'), sidebar = $('sidebar'), scrim = $('scrim'), menuToggle = $('menu-toggle');
  const crumbs = $('breadcrumbs'), reader = $('reader'), steps = $('steps'), prev = $('prev'), next = $('next');
  const position = $('position'), search = $('search'), results = $('search-results');

  const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  const pathOf = href => new URL(href, location.href).pathname;

  let group = null;
  navigation.innerHTML = NAV.sections.map(s => {
    let out = '';
    if (s.group && s.group !== group) { group = s.group; out += `<div class="nav-group">${esc(group)}</div>`; }
    const count = s.pages.length ? `<span class="nav-count">${s.pages.length}</span>` : '';
    return out + `<a class="nav-link" href="#${esc(s.route)}" data-section="${esc(s.id)}">${icon(s.icon)}<span>${esc(s.title)}</span>${count}</a>`;
  }).join('');

  function setMenu(open) {
    sidebar.classList.toggle('open', open);
    scrim.hidden = !open;
    menuToggle.setAttribute('aria-expanded', open ? 'true' : 'false');
    menuToggle.setAttribute('aria-label', open ? 'Close the menu' : 'Open the menu');
  }
  menuToggle.addEventListener('click', () => setMenu(!sidebar.classList.contains('open')));
  scrim.addEventListener('click', () => setMenu(false));

  function parseHash() {
    let raw = location.hash.replace(/^#/, '');
    try { raw = decodeURIComponent(raw); } catch (e) {  }
    let [id, anchor] = raw.split('::');
    if (alias[id]) id = alias[id];
    return { id: routes.has(id) ? id : first, anchor: routes.has(id) ? (anchor || '') : '' };
  }

  function setStep(el, page) {
    if (page) { el.href = '#' + page.id; el.removeAttribute('aria-disabled'); el.title = page.title; }
    else { el.href = '#'; el.setAttribute('aria-disabled', 'true'); el.removeAttribute('title'); }
  }

  
  function paint(id) {
    const page = routes.get(id);
    const sec = page.section;
    navigation.querySelectorAll('.nav-link').forEach(a => {
      if (a.dataset.section === sec.id) a.setAttribute('aria-current', 'page');
      else a.removeAttribute('aria-current');
    });
    const slash = '<span class="crumb-slash">/</span>';
    let trail = `<a class="crumb-root" href="#${esc(first)}">Game wiki</a>${slash}`;
    if (page.index >= 0) {
      trail += `<a href="#${esc(sec.route)}">${esc(sec.title)}</a>${slash}<span class="crumb-current">${esc(page.title)}</span>`;
      steps.hidden = false;
      setStep(prev, sec.pages[page.index - 1]);
      setStep(next, sec.pages[page.index + 1]);
      position.textContent = `${page.index + 1} / ${sec.pages.length}`;
    } else {
      trail += `<span class="crumb-current">${esc(sec.title)}</span>`;
      steps.hidden = true;
    }
    crumbs.innerHTML = trail;
    document.title = (id !== first ? page.title + ' · ' : '') + NAV.title + ' wiki';
  }

  
  function paintForeign(title) {
    navigation.querySelectorAll('.nav-link').forEach(a => a.removeAttribute('aria-current'));
    crumbs.innerHTML = `<a class="crumb-root" href="#${esc(first)}">Game wiki</a><span class="crumb-slash">/</span>`
      + `<span class="crumb-current">${esc(title || 'Game guide')}</span>`;
    steps.hidden = true;
    current = null; currentAnchor = '';
  }

  
  let current = null, currentAnchor = '';
  function load(url) {
    try { reader.contentWindow.location.replace(url); } catch (e) { reader.src = url; }
  }
  function show(force) {
    const { id, anchor } = parseHash();
    if (!id) return;
    paint(id);
    if (force || current !== id || anchor !== currentAnchor) {
      const url = new URL(routes.get(id).href, location.href);
      if (anchor) url.hash = anchor;
      current = id; currentAnchor = anchor;
      load(url.href);
    }
    results.hidden = true;
    setMenu(false);
  }

  
  const byPath = new Map();
  routes.forEach(p => byPath.set(pathOf(p.href), p.id));
  const shellPath = location.pathname;
  const wikiBase = new URL('.', location.href).href;
  function setAddress(id, anchor) {
    const hash = '#' + id + (anchor ? '::' + anchor : '');
    try { history.replaceState(null, '', hash); } catch (e) {  }
  }
  window.addEventListener('message', ev => {
    const d = ev.data;
    if (ev.source !== reader.contentWindow || !d || typeof d.type !== 'string') return;
    if (d.type === 'wiki:here') {
      ev.source.postMessage({ type: 'wiki:shell' }, '*');
      const id = byPath.get(d.path);
      const anchor = typeof d.hash === 'string' ? d.hash : '';
      if (id) {
        if (id !== current || anchor !== currentAnchor) { current = id; currentAnchor = anchor; setAddress(id, anchor); paint(id); }
      } else if (typeof d.title === 'string') {
        paintForeign(d.title.split(' · ')[0]);
      }
    } else if (d.type === 'wiki:go') {
      const id = d.path === shellPath ? (d.hash || first) : byPath.get(d.path);
      if (id && (routes.has(id) || alias[id])) {
        const hash = '#' + id + (d.path !== shellPath && d.hash ? '::' + d.hash : '');
        if (location.hash === hash) show(true); else location.hash = hash;
      } else if (typeof d.href === 'string' && d.href.indexOf(wikiBase) === 0) load(d.href);
    } else if (d.type === 'wiki:key') {
      if (d.key === '/') search.focus();
      else if (d.key === 'Escape') setMenu(false);
    }
  });
  reader.addEventListener('load', () => {
    let href = '', title = '';
    try { href = reader.contentWindow.location.href; title = reader.contentDocument ? reader.contentDocument.title : ''; }
    catch (e) { return;  }
    if (!href || href.indexOf('about:') === 0) return;
    if (!byPath.has(new URL(href).pathname)) paintForeign(title);
  });
  document.addEventListener('click', ev => {
    const a = ev.target.closest && ev.target.closest('a[href^="#"]');
    if (!a || ev.defaultPrevented || ev.button || ev.ctrlKey || ev.metaKey || ev.shiftKey) return;
    if (a.getAttribute('href') === location.hash || (a.getAttribute('href') === '#' + first && !location.hash)) {
      if (a.getAttribute('aria-disabled') === 'true') return;
      ev.preventDefault();
      show(true);
    }
  });

  
  let picked = -1;
  function placeAt(doc, pos) {
    let at = null;
    for (const p of doc.places || []) { if (p[1] <= pos) at = p; else break; }
    return at;
  }
  const holds = (words, q, terms) => words.includes(q) || terms.every(t => words.includes(t));
  function runSearch(q) {
    q = q.trim().toLowerCase().replace(/\s+/g, ' ');
    picked = -1;
    if (q.length < 2) { results.hidden = true; return; }
    const terms = q.split(' ');
    const scored = [];
    (INDEX || []).forEach(doc => {
      const title = doc.title.toLowerCase();
      const places = doc.places || [];
      const heads = doc._heads || (doc._heads = places.map(p => p[2]).join(' · ').toLowerCase());
      const text = doc._low || (doc._low = doc.text.toLowerCase());
      let score = 0;
      for (const t of terms) {
        const times = text.split(t).length - 1;              // a page that says it often comes first among equals
        if (title.includes(t)) score += 8;
        else if (heads.includes(t)) score += 4;
        else if (times) score += 1;
        else { score = 0; break; }
        score += Math.min(times, 10) * 0.15;
      }
      if (!score) return;
      let snippet = '', anchor = '', where = '';
      const phrase = text.indexOf(q);
      const heading = holds(title, q, terms) ? null : places.find(p => holds(p[2].toLowerCase(), q, terms));
      if (heading) {
        anchor = heading[0]; where = heading[2];
        const from = heading[1] + heading[2].length + 1;      // the words under the heading
        snippet = doc.text.slice(from, from + 170) + '…';
        score += 3;
      } else {
        const pos = phrase >= 0 ? phrase : text.indexOf(terms[0]);
        if (pos >= 0) {
          const start = Math.max(0, pos - 50);
          snippet = (start ? '…' : '') + doc.text.slice(start, pos + 120) + '…';
          const at = holds(title, q, terms) && pos < 300 ? null : placeAt(doc, pos);
          if (at) { anchor = at[0]; where = at[2]; }
        } else {
          snippet = doc.lead || '';
        }
      }
      if (phrase >= 0) score += 2;
      scored.push({ doc, score, snippet, anchor, where });
    });
    scored.sort((a, b) => b.score - a.score);
    const mainTerms = terms.filter(t => t.length > 1);
    const keys = [...new Set(mainTerms.length ? mainTerms : terms)].sort((a, b) => b.length - a.length);
    const matches = new RegExp('(' + keys.map(t => t.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')).join('|') + ')', 'ig');
    const mark = s => s.split(matches).map((part, n) => n % 2
      ? '<mark>' + esc(part) + '</mark>' : esc(part)).join('');
    const shown = scored.slice(0, 15);
    results.innerHTML = shown.length
      ? shown.map(r => `<a href="#${esc(r.doc.id + (r.anchor ? '::' + r.anchor : ''))}" role="option"><b><small>${esc(r.doc.section || '')}</small>${mark(r.doc.title)}${r.where ? ` <i>› ${mark(r.where)}</i>` : ''}</b><span>${mark(r.snippet)}</span></a>`).join('')
        + (scored.length > shown.length ? `<div class="more">${scored.length - shown.length} more pages hold it; add a word to narrow the search.</div>` : '')
      : '<div class="empty">Nothing found.</div>';
    results.hidden = false;
  }
  function pick(by) {
    const items = [...results.querySelectorAll('a')];
    if (!items.length) return;
    picked = (picked + by + items.length) % items.length;
    items.forEach((a, i) => a.classList.toggle('on', i === picked));
    items[picked].scrollIntoView({ block: 'nearest' });
  }
  function go(a) {
    const hash = a.getAttribute('href');
    results.hidden = true; search.value = ''; search.blur();
    if (hash === location.hash) show(true); else location.hash = hash;
  }
  
  let loading = null;
  function needIndex() {
    if (INDEX) return Promise.resolve();
    if (!loading) loading = new Promise(done => {
      const s = document.createElement('script');
      s.src = search.dataset.index;
      s.onload = () => {
        INDEX = window.WIKI_SEARCH || [];
        INDEX.forEach(doc => { if (Array.isArray(doc.text)) doc.text = doc.text.join(''); });
        done();
      };
      s.onerror = () => { INDEX = []; done(); };
      document.head.appendChild(s);
    });
    return loading;
  }
  const typed = () => needIndex().then(() => { if (document.activeElement === search || search.value) runSearch(search.value); });
  search.addEventListener('input', typed);
  search.addEventListener('focus', typed);
  reader.addEventListener('load', () => setTimeout(needIndex, 400), { once: true });
  search.addEventListener('keydown', ev => {
    if (ev.key === 'Escape') { results.hidden = true; search.blur(); }
    else if (ev.key === 'ArrowDown') { ev.preventDefault(); pick(1); }
    else if (ev.key === 'ArrowUp') { ev.preventDefault(); pick(-1); }
    else if (ev.key === 'Enter') {
      const a = results.querySelector('a.on') || results.querySelector('a');
      if (a && !results.hidden) { ev.preventDefault(); go(a); }
    }
  });
  results.addEventListener('click', ev => {
    const a = ev.target.closest('a');
    if (!a) return;
    ev.preventDefault();
    go(a);
  });
  document.addEventListener('click', ev => { if (!ev.target.closest('.search-wrap')) results.hidden = true; });
  document.addEventListener('keydown', ev => {
    if (ev.key === '/' && document.activeElement !== search && !/input|textarea|select/i.test(document.activeElement.tagName)) { ev.preventDefault(); search.focus(); }
    if (ev.key === 'Escape') setMenu(false);
  });

  window.addEventListener('hashchange', () => show());
  show();
})();
