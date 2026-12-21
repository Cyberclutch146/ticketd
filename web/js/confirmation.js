'use strict';
(async () => {
  const { el, clear, api } = App;
  const root = document.getElementById('confirm');
  const id = parseInt(new URLSearchParams(location.search).get('id'), 10);

  async function show() {
    let list;
    try { list = await api('GET', '/api/me/bookings'); } catch (e) {
      clear(root);
      if (e.status === 401) { const box = el('div', { class: 'panel' }); root.append(box); App.loginPanel(box, show); }
      else App.message(root, e.message);
      return;
    }
    const b = list.find((x) => x.id === id);
    clear(root);
    if (!b) { App.message(root, 'Booking not found.'); return; }
    root.append(
      el('h1', { text: 'Your booking is in' }),
      el('div', { class: 'panel ticket' },
        el('div', { class: 'ref-box' },
          el('p', { class: 'muted', text: 'Booking reference' }),
          el('div', { class: 'ref', text: b.reference }),
          el('p', {}, el('span', { class: 'badge ' + b.payment_status, text: b.payment_status }),
            el('span', { class: 'badge ' + b.booking_status, text: b.booking_status }))),
        App.titles({ title: b.show_title, title_bn: b.show_title_bn }, 'h2'),
        el('ul', { class: 'meta' },
          el('li', { text: App.fmtDate(b.starts_at) + ' · ' + App.fmtTime(b.starts_at) }),
          el('li', { text: b.venue }),
          el('li', {}, el('strong', { text: b.quantity + ' ticket' + (b.quantity > 1 ? 's' : '') + ' · ' + App.fmtPrice(b.total_paise) }))),
        el('p', { class: 'info', text: 'Payment is on-site: show this reference at the theatre and the box office will mark it paid.' })),
      el('div', { class: 'row' },
        el('a', { class: 'btn', href: '/my-bookings.html', text: 'My bookings' }),
        el('a', { class: 'btn alt', href: '/', text: 'More shows' })));
  }
  show();
})();
