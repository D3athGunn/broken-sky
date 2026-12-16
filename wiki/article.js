
(function () {
  const $$ = (sel, root) => Array.from((root || document).querySelectorAll(sel));
  const isPicture = url => /\.(webp|png|jpe?g|gif|avif)$/i.test(url.split(/[?#]/)[0]);
  const isFilm = url => /\.(mp4|webm|mov|m4v)$/i.test(url.split(/[?#]/)[0]);
  const ICON_CLOSE = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 6l12 12M18 6 6 18"/></svg>';

  function revealEntry() {
    const entry = document.getElementById(location.hash.slice(1));
    if (!entry || entry.tagName !== 'DETAILS') return;
    entry.open = true;
    entry.scrollIntoView({ block: 'start' });
  }
  window.addEventListener('hashchange', revealEntry);
  revealEntry();

  $$('.article h2[id], .article h3[id]').forEach(h => {
    if (h.closest('.wiki-sections') || h.classList.contains('group')) return;
    const a = document.createElement('a');
    a.className = 'anchor';
    a.href = '#' + h.id;
    a.textContent = '#';
    a.setAttribute('aria-label', 'Link to this heading');
    h.appendChild(a);
  });

  
  const players = $$('audio, video');
  players.forEach(m => { m.volume = m.tagName === 'AUDIO' ? 0.25 : 0.35; });
  document.addEventListener('play', ev => {
    const t = ev.target;
    if (!(t instanceof HTMLMediaElement)) return;
    $$('audio, video').forEach(o => { if (o !== t && !o.paused) o.pause(); });
  }, true);
  let sharing = false;
  document.addEventListener('volumechange', ev => {
    const t = ev.target;
    if (sharing || !(t instanceof HTMLAudioElement)) return;
    sharing = true;
    $$('audio').forEach(o => { if (o !== t) { o.volume = t.volume; } });
    sharing = false;
  }, true);

  
  const imgs = $$('.article img:not(.no-zoom)');
  const lb = document.createElement('div');
  lb.className = 'lb';
  lb.setAttribute('role', 'dialog');
  lb.setAttribute('aria-modal', 'true');
  lb.setAttribute('aria-label', 'Picture viewer');
  lb.innerHTML = '<div class="lb-bar"><span class="count"></span><span class="cap"></span>' +
    '<button type="button" data-a="prev" aria-label="Previous picture">←</button>' +
    '<button type="button" data-a="next" aria-label="Next picture">→</button>' +
    '<button type="button" data-a="full" hidden>Full size</button>' +
    '<button type="button" data-a="size">Actual size</button>' +
    '<a data-a="open" target="_blank" rel="noopener">Open</a>' +
    '<a data-a="dl" download>Download</a>' +
    `<button type="button" class="x" data-a="close" aria-label="Close the picture">${ICON_CLOSE}</button></div>` +
    '<div class="lb-stage"><img alt=""></div>' +
    '<button type="button" class="lb-side prev" data-a="prev" aria-label="Previous picture">‹</button>' +
    '<button type="button" class="lb-side next" data-a="next" aria-label="Next picture">›</button>';
  document.body.appendChild(lb);
  const big = lb.querySelector('.lb-stage img');
  const cap = lb.querySelector('.cap');
  const count = lb.querySelector('.count');
  const dl = lb.querySelector('[data-a="dl"]');
  const openLink = lb.querySelector('[data-a="open"]');
  const sizeBtn = lb.querySelector('[data-a="size"]');
  const fullBtn = lb.querySelector('[data-a="full"]');
  let at = 0, opener = null, loose = null, showingFull = false;

  function captionOf(im) {
    const fig = im && im.closest('figure');
    const fc = fig && fig.querySelector('figcaption');
    if (fc) {
      const b = fc.querySelector('b');
      return (b ? b.textContent.trim() : fc.textContent.trim().split('\n')[0]) || im.alt || '';
    }
    return (im && im.alt) || '';
  }
  function render() {
    lb.classList.remove('actual');
    sizeBtn.textContent = 'Actual size';
    if (loose) {                                               // a large file opened from a link of its own
      big.src = loose.url; big.alt = loose.title;
      dl.href = openLink.href = loose.url;
      cap.textContent = loose.title;
      count.textContent = '';
      fullBtn.hidden = true;
      lb.classList.add('single');
      return;
    }
    lb.classList.toggle('single', imgs.length === 1);
    const im = imgs[at];
    const preview = im.currentSrc || im.src;
    const original = im.dataset.original || '';
    big.src = showingFull && original ? original : preview;
    big.alt = im.alt || '';
    dl.href = openLink.href = original || preview;
    fullBtn.hidden = !original;
    fullBtn.textContent = showingFull ? 'Preview' : 'Full size';
    count.textContent = `${at + 1} / ${imgs.length}`;
    cap.textContent = captionOf(im);
    const ahead = imgs[(at + 1) % imgs.length];               // have the next one ready
    if (ahead && ahead !== im) { const pre = new Image(); pre.src = ahead.currentSrc || ahead.src; }
  }
  function openPicture(i, full) {
    loose = null; at = i; showingFull = !!full;
    opener = document.activeElement;
    render();
    lb.classList.add('open');
    document.documentElement.classList.add('modal-on');
    lb.querySelector('[data-a="close"]').focus();
  }
  function openLoose(url, title) {
    loose = { url, title: title || decodeURIComponent(url.split('/').pop()) };
    opener = document.activeElement;
    render();
    lb.classList.add('open');
    document.documentElement.classList.add('modal-on');
    lb.querySelector('[data-a="close"]').focus();
  }
  function closePicture() {
    lb.classList.remove('open');
    document.documentElement.classList.remove('modal-on');
    big.removeAttribute('src');
    if (opener && opener.focus) opener.focus({ preventScroll: true });
  }
  function step(d) {
    if (loose || imgs.length < 2) return;
    at = (at + d + imgs.length) % imgs.length;
    showingFull = false;
    render();
  }
  function toggleSize() { const on = lb.classList.toggle('actual'); sizeBtn.textContent = on ? 'Fit to window' : 'Actual size'; }

  imgs.forEach((im, i) => {
    im.tabIndex = 0;
    im.setAttribute('role', 'button');
    if (!im.getAttribute('aria-label')) im.setAttribute('aria-label', (im.alt ? im.alt + ': ' : '') + 'open the picture large');
    im.addEventListener('click', ev => { if (im.closest('a')) ev.preventDefault(); openPicture(i); });
    im.addEventListener('keydown', ev => { if (ev.key === 'Enter' || ev.key === ' ') { ev.preventDefault(); openPicture(i); } });
  });
  lb.addEventListener('click', ev => {
    const a = ev.target.closest('[data-a]');
    if (a) {
      const k = a.dataset.a;
      if (k === 'close') closePicture();
      else if (k === 'prev') step(-1);
      else if (k === 'next') step(1);
      else if (k === 'size') toggleSize();
      else if (k === 'full') { showingFull = !showingFull; render(); }
      return;
    }
    if (ev.target === big) toggleSize();
    else if (ev.target.classList.contains('lb-stage')) closePicture();
  });
  let startX = null, startY = 0;
  lb.addEventListener('touchstart', ev => { if (ev.touches.length === 1 && !lb.classList.contains('actual')) { startX = ev.touches[0].clientX; startY = ev.touches[0].clientY; } else startX = null; }, { passive: true });
  lb.addEventListener('touchend', ev => {
    if (startX == null) return;
    const dx = ev.changedTouches[0].clientX - startX, dy = ev.changedTouches[0].clientY - startY;
    startX = null;
    if (Math.abs(dx) > 50 && Math.abs(dx) > Math.abs(dy) * 1.5) step(dx < 0 ? 1 : -1);
  }, { passive: true });

  
  const fm = document.createElement('div');
  fm.className = 'fm';
  fm.setAttribute('role', 'dialog');
  fm.setAttribute('aria-modal', 'true');
  fm.setAttribute('aria-label', 'Film');
  fm.innerHTML = '<div class="fm-box"><div class="fm-bar"><span class="fm-cap"></span>' +
    `<button type="button" class="x fm-close" aria-label="Close the film">${ICON_CLOSE}</button></div>` +
    '<div class="fm-stage"></div></div>';
  document.body.appendChild(fm);
  const fmStage = fm.querySelector('.fm-stage');
  const fmCap = fm.querySelector('.fm-cap');
  const fmClose = fm.querySelector('.fm-close');
  let film = null;

  function filmTitle(v) {
    const fig = v.closest('figure');
    const b = fig && fig.querySelector('figcaption b');
    return (b && b.textContent.trim()) || v.getAttribute('aria-label') || '';
  }
  function openFilm(video, title) {
    if (film) closeFilm();
    const holder = document.createElement('div');
    holder.className = 'film-holder';
    const w = video.videoWidth || +video.getAttribute('width') || 16, h = video.videoHeight || +video.getAttribute('height') || 9;
    holder.style.aspectRatio = `${w} / ${h}`;
    if (video.poster) holder.style.backgroundImage = `url("${video.poster}")`;
    video.parentNode.insertBefore(holder, video);
    fmStage.appendChild(video);                                // the same player: its time, its sound, its buffer
    film = { video, holder, opener: document.activeElement };
    fmCap.textContent = title || filmTitle(video);
    fm.classList.add('open');
    document.documentElement.classList.add('modal-on');
    fmClose.focus({ preventScroll: true });
    const p = video.play();
    if (p && p.catch) p.catch(() => {  });
  }
  function openFilmFile(url, title) {                         // a film's full-quality file, from its link
    const v = document.createElement('video');
    v.controls = true; v.playsInline = true; v.preload = 'auto';
    v.setAttribute('controlslist', 'nofullscreen');
    v.volume = 0.35;
    v.src = url;
    if (film) closeFilm();
    fmStage.appendChild(v);
    film = { video: v, temp: true, opener: document.activeElement };
    fmCap.textContent = title;
    fm.classList.add('open');
    document.documentElement.classList.add('modal-on');
    fmClose.focus({ preventScroll: true });
    const p = v.play();
    if (p && p.catch) p.catch(() => {});
  }
  function closeFilm() {
    if (!film) return;
    const { video, holder, temp, opener: back } = film;
    video.pause();
    if (temp) { video.removeAttribute('src'); video.load(); video.remove(); }
    else { holder.parentNode.insertBefore(video, holder); holder.remove(); }
    film = null;
    fm.classList.remove('open');
    if (!lb.classList.contains('open')) document.documentElement.classList.remove('modal-on');
    if (back && back.focus) back.focus({ preventScroll: true });
  }
  $$('.film').forEach(box => {
    const video = box.querySelector('video');
    const button = box.querySelector('.film-open');
    if (!video) return;
    if (button) button.addEventListener('click', ev => { ev.preventDefault(); openFilm(video); });
    video.addEventListener('dblclick', ev => {
      ev.preventDefault();                                     // never the browser's own full screen
      if (film && film.video === video) closeFilm(); else openFilm(video);
    });
  });
  fm.addEventListener('click', ev => {
    if (ev.target.closest('.fm-close')) { closeFilm(); return; }
    if (ev.target === fm || ev.target === fmStage || ev.target.classList.contains('fm-box')) closeFilm();
  });
  fm.addEventListener('dblclick', ev => {
    if (film && film.temp && ev.target === film.video) { ev.preventDefault(); closeFilm(); }
  });

  document.addEventListener('click', ev => {
    if (ev.defaultPrevented || ev.button || ev.ctrlKey || ev.metaKey || ev.shiftKey || ev.altKey) return;
    const a = ev.target.closest && ev.target.closest('.article a[href]');
    if (!a || a.hasAttribute('download')) return;
    const url = a.href;
    if (isPicture(url)) {
      ev.preventDefault();
      const i = imgs.findIndex(im => im.dataset.original && new URL(im.dataset.original, location.href).href === url);
      if (i >= 0) openPicture(i, true);
      else openLoose(url, a.textContent.trim());
    } else if (isFilm(url)) {
      ev.preventDefault();
      const fig = a.closest('figure');
      const b = fig && fig.querySelector('figcaption b');
      openFilmFile(url, (b ? b.textContent.trim() + ' · ' : '') + a.textContent.trim());
    }
  });

  document.addEventListener('keydown', ev => {
    const box = fm.classList.contains('open') ? fm : lb.classList.contains('open') ? lb : null;
    if (!box) return;
    if (ev.key === 'Escape') { ev.preventDefault(); if (box === fm) closeFilm(); else closePicture(); return; }
    if (box === lb && ev.key === 'ArrowLeft') step(-1);
    else if (box === lb && ev.key === 'ArrowRight') step(1);
    else if (ev.key === 'Tab') {
      const stops = $$('button:not([hidden]), a[href], video', box).filter(el => el.offsetParent !== null || el.tagName === 'VIDEO');
      if (!stops.length) return;
      const first = stops[0], last = stops[stops.length - 1];
      if (ev.shiftKey && document.activeElement === first) { ev.preventDefault(); last.focus(); }
      else if (!ev.shiftKey && document.activeElement === last) { ev.preventDefault(); first.focus(); }
    }
  });

  window.addEventListener('pagehide', () => { $$('audio, video').forEach(m => m.pause()); });

  const links = $$('.toc a[href^="#"]');
  if (links.length && 'IntersectionObserver' in window) {
    const map = new Map();
    links.forEach(a => { const el = document.getElementById(decodeURIComponent(a.getAttribute('href').slice(1))); if (el) map.set(el, a); });
    const io = new IntersectionObserver(entries => {
      entries.forEach(e => {
        if (!e.isIntersecting) return;
        links.forEach(a => a.classList.remove('active'));
        const a = map.get(e.target);
        a.classList.add('active');
        const toc = a.closest('.toc');                       // a long outline keeps its lit line in view
        if (toc.scrollHeight > toc.clientHeight) {
          const top = a.getBoundingClientRect().top - toc.getBoundingClientRect().top + toc.scrollTop;
          if (top < toc.scrollTop + 40 || top > toc.scrollTop + toc.clientHeight - 40) toc.scrollTop = top - toc.clientHeight / 2;
        }
      });
    }, { rootMargin: '0px 0px -75% 0px' });
    map.forEach((a, el) => io.observe(el));
  }

  window.WikiPage = { openFilm, closeFilm, openPicture, closePicture };
})();
