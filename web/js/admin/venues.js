'use strict';
(() => {
  const { el, clear, api } = App;
  const root = document.getElementById('admin');

  Admin.guard(root, async () => {
    const formBox = el('div');
    const listBox = el('div');
    clear(root);
    root.append(el('button', { class: 'btn', type: 'button', text: 'New venue', onclick: () => edit(null) }), formBox, listBox);

    function edit(v) {
      clear(formBox);
      const errors = el('div', { 'aria-live': 'polite' });
      const name = el('input', { type: 'text', maxlength: '100', required: true, value: v ? v.name : '' });
      const address = el('input', { type: 'text', maxlength: '300', required: true, value: v ? v.address : '' });
      const form = el('form', {}, Admin.field('Name', name), Admin.field('Address', address),
        el('div', { class: 'row' }, el('button', { class: 'btn', type: 'submit', text: 'Save venue' }),
          el('button', { class: 'btn alt', type: 'button', text: 'Close', onclick: () => clear(formBox) })));
      formBox.append(el('div', { class: 'panel' }, el('h2', { text: v ? 'Edit venue' : 'New venue' }), form, errors));
      name.focus();
      form.addEventListener('submit', async (e) => {
        e.preventDefault();
        clear(errors);
        try {
          await api(v ? 'PUT' : 'POST', '/api/admin/venues' + (v ? '/' + v.id : ''), { name: name.value.trim(), address: address.value.trim() });
          clear(formBox);
          load();
        } catch (err) { App.message(errors, err.message); }
      });
    }

    async function load() {
      const venues = await api('GET', '/api/admin/venues');
      clear(listBox);
      listBox.append(Admin.table(['Name', 'Address', ''], venues.map((v) => el('tr', {},
        el('td', { text: v.name }), el('td', { text: v.address }),
        el('td', {}, el('button', { class: 'btn alt small', type: 'button', text: 'Edit', onclick: () => edit(v) }))))));
    }
    await load();
  });
})();
