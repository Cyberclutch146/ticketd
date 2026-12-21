'use strict';
/* Theme: light by default. The nav button toggles dark and remembers it (if storage is allowed). */
(() => {
  const root = document.documentElement;
  const read = () => { try { return localStorage.getItem('theme'); } catch (e) { return null; } };
  const write = (v) => { try { localStorage.setItem('theme', v); } catch (e) { /* private mode: not remembered */ } };
  const apply = (t) => { if (t === 'dark') root.setAttribute('data-theme', 'dark'); else root.removeAttribute('data-theme'); };
  apply(read());
  const nav = document.querySelector('.site nav');
  if (nav) {
    const btn = App.el('button', { class: 'theme-btn', type: 'button', 'aria-label': 'Switch light or dark theme' });
    const sync = () => { btn.textContent = root.getAttribute('data-theme') === 'dark' ? 'Light' : 'Dark'; };
    btn.addEventListener('click', () => { const next = root.getAttribute('data-theme') === 'dark' ? 'light' : 'dark'; apply(next); write(next); sync(); });
    sync();
    nav.append(btn);
  }
})();
App.initNav();
