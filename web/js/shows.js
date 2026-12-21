'use strict';
(async () => {
  const { el, clear, api } = App;
  const params = new URLSearchParams(location.search);
  const kind = ['play', 'event'].includes(params.get('kind')) ? params.get('kind') : '';
  const page = Math.max(1, parseInt(params.get('page'), 10) || 1);
  const list = document.getElementById('list');

  const href = (k, p) => '/?' + [k ? 'kind=' + k : '', p > 1 ? 'page=' + p : ''].filter(Boolean).join('&');

  const tabs = document.getElementById('tabs');
  [['', 'All'], ['play', 'Plays'], ['event', 'Events']].forEach(([k, label]) =>
    tabs.append(el('a', { href: href(k, 1), text: label, 'aria-current': String(k === kind) })));

  function card(s, feature) {
    const detail = '/show.html?id=' + s.id;
    const actions = [];
    if (s.booking_mode === 'native' && s.seats_left > 0 && s.bookable) actions.push(el('a', { class: 'btn', href: detail, text: 'Book tickets' }));
    else if (s.booking_mode === 'external') actions.push(el('a', { class: 'btn alt', href: App.safeUrl(s.external_url), target: '_blank', rel: 'noopener noreferrer', text: 'Book on partner site' }));
    else if (s.booking_mode === 'native') actions.push(el('a', { class: 'btn alt', href: detail, text: 'Details' }));
    // booking_mode 'none': no button at all

    const head = App.titles(s, 'h2');
    const link = el('a', { href: detail });
    while (head.firstChild) link.append(head.firstChild);
    head.append(link);
    const d = App.dateParts(s.starts_at);
    return el('article', { class: 'card ' + s.kind + (feature ? ' feature' : '') },
      el('div', { class: 'stub', 'aria-hidden': 'true' }, el('b', { text: d.day }), el('span', { text: d.wd + ' ' + d.mon })),
      el('div', { class: 'card-body' },
        el('span', { class: 'kind', text: s.kind === 'play' ? 'Play' : 'Event' }),
        head,
        el('ul', { class: 'meta' },
          el('li', {}, el('strong', { text: App.fmtDate(s.starts_at) }), ' · ' + App.fmtTime(s.starts_at)),
          el('li', { text: s.venue }),
          el('li', {}, el('strong', { text: App.fmtPrice(s.price_paise) }), s.booking_mode === 'native' ? ' · ' : '', s.booking_mode === 'native' ? App.seatsText(s) : ''))),
      el('div', { class: 'card-act' }, actions));
  }

  try {
    const data = await api('GET', '/api/shows?' + [kind && 'kind=' + kind, 'page=' + page].filter(Boolean).join('&'));
    clear(list);
    if (!data.shows.length) list.append(el('p', { class: 'muted', text: 'No upcoming shows here yet.' }));
    data.shows.forEach((s, i) => list.append(card(s, i === 0 && !kind && page === 1 && data.shows.length > 1)));
    const pages = Math.max(1, Math.ceil(data.total / data.page_size));
    const pager = document.getElementById('pager');
    if (pages > 1) {
      pager.append(
        el('a', { href: href(kind, page - 1), 'aria-disabled': String(page <= 1), text: '‹ Previous' }),
        el('span', { text: `Page ${page} of ${pages}` }),
        el('a', { href: href(kind, page + 1), 'aria-disabled': String(page >= pages), text: 'Next ›' }));
    }
  } catch (e) {
    clear(list);
    App.message(list, 'Could not load shows. ' + e.message);
  }
})();
