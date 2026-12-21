'use strict';
(async () => {
  const { el, clear, api } = App;
  const params = new URLSearchParams(location.search);
  const showId = parseInt(params.get('show'), 10);
  const summary = document.getElementById('summary');
  const step = document.getElementById('step');

  let s;
  try { s = await api('GET', '/api/shows/' + showId); } catch (e) { clear(step); App.message(step, 'Show not found.'); return; }
  if (!s.bookable || s.booking_mode !== 'native') {
    clear(step);
    App.message(step, 'This show cannot be booked online right now.');
    step.append(el('a', { href: '/show.html?id=' + s.id, text: '‹ Back to show' }));
    return;
  }
  const qty = Math.min(Math.max(1, parseInt(params.get('qty'), 10) || 1), 10, s.seats_left);
  const total = s.price_paise * qty;

  summary.append(el('div', { class: 'panel' },
    App.titles(s, 'h2'),
    el('ul', { class: 'meta' },
      el('li', { text: App.fmtDate(s.starts_at) + ' · ' + App.fmtTime(s.starts_at) + ' · ' + s.venue }),
      el('li', {}, el('strong', { text: `${qty} × ${App.fmtPrice(s.price_paise)} = ${App.fmtPrice(total)}` }))),
    el('a', { href: '/show.html?id=' + s.id, text: 'Change tickets' })));

  function detailsForm(user) {
    clear(step);
    const errors = el('div', { 'aria-live': 'polite' });
    const name = el('input', { id: 'name', type: 'text', maxlength: '100', autocomplete: 'name', required: true, value: user.name === 'Customer' ? '' : user.name });
    const email = el('input', { id: 'email', type: 'email', maxlength: '120', autocomplete: 'email', required: true, value: user.email || '' });
    const submit = el('button', { class: 'btn', type: 'submit', text: 'Confirm booking' });
    const form = el('form', {}, el('p', { class: 'muted', text: 'Booking as ' + user.phone }),
      el('label', {}, 'Your name', name), el('label', {}, 'Email', email), submit);
    step.append(el('h2', { text: 'Your details' }), form,
      el('p', { class: 'hint', text: 'No payment is taken now. You pay at the theatre and the box office marks your booking paid.' }), errors);
    form.addEventListener('submit', async (e) => {
      e.preventDefault();
      clear(errors);
      submit.disabled = true;
      try {
        const b = await api('POST', '/api/bookings', { show_id: s.id, quantity: qty, name: name.value.trim(), email: email.value.trim() });
        location.href = '/confirmation.html?id=' + b.id;
      } catch (err) { App.message(errors, err.message); submit.disabled = false; }
    });
  }

  const user = await App.me();
  if (user && user.role !== 'customer') { clear(step); App.message(step, 'Admin accounts cannot book tickets. Log out and use a customer number.'); }
  else if (user) detailsForm(user);
  else App.loginPanel(step, detailsForm);
})();
