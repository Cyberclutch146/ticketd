'use strict';
(() => {
  const { el, clear, api } = App;
  const root = document.getElementById('admin');

  Admin.guard(root, async () => {
    const shows = await api('GET', '/api/admin/shows');
    const note = el('div', { 'aria-live': 'polite' });
    const listBox = el('div');
    let page = 1;

    const showSel = el('select', {}, el('option', { value: '', text: 'All shows' }),
      shows.map((s) => el('option', { value: s.id, text: s.title + ' (' + App.fmtDate(s.starts_at) + ')' })));
    const payment = el('select', {}, ['', 'unpaid', 'paid', 'refunded'].map((v) => el('option', { value: v, text: v || 'Any payment' })));
    const state = el('select', {}, ['', 'active', 'cancelled'].map((v) => el('option', { value: v, text: v || 'Any status' })));
    const q = el('input', { type: 'search', maxlength: '60', placeholder: 'Reference, name or phone' });
    const filters = el('form', { class: 'filters' },
      Admin.field('Show', showSel), Admin.field('Payment', payment), Admin.field('Status', state), Admin.field('Search', q),
      el('button', { class: 'btn', type: 'submit', text: 'Filter' }));
    filters.addEventListener('submit', (e) => { e.preventDefault(); page = 1; load(); });

    clear(root);
    root.append(filters, note, listBox);

    async function act(b, action) {
      clear(note);
      try { await api('POST', `/api/admin/bookings/${b.id}/${action}`); load(); }
      catch (err) { App.message(note, err.message); }
    }

    async function load() {
      const p = new URLSearchParams({ page });
      if (showSel.value) p.set('show_id', showSel.value);
      if (payment.value) p.set('payment_status', payment.value);
      if (state.value) p.set('booking_status', state.value);
      if (q.value.trim()) p.set('q', q.value.trim());
      const data = await api('GET', '/api/admin/bookings?' + p);
      clear(listBox);
      const btn = (text, fn, cls) => el('button', { class: 'btn small ' + cls, type: 'button', text, onclick: fn });
      const rows = data.bookings.map((b) => el('tr', {},
        el('td', {}, el('strong', { text: b.reference }), el('div', { class: 'muted', text: b.created_at })),
        el('td', {}, b.customer_name, el('div', { class: 'muted', text: b.customer_phone })),
        el('td', {}, b.show_title, el('div', { class: 'muted', text: App.fmtDate(b.starts_at) })),
        el('td', { text: String(b.quantity) }),
        el('td', { text: App.fmtPrice(b.total_paise) }),
        el('td', {}, Admin.badge(b.payment_status), ' ', Admin.badge(b.booking_status)),
        el('td', {}, el('div', { class: 'actions' },
          b.booking_status === 'active' && b.payment_status === 'unpaid' ? btn('Mark paid', Admin.confirmThen('Mark ' + b.reference + ' as paid?', () => act(b, 'mark-paid')), '') : null,
          b.payment_status === 'paid' ? btn('Mark refunded', Admin.confirmThen('Mark ' + b.reference + ' as refunded?', () => act(b, 'mark-refunded')), 'alt') : null,
          b.booking_status === 'active' ? btn('Cancel', Admin.confirmThen('Cancel ' + b.reference + '? Its seats return to the show.', () => act(b, 'cancel')), 'danger') : null))));
      listBox.append(el('p', { class: 'muted', text: data.total + ' booking' + (data.total === 1 ? '' : 's') }));
      if (rows.length) listBox.append(Admin.table(['Reference', 'Customer', 'Show', 'Qty', 'Total', 'Status', ''], rows));
      const pages = Math.max(1, Math.ceil(data.total / data.page_size));
      if (pages > 1) {
        listBox.append(el('div', { class: 'pager' },
          el('a', { href: '#', 'aria-disabled': String(page <= 1), text: '‹ Previous', onclick: (e) => { e.preventDefault(); page--; load(); } }),
          el('span', { text: `Page ${page} of ${pages}` }),
          el('a', { href: '#', 'aria-disabled': String(page >= pages), text: 'Next ›', onclick: (e) => { e.preventDefault(); page++; load(); } })));
      }
    }
    await load();
  });
})();
