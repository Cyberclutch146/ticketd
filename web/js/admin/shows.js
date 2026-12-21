'use strict';
(() => {
  const { el, clear, api } = App;
  const root = document.getElementById('admin');

  const toBody = (s, overrides) => Object.assign({
    title: s.title, title_bn: s.title_bn || '', kind: s.kind, venue_id: s.venue_id, starts_at: s.starts_at,
    duration_minutes: s.duration_minutes, price_paise: s.price_paise, capacity: s.capacity,
    description: s.description || '', status: s.status, booking_mode: s.booking_mode, external_url: s.external_url || '',
  }, overrides);

  Admin.guard(root, async () => {
    let venues = [];
    const formBox = el('div');
    const listBox = el('div');
    const note = el('div', { 'aria-live': 'polite' });
    clear(root);
    root.append(el('button', { class: 'btn', type: 'button', text: 'New show', onclick: () => edit(null) }), note, formBox, listBox);

    const select = (options, current) => {
      const s = el('select', {});
      options.forEach(([value, label]) => s.append(el('option', { value, text: label, selected: String(value) === String(current) })));
      return s;
    };

    function edit(s) {
      if (!venues.length) { clear(note); App.message(note, 'Create a venue first.'); return; }
      clear(formBox);
      const errors = el('div', { 'aria-live': 'polite' });
      const f = {
        title: el('input', { type: 'text', maxlength: '150', required: true, value: s ? s.title : '' }),
        title_bn: el('input', { type: 'text', lang: 'bn', maxlength: '150', value: s && s.title_bn ? s.title_bn : '' }),
        kind: select([['play', 'Play'], ['event', 'Event']], s ? s.kind : 'play'),
        venue: select(venues.map((v) => [v.id, v.name]), s ? s.venue_id : venues[0].id),
        starts: el('input', { type: 'datetime-local', required: true, value: s ? s.starts_at : '' }),
        duration: el('input', { type: 'number', min: '1', max: '1440', required: true, value: s ? s.duration_minutes : 90 }),
        price: el('input', { type: 'number', min: '0', step: '0.01', required: true, value: s ? s.price_paise / 100 : '' }),
        capacity: el('input', { type: 'number', min: s ? Math.max(1, s.tickets_sold) : 1, max: '100000', required: true, value: s ? s.capacity : '' }),
        mode: select([['native', 'Bookable here'], ['external', 'Partner site (link out)'], ['none', 'Not bookable']], s ? s.booking_mode : 'native'),
        url: el('input', { type: 'url', maxlength: '500', value: s && s.external_url ? s.external_url : '' }),
        status: select([['published', 'Published'], ['hidden', 'Hidden'], ['cancelled', 'Cancelled']], s ? s.status : 'published'),
        desc: el('textarea', { maxlength: '2000', text: s ? s.description : '' }),
      };
      const urlField = Admin.field('Partner ticket URL', f.url, 'Needed for partner-site shows');
      const sync = () => { urlField.hidden = f.mode.value !== 'external'; };
      f.mode.addEventListener('change', sync);
      sync();
      const form = el('form', { class: 'wide' },
        Admin.field('Title (English)', f.title), Admin.field('Title (Bengali, optional)', f.title_bn),
        Admin.field('Type', f.kind), Admin.field('Venue', f.venue),
        Admin.field('Starts (Kolkata time)', f.starts), Admin.field('Duration (minutes)', f.duration),
        Admin.field('Price per ticket (₹)', f.price, '0 for free'),
        Admin.field('Capacity', f.capacity, s ? `${s.tickets_sold} already sold; capacity cannot go below that` : ''),
        Admin.field('Booking', f.mode), urlField, Admin.field('Status', f.status), Admin.field('Description', f.desc),
        el('div', { class: 'row' }, el('button', { class: 'btn', type: 'submit', text: 'Save show' }),
          el('button', { class: 'btn alt', type: 'button', text: 'Close', onclick: () => clear(formBox) })));
      formBox.append(el('div', { class: 'panel' }, el('h2', { text: s ? 'Edit show' : 'New show' }), form, errors));
      form.addEventListener('submit', async (e) => {
        e.preventDefault();
        clear(errors);
        const price = Math.round(parseFloat(f.price.value) * 100);
        if (!Number.isFinite(price)) { App.message(errors, 'Enter a valid price.'); return; }
        const body = {
          title: f.title.value.trim(), title_bn: f.title_bn.value.trim(), kind: f.kind.value, venue_id: Number(f.venue.value),
          starts_at: f.starts.value, duration_minutes: Number(f.duration.value), price_paise: price,
          capacity: Number(f.capacity.value), description: f.desc.value, status: f.status.value,
          booking_mode: f.mode.value, external_url: f.url.value.trim(),
        };
        try {
          await api(s ? 'PUT' : 'POST', '/api/admin/shows' + (s ? '/' + s.id : ''), body);
          clear(formBox);
          load();
        } catch (err) { App.message(errors, err.message); }
      });
      formBox.scrollIntoView();
    }

    async function setStatus(s, status) {
      clear(note);
      try { await api('PUT', '/api/admin/shows/' + s.id, toBody(s, { status })); load(); }
      catch (err) { App.message(note, err.message); }
    }

    async function load() {
      const shows = await api('GET', '/api/admin/shows');
      clear(listBox);
      const btn = (text, fn, cls) => el('button', { class: 'btn small ' + (cls || 'alt'), type: 'button', text, onclick: fn });
      listBox.append(Admin.table(['Show', 'When', 'Venue', 'Sold', 'Booking', 'Status', ''], shows.map((s) => el('tr', {},
        el('td', {}, el('strong', { text: s.title }), s.title_bn ? el('div', { lang: 'bn', text: s.title_bn }) : null),
        el('td', { text: App.fmtDate(s.starts_at) + ' ' + App.fmtTime(s.starts_at) }),
        el('td', { text: s.venue }),
        el('td', { text: s.tickets_sold + ' / ' + s.capacity }),
        el('td', { text: s.booking_mode }),
        el('td', {}, Admin.badge(s.status)),
        el('td', {}, el('div', { class: 'actions' },
          btn('Edit', () => edit(s)),
          s.status === 'published' ? btn('Hide', () => setStatus(s, 'hidden')) : null,
          s.status === 'hidden' ? btn('Publish', () => setStatus(s, 'published')) : null,
          s.status !== 'cancelled' ? btn('Cancel show', Admin.confirmThen('Cancel "' + s.title + '"? Customers will no longer see it as bookable. Existing bookings are not changed.', () => setStatus(s, 'cancelled')), 'danger') : null))))));
    }

    venues = await api('GET', '/api/admin/venues');
    await load();
  });
})();
