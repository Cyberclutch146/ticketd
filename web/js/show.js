'use strict';
(async () => {
  const { el, clear, api } = App;
  const root = document.getElementById('show');
  const id = parseInt(new URLSearchParams(location.search).get('id'), 10);
  if (!id) { clear(root); App.message(root, 'No show selected.'); return; }

  let s;
  try { s = await api('GET', '/api/shows/' + id); } catch (e) {
    clear(root);
    App.message(root, e.status === 404 ? 'This show could not be found.' : e.message);
    root.append(el('a', { class: 'btn alt', href: '/', text: '‹ All shows' }));
    return;
  }
  document.title = s.title + ' · Kolkata Theatre Tickets';
  clear(root);

  const heading = App.titles(s, 'h1');
  root.append(
    el('a', { href: '/', text: '‹ All shows' }),
    el('span', { class: 'kind', text: s.kind === 'play' ? ' PLAY' : ' EVENT' }),
    heading,
    el('ul', { class: 'meta' },
      el('li', {}, el('strong', { text: App.fmtDate(s.starts_at) }), ' · ' + App.fmtTime(s.starts_at) + ' · ' + s.duration_minutes + ' min'),
      el('li', {}, el('strong', { text: s.venue }), ', ' + s.venue_address),
      el('li', {}, el('strong', { text: App.fmtPrice(s.price_paise) }), s.price_paise ? ' per ticket' : '')));
  if (s.description) root.append(el('p', { class: 'desc', text: s.description }));

  const box = el('div', { class: 'panel' });
  root.append(box);

  if (s.status === 'cancelled') {
    App.message(box, 'This show has been cancelled.');
  } else if (s.booking_mode === 'external') {
    box.append(el('p', { text: 'Tickets for this show are sold by a partner ticketing site.' }),
      el('a', { class: 'btn', href: App.safeUrl(s.external_url), target: '_blank', rel: 'noopener noreferrer', text: 'Book on partner site' }));
  } else if (s.booking_mode === 'native') {
    if (s.bookable) {
      const max = Math.min(10, s.seats_left);
      const qty = el('select', { id: 'qty' });
      for (let i = 1; i <= max; i++) qty.append(el('option', { value: i, text: String(i) }));
      const total = el('p', { class: 'muted' });
      const update = () => { total.textContent = 'Total: ' + App.fmtPrice(s.price_paise * qty.value); };
      qty.addEventListener('change', update);
      update();
      box.append(
        el('p', {}, App.seatsText(s)),
        el('label', {}, 'Number of tickets', qty), total,
        el('button', { class: 'btn', type: 'button', text: 'Book', onclick: () => { location.href = `/checkout.html?show=${s.id}&qty=${qty.value}`; } }));
    } else {
      box.append(s.seats_left <= 0 ? el('p', { class: 'soldout', text: 'Sold out' }) : el('p', { text: 'Booking for this show has closed.' }));
    }
  }
  // booking_mode 'none': no panel content, so no button
  if (!box.firstChild) box.remove();
})();
