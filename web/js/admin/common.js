'use strict';
/* Admin-only helpers. The server checks the admin role on every /api/admin route; this just shows the login form. */
const Admin = (() => {
  const { el, clear, api } = App;

  function loginForm(root) {
    clear(root);
    const errors = el('div', { 'aria-live': 'polite' });
    const phone = el('input', { type: 'tel', inputmode: 'numeric', maxlength: '10', autocomplete: 'username', required: true });
    const password = el('input', { type: 'password', autocomplete: 'current-password', required: true });
    const otp = el('input', { type: 'text', inputmode: 'numeric', maxlength: '6', autocomplete: 'one-time-code', required: true });
    const send = el('button', { class: 'btn alt', type: 'button', text: 'Send OTP', onclick: async () => {
      clear(errors);
      try {
        await api('POST', '/api/auth/otp/request', { phone: phone.value });
        App.message(errors, 'OTP sent. Demo mode: it is 123456 and printed in the server console.', 'info');
      } catch (e) { App.message(errors, e.message); }
    } });
    const submit = el('button', { class: 'btn', type: 'submit', text: 'Log in' });
    const form = el('form', {},
      el('label', {}, 'Admin phone', phone), el('label', {}, 'Password', password),
      el('div', { class: 'row' }, el('label', {}, 'OTP', otp), send), submit);
    root.append(el('div', { class: 'panel' }, el('h2', { text: 'Admin login' }), form,
      el('p', { class: 'hint', text: 'Demo login: phone 9000000000, password demo1234, OTP 123456.' }), errors));
    form.addEventListener('submit', async (e) => {
      e.preventDefault();
      clear(errors);
      submit.disabled = true;
      try {
        await api('POST', '/api/auth/admin/login', { phone: phone.value, password: password.value, otp: otp.value.trim() });
        location.reload();
      } catch (err) { App.message(errors, err.message); submit.disabled = false; }
    });
  }

  /* Runs start() only for a logged-in admin; otherwise shows the login form. */
  async function guard(root, start) {
    const user = await App.me();
    if (user && user.role === 'admin') {
      try { await start(); } catch (e) { clear(root); App.message(root, e.message); }
    } else loginForm(root);
  }

  const badge = (text) => el('span', { class: 'badge ' + text, text });
  const confirmThen = (msg, fn) => async () => { if (confirm(msg)) await fn(); };
  const field = (label, input, hint) => el('label', {}, label, input, hint ? el('span', { class: 'hint', text: hint }) : null);
  const table = (heads, rows) => el('div', { class: 'scroll' }, el('table', {},
    el('thead', {}, el('tr', {}, heads.map((h) => el('th', { text: h })))),
    el('tbody', {}, rows)));

  return { guard, badge, confirmThen, field, table };
})();
