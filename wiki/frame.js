
(function () {
  const root = document.documentElement;
  const framed = window.parent !== window;
  const wikiRoot = new URL(root.dataset.root || './', location.href).href;   // the wiki's own folder
  let inShell = false;

  const tell = message => { if (framed) { try { window.parent.postMessage(message, '*'); } catch (e) {  } } };
  const unhash = text => { try { return decodeURIComponent(text); } catch (e) { return text; } };
  const here = () => tell({ type: 'wiki:here', path: location.pathname, hash: unhash(location.hash.slice(1)), title: document.title });

  window.addEventListener('message', ev => {
    if (ev.source !== window.parent || !ev.data || ev.data.type !== 'wiki:shell') return;
    inShell = true;
    root.classList.remove('standalone');
    root.classList.add('in-shell');
  });
  window.addEventListener('hashchange', here);

  document.addEventListener('click', ev => {
    if (!inShell || ev.defaultPrevented || ev.button || ev.ctrlKey || ev.metaKey || ev.shiftKey || ev.altKey) return;
    const a = ev.target.closest && ev.target.closest('a[href]');
    if (!a || a.target === '_blank' || a.hasAttribute('download')) return;
    const u = new URL(a.href, location.href);
    if (u.protocol !== location.protocol || u.host !== location.host) return;
    if (u.pathname === location.pathname) return;            // a place on this page: scroll there
    if (!/\.html?$/i.test(u.pathname)) return;                // a picture or a film: the page's own viewer opens it
    if (u.href.indexOf(wikiRoot) !== 0) return;               // a page of the report: it opens here, in the frame
    ev.preventDefault();
    tell({ type: 'wiki:go', path: u.pathname, hash: unhash(u.hash.slice(1)), href: u.href });
  });

  document.addEventListener('keydown', ev => {
    if (!inShell || ev.defaultPrevented || ev.ctrlKey || ev.metaKey || ev.altKey) return;
    if (/input|textarea|select/i.test(ev.target.tagName) || document.querySelector('.lb.open, .fm.open')) return;
    if (ev.key === '/') { ev.preventDefault(); tell({ type: 'wiki:key', key: '/' }); }
  });

  window.WikiFrame = { tell, here, get inShell() { return inShell; } };
  here();
  setTimeout(() => { if (!inShell) root.classList.add('standalone'); }, framed ? 450 : 0);
})();
