// Tiny helpers shared by the owner panel and the user portal. Text always goes in through textContent, never innerHTML.
(function () {
  'use strict';

  function h(tag, props, ...children) {
    const el = document.createElement(tag);
    if (props) {
      for (const key of Object.keys(props)) {
        const value = props[key];
        if (value === null || value === undefined || value === false) continue;
        if (key === 'class') el.className = value;
        else if (key.startsWith('on') && typeof value === 'function') el.addEventListener(key.slice(2), value);
        else if (key === 'value') el.value = value;
        else if (key === 'checked' || key === 'disabled' || key === 'selected') el[key] = !!value;
        else el.setAttribute(key, value === true ? '' : value);
      }
    }
    append(el, children);
    return el;
  }

  function append(el, children) {
    for (const child of children.flat(Infinity)) {
      if (child === null || child === undefined || child === false) continue;
      el.appendChild(child instanceof Node ? child : document.createTextNode(String(child)));
    }
  }

  function clear(el) { while (el.firstChild) el.removeChild(el.firstChild); }

  async function api(method, path, body) {
    const options = { method, headers: {}, credentials: 'same-origin' };
    if (body !== undefined) {
      options.headers['Content-Type'] = 'application/json';
      options.body = JSON.stringify(body);
    }
    let response;
    // relative to the page: the panel may live under any path (/shop/), so "/api/x" must become "api/x"
    try { response = await fetch(path.replace(/^\//, ''), options); }
    catch (e) { throw Object.assign(new Error('Cannot reach the server'), { status: 0 }); }
    let json = null;
    try { json = await response.json(); } catch (e) { /* not JSON */ }
    if (!response.ok || !json || json.ok === false) {
      throw Object.assign(new Error((json && json.error) || ('Error ' + response.status)), { status: response.status, json });
    }
    return json.data;
  }

  let toastHost = null;
  function toast(message, kind) {
    if (!toastHost) { toastHost = h('div', { class: 'toast-host' }); document.body.appendChild(toastHost); }
    const item = h('div', { class: 'toast-item toast-' + (kind || 'info'), onclick: () => item.remove() }, message);
    toastHost.appendChild(item);
    setTimeout(() => item.remove(), kind === 'error' ? 6000 : 3500);
  }

  // A modal with a title, a body node and buttons. Returns {close}. onClose runs when it is closed in any way.
  function modal(title, body, buttons) {
    const backdrop = h('div', { class: 'mb-backdrop' });
    const close = () => { backdrop.remove(); box.remove(); document.removeEventListener('keydown', onKey); };
    const onKey = (e) => { if (e.key === 'Escape') close(); };
    const footer = h('div', { class: 'modal-footer' }, (buttons || []).map((b) =>
      h('button', { class: 'btn btn-sm ' + (b.class || 'btn-dark'), type: 'button', onclick: () => b.onClick(close) }, b.label)));
    const box = h('div', { class: 'mb-modal', onmousedown: (e) => { if (e.target === box) close(); } },
      h('div', { class: 'modal-dialog' }, h('div', { class: 'modal-content' },
        h('div', { class: 'modal-header' }, h('h5', { class: 'modal-title' }, title),
          h('button', { class: 'btn-close', type: 'button', 'aria-label': 'Close', onclick: close })),
        h('div', { class: 'modal-body' }, body), footer)));
    document.body.appendChild(backdrop);
    document.body.appendChild(box);
    document.addEventListener('keydown', onKey);
    const first = box.querySelector('input, select, textarea');
    if (first) first.focus();
    return { close };
  }

  function confirmBox(title, message, confirmLabel, danger) {
    return new Promise((resolve) => {
      let done = false;
      const finish = (value, close) => { if (!done) { done = true; resolve(value); } close(); };
      modal(title, h('p', { class: 'mb-0' }, message), [
        { label: 'Cancel', class: 'btn-dark', onClick: (close) => finish(false, close) },
        { label: confirmLabel || 'OK', class: danger ? 'btn-danger' : 'btn-primary', onClick: (close) => finish(true, close) },
      ]);
    });
  }

  function formatBytes(n) {
    if (n === null || n === undefined) return '';
    if (n < 0) return 'Unlimited';
    const units = ['B', 'KB', 'MB', 'GB', 'TB', 'PB'];
    let i = 0, v = n;
    while (v >= 1024 && i < units.length - 1) { v /= 1024; i++; }
    return (i === 0 ? v : v.toFixed(v >= 100 ? 0 : 2)) + ' ' + units[i];
  }

  function formatSeconds(s) {
    if (s < 0) return 'Unlimited';
    if (s === 0) return '0';
    const d = Math.floor(s / 86400), hh = Math.floor((s % 86400) / 3600), m = Math.floor((s % 3600) / 60);
    const parts = [];
    if (d) parts.push(d + 'd');
    if (hh) parts.push(hh + 'h');
    if (m && d < 10) parts.push(m + 'm');
    if (!parts.length) parts.push((s % 60) + 's');
    return parts.join(' ');
  }

  function formatDate(unix) {
    if (!unix) return '-';
    const d = new Date(unix * 1000), p = (x) => String(x).padStart(2, '0');
    return d.getFullYear() + '-' + p(d.getMonth() + 1) + '-' + p(d.getDate()) + ' ' + p(d.getHours()) + ':' + p(d.getMinutes());
  }

  // A form field: label + input. type: text | password | number | select | checkbox | textarea
  function field(label, props) {
    const type = props.type || 'text';
    let input;
    if (type === 'select') {
      input = h('select', { class: 'form-control', id: props.id }, (props.options || []).map((o) =>
        h('option', { value: o.value, selected: String(o.value) === String(props.value) }, o.label)));
    } else if (type === 'textarea') {
      input = h('textarea', { class: 'form-control', id: props.id, rows: 3 }); input.value = props.value || '';
    } else if (type === 'checkbox') {
      input = h('input', { type: 'checkbox', class: 'form-check-input', id: props.id, checked: props.value });
      return h('div', { class: 'form-check mb-3' }, h('label', { class: 'form-check-label' }, input, ' ' + label));
    } else {
      input = h('input', { type, class: 'form-control', id: props.id, value: props.value === undefined ? '' : props.value,
        placeholder: props.placeholder, autocomplete: props.autocomplete || 'off', min: props.min, max: props.max, maxlength: props.maxlength });
    }
    return h('div', { class: 'form-group mb-3' }, h('label', { class: 'form-label' }, label), input, props.hint ? h('div', { class: 'k-label mt-1' }, props.hint) : null);
  }

  function valueOf(root, id) {
    const el = root.querySelector('#' + id);
    if (!el) return undefined;
    return el.type === 'checkbox' ? el.checked : el.value;
  }

  window.MB = { h, append, clear, api, toast, modal, confirmBox, formatBytes, formatSeconds, formatDate, field, valueOf };
})();
