'use strict';
(() => {
  const { el, clear, api } = App;
  const root = document.getElementById('admin');
  Admin.guard(root, async () => {
    const s = await api('GET', '/api/admin/stats');
    clear(root);
    const tile = (label, value) => el('div', { class: 'stat' }, el('b', { text: String(value) }), label);
    root.append(
      el('div', { class: 'stats' },
        tile('Upcoming shows', s.upcoming_shows), tile('Total bookings', s.total_bookings),
        tile('Unpaid bookings', s.unpaid_bookings), tile('Paid revenue', App.fmtPrice(s.paid_revenue_paise))),
      el('h2', { text: 'Upcoming shows' }),
      s.upcoming.length ? Admin.table(['Show', 'When', 'Sold', 'Status'], s.upcoming.map((x) => el('tr', {},
        el('td', { text: x.title }), el('td', { text: App.fmtDate(x.starts_at) + ' ' + App.fmtTime(x.starts_at) }),
        el('td', { text: x.tickets_sold + ' / ' + x.capacity }), el('td', {}, Admin.badge(x.status)))))
        : el('p', { class: 'muted', text: 'No upcoming shows.' }));
  });
})();
