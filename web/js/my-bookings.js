'use strict';
(async () => {
  const { el, clear, api } = App;
  const loginBox = document.getElementById('login');
  const box = document.getElementById('bookings');

  function card(b) {
    const cancellable = b.booking_status === 'active' && b.payment_status === 'unpaid';
    const err = el('div', { 'aria-live': 'polite' });
    const cancel = cancellable && el('button', {
      class: 'btn danger', type: 'button', text: 'Cancel booking',
      onclick: async () => {
        if (!confirm('Cancel booking ' + b.reference + '?')) return;
        cancel.disabled = true;
        try { await api('POST', `/api/me/bookings/${b.id}/cancel`); load(); }
        catch (e) { clear(err); App.message(err, e.message); cancel.disabled = false; }
      } });
    return el('article', { class: 'card booking' },
      el('div', { class: 'ref', text: b.reference }),
      App.titles({ title: b.show_title, title_bn: b.show_title_bn }, 'h2'),
      el('ul', { class: 'meta' },
        el('li', { text: App.fmtDate(b.starts_at) + ' · ' + App.fmtTime(b.starts_at) + ' · ' + b.venue }),
        el('li', {}, el('strong', { text: b.quantity + ' ticket' + (b.quantity > 1 ? 's' : '') + ' · ' + App.fmtPrice(b.total_paise) }))),
      el('p', {}, el('span', { class: 'badge ' + b.payment_status, text: b.payment_status }), ' ',
        el('span', { class: 'badge ' + b.booking_status, text: b.booking_status })),
      cancel || null, err);
  }

  async function load() {
    clear(loginBox);
    let list;
    try { list = await api('GET', '/api/me/bookings'); } catch (e) {
      clear(box);
      if (e.status === 401) { const p = el('div', { class: 'panel' }); loginBox.append(p); App.loginPanel(p, () => { location.reload(); }); }
      else if (e.status === 403) App.message(box, 'Admin accounts do not have customer bookings.');
      else App.message(box, e.message);
      return;
    }
    clear(box);
    if (!list.length) { box.append(el('p', { class: 'muted', text: 'You have no bookings yet.' }), el('a', { class: 'btn', href: '/', text: 'Browse shows' })); return; }
    const grid = el('div', { class: 'grid two' });
    list.forEach((b) => grid.append(card(b)));
    box.append(grid);
  }
  load();
})();
