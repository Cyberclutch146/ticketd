'use strict';
/* Shared helpers. Everything user-visible is added with textContent / createTextNode, never innerHTML. */
const App = (() => {
  const MONTHS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
  const DAYS = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'];

  async function api(method, path, body) {
    const opts = { method, credentials: 'same-origin', headers: {} };
    if (body !== undefined) {
      opts.headers['Content-Type'] = 'application/json';
      opts.body = JSON.stringify(body);
    }
    let res;
    try { res = await fetch(path, opts); } catch (e) { throw new Error('Network problem. Please try again.'); }
    let json;
    try { json = await res.json(); } catch (e) { throw new Error('Unexpected server response.'); }
    if (!json.ok) { const err = new Error(json.error || 'Request failed'); err.status = res.status; throw err; }
    return json.data;
  }

  function el(tag, props, ...kids) {
    const n = document.createElement(tag);
    for (const [k, v] of Object.entries(props || {})) {
      if (v === false || v == null) continue;
      if (k === 'class') n.className = v;
      else if (k === 'text') n.textContent = v;
      else if (k.startsWith('on')) n.addEventListener(k.slice(2), v);
      else n.setAttribute(k, v === true ? '' : v);
    }
    for (const kid of kids.flat()) if (kid != null) n.append(kid);
    return n;
  }

  const clear = (node) => { while (node.firstChild) node.removeChild(node.firstChild); return node; };

  // starts_at is Kolkata local time "YYYY-MM-DDTHH:MM"; parse by hand so the phone's timezone never shifts it.
  function fmtDate(s) {
    const [y, m, d] = s.slice(0, 10).split('-').map(Number);
    return `${DAYS[new Date(y, m - 1, d).getDay()]}, ${d} ${MONTHS[m - 1]} ${y}`;
  }
  function dateParts(s) {
    const [y, m, d] = s.slice(0, 10).split('-').map(Number);
    return { day: String(d), mon: MONTHS[m - 1], wd: DAYS[new Date(y, m - 1, d).getDay()] };
  }
  function fmtTime(s) {
    let [h, mi] = s.slice(11, 16).split(':').map(Number);
    const ap = h >= 12 ? 'PM' : 'AM';
    h = h % 12 || 12;
    return `${h}:${String(mi).padStart(2, '0')} ${ap}`;
  }
  function fmtPrice(paise) {
    if (paise === 0) return 'Free';
    const rupees = paise / 100;
    return '₹' + rupees.toLocaleString('en-IN', { minimumFractionDigits: paise % 100 ? 2 : 0, maximumFractionDigits: 2 });
  }

  function titles(show, tag) {
    const box = el(tag || 'h3', {});
    const link = box;
    if (show.title_bn) link.append(el('span', { class: 'title-bn', lang: 'bn', text: show.title_bn }), el('br'));
    link.append(el('span', { class: show.title_bn ? 'title-en' : 'title-bn', text: show.title }));
    return box;
  }

  function seatsText(show) {
    if (show.seats_left <= 0) return el('span', { class: 'soldout', text: 'Sold out' });
    return el('span', { class: show.seats_left <= 10 ? 'low' : '', text: show.seats_left + (show.seats_left === 1 ? ' seat left' : ' seats left') });
  }

  const safeUrl = (u) => (/^https?:\/\//i.test(u) ? u : '#');

  function message(container, text, kind) {
    return container.appendChild(el('div', { class: kind || 'alert', role: kind === 'info' ? 'status' : 'alert', text }));
  }

  let mePromise;
  const me = (refresh) => (mePromise && !refresh ? mePromise : (mePromise = api('GET', '/api/auth/me').catch(() => null)));

  async function initNav() {
    const norm = (p) => p.replace(/\.html$/, '').replace(/\/index$/, '/').replace(/(.)\/$/, '$1') || '/';
    const here = norm(location.pathname);
    document.querySelectorAll('.site nav a').forEach((a) => {
      if (norm(a.getAttribute('href')) === here) a.setAttribute('aria-current', 'page');
    });
    const slot = document.getElementById('auth-link');
    const user = await me();
    if (!slot || !user) return user;
    slot.textContent = 'Log out';
    slot.setAttribute('href', '#');
    slot.addEventListener('click', async (e) => {
      e.preventDefault();
      await api('POST', '/api/auth/logout').catch(() => {});
      location.href = '/';
    });
    return user;
  }

  /* Phone -> OTP login form. Calls onDone(user) after a successful verify. */
  function loginPanel(container, onDone) {
    clear(container);
    const errors = el('div', { 'aria-live': 'polite' });
    const phone = el('input', { id: 'phone', type: 'tel', inputmode: 'numeric', maxlength: '10', autocomplete: 'tel-national', required: true, placeholder: '9876543210' });
    const go = el('button', { class: 'btn', type: 'submit', text: 'Send OTP' });
    const form = el('form', {}, el('label', {}, 'Mobile number', phone), go);
    container.append(el('h2', { text: 'Log in with your mobile number' }), form, errors);

    form.addEventListener('submit', async (e) => {
      e.preventDefault();
      clear(errors);
      if (!/^[6-9][0-9]{9}$/.test(phone.value)) { message(errors, 'Enter a valid 10-digit Indian mobile number.'); return; }
      go.disabled = true;
      try {
        await api('POST', '/api/auth/otp/request', { phone: phone.value });
        askOtp(phone.value);
      } catch (err) { message(errors, err.message); go.disabled = false; }
    });

    function askOtp(number) {
      clear(container);
      const err2 = el('div', { 'aria-live': 'polite' });
      const otp = el('input', { id: 'otp', type: 'text', inputmode: 'numeric', maxlength: '6', autocomplete: 'one-time-code', required: true });
      const verify = el('button', { class: 'btn', type: 'submit', text: 'Verify and continue' });
      const f = el('form', {}, el('label', {}, 'Enter the OTP sent to ' + number, otp), verify);
      container.append(
        el('h2', { text: 'Enter OTP' }), f,
        el('p', { class: 'hint', text: 'Demo mode: no SMS is sent. The OTP is 123456 and is also printed in the server console.' }),
        err2);
      otp.focus();
      f.addEventListener('submit', async (e) => {
        e.preventDefault();
        clear(err2);
        verify.disabled = true;
        try {
          const user = await api('POST', '/api/auth/otp/verify', { phone: number, otp: otp.value.trim() });
          mePromise = Promise.resolve(user);
          onDone(user);
        } catch (err) { message(err2, err.message); verify.disabled = false; }
      });
    }
  }

  return { api, el, clear, dateParts, fmtDate, fmtTime, fmtPrice, titles, seatsText, safeUrl, message, me, initNav, loginPanel };
})();
