// MikroBase owner panel. Plain JavaScript, hash routes, the look of the mikrobasePanel theme.
(function () {
  'use strict';
  const { h, api, toast, modal, confirmBox, formatBytes, formatSeconds, formatDate, field, valueOf, clear } = MB;
  const app = document.getElementById('app');
  const GB = 1073741824;
  let me = null;
  let timer = null;
  let routerNames = {};

  const errorText = (e) => (e && e.message) || 'Error';
  const fail = (e) => { if (e && e.status === 401) { showLogin(); return; } toast(errorText(e), 'error'); };
  function stopTimer() { if (timer) { clearInterval(timer); timer = null; } }

  // ------------------------------------------------------------------ login

  function showLogin() {
    stopTimer();
    me = null;
    clear(app);
    const form = h('form', { class: 'forms-sample', novalidate: true },
      h('div', { class: 'text-center mb-4' }, h('h3', null, 'MikroBase'), h('p', { class: 'text-muted' }, 'Sign in to the panel')),
      field('Username', { id: 'user', autocomplete: 'username' }),
      field('Password', { id: 'pass', type: 'password', autocomplete: 'current-password' }),
      h('button', { class: 'btn btn-primary w-100', type: 'submit' }, 'Sign in'));
    form.addEventListener('submit', async (ev) => {
      ev.preventDefault();
      try {
        const data = await api('POST', '/api/login', { username: valueOf(form, 'user'), password: valueOf(form, 'pass') });
        me = data.owner;
        start();
      } catch (e) { toast(errorText(e), 'error'); }
    });
    app.appendChild(h('div', { class: 'login-wrap' }, h('div', { class: 'card login-card' }, h('div', { class: 'card-body' }, form))));
  }

  // ------------------------------------------------------------------ layout and routing

  const MENU = [
    { route: 'dashboard', label: 'Dashboard', icon: 'fa-dashboard' },
    { route: 'users', label: 'Users', icon: 'fa-user' },
    { route: 'online', label: 'Online Users', icon: 'fa-eye' },
    { route: 'profiles', label: 'Profiles', icon: 'fa-id-card' },
    { route: 'routers', label: 'Routers', icon: 'fa-server' },
    { route: 'owners', label: 'Owners', icon: 'fa-users', mainOnly: true },
    { route: 'settings', label: 'Settings', icon: 'fa-gear', mainOnly: true },
    { route: 'sites', label: 'My addresses', icon: 'fa-globe' },
    { route: 'account', label: 'My account', icon: 'fa-key' },
  ];

  let content = null;
  let sidebar = null;

  function layout() {
    clear(app);
    sidebar = h('nav', { id: 'sidebar', class: 'sidebar sidebar-offcanvas' },
      h('div', { class: 'sidebar-brand-wrapper d-none d-lg-flex align-items-center justify-content-center fixed-top' },
        h('a', { class: 'navbar-brand brand-logo-mini', href: '#/dashboard' }, 'MikroBase')),
      h('ul', { class: 'nav' },
        h('li', { class: 'nav-item nav-category' }, h('span', { class: 'nav-link' }, 'Sections')),
        MENU.filter((m) => !m.mainOnly || me.isMain).map((m) =>
          h('li', { class: 'nav-item menu-items', 'data-route': m.route },
            h('a', { class: 'nav-link', href: '#/' + m.route, onclick: () => sidebar.classList.remove('active') },
              h('span', { class: 'menu-icon' }, h('i', { class: 'fa fa-lg ' + m.icon })),
              h('span', { class: 'menu-title' }, m.label))))));
    content = h('div', { class: 'content-wrapper' });
    const nav = h('nav', { class: 'navbar p-0 fixed-top d-flex flex-row' },
      h('div', { class: 'navbar-brand-wrapper d-flex d-lg-none align-items-center justify-content-center' },
        h('a', { class: 'navbar-brand brand-logo-mini', href: '#/dashboard' }, 'MikroBase')),
      h('div', { class: 'navbar-menu-wrapper flex-grow d-flex align-items-stretch' },
        h('ul', { class: 'navbar-nav w-100' }, h('li', { class: 'nav-item w-100' })),
        h('div', { class: 'navbar-nav navbar-nav-right' },
          h('a', { class: 'nav-link cursor-pointer', href: '#/account' }, h('i', { class: 'fa fa-user-circle' }), ' ', me.username),
          h('a', { class: 'nav-link cursor-pointer', title: 'Log out', onclick: logout }, h('i', { class: 'fa fa-sign-out text-danger' }), ' Log out')),
        h('button', { class: 'navbar-toggler navbar-toggler-right d-lg-none align-self-center', type: 'button', 'aria-label': 'Menu',
          onclick: (e) => { e.stopPropagation(); sidebar.classList.toggle('active'); } }, h('span', { class: 'fa fa-bars' }))));
    app.appendChild(h('div', { class: 'container-scroller' }, sidebar,
      h('div', { class: 'container-fluid page-body-wrapper' }, nav,
        h('div', { class: 'main-panel' }, content,
          h('footer', { class: 'footer' }, h('span', { class: 'text-muted' }, 'MikroBase'))))));
  }

  async function logout() {
    try { await api('POST', '/api/logout'); } catch (e) { /* ignore */ }
    showLogin();
  }

  async function start() {
    try { routerNames = {}; (await api('GET', '/api/routers')).forEach((r) => { routerNames[r.id] = r.name; }); } catch (e) { return fail(e); }
    layout();
    if (!location.hash || location.hash === '#/' || location.hash === '#') { location.hash = '#/dashboard'; return; }   // hashchange runs route()
    route();
  }

  const pages = {};

  function route() {
    if (!me) return;
    stopTimer();
    const parts = (location.hash.replace(/^#\/?/, '') || 'dashboard').split('/');
    const name = parts[0];
    for (const item of sidebar.querySelectorAll('.menu-items')) item.classList.toggle('active', item.dataset.route === name);
    // a fresh container per navigation: a slow page that finishes late writes into a detached one
    const fresh = h('div', { class: 'content-wrapper' });
    content.replaceWith(fresh);
    content = fresh;
    const page = pages[name] || pages.dashboard;
    if ((name === 'owners' || name === 'settings') && !me.isMain) { content.appendChild(h('div', { class: 'alert alert-danger' }, 'Only the main owner can open this page.')); return; }
    Promise.resolve(page(parts.slice(1))).catch(fail);
  }
  window.addEventListener('hashchange', route);
  document.addEventListener('click', (e) => { if (sidebar && !e.target.closest('#sidebar') && !e.target.closest('.navbar-toggler')) sidebar.classList.remove('active'); });

  // ------------------------------------------------------------------ small building blocks

  const card = (title, actions, ...body) => h('div', { class: 'card' }, h('div', { class: 'card-body' },
    h('div', { class: 'd-flex justify-content-between align-items-center mb-3' }, h('h4', { class: 'card-title mb-0' }, title), h('div', { class: 'd-flex gap-2' }, actions)), body));
  const btn = (label, cls, onClick, icon) => h('button', { class: 'btn btn-sm ' + cls, type: 'button', onclick: onClick }, icon ? h('i', { class: 'fa ' + icon + ' me-1' }) : null, label);
  const table = (heads, rows, emptyText) => h('div', { class: 'table-responsive' }, h('table', { class: 'table table-hover table-sm' },
    h('thead', null, h('tr', null, heads.map((x) => h('th', null, x)))),
    h('tbody', null, rows.length ? rows : h('tr', null, h('td', { class: 'empty-row', colspan: heads.length }, emptyText || 'Nothing here.')))));
  const badge = (text, tone) => h('span', { class: 'badge badge-' + tone + ' bg-' + tone }, text);
  const statusBadge = (s) => badge(s, s === 'active' ? 'success' : s === 'waiting' ? 'warning' : 'danger');

  function bar(remaining, limit) {
    if (remaining < 0 || !limit) return h('span', { class: 'text-muted' }, remaining < 0 ? 'Unlimited' : formatBytes(remaining));
    const pct = Math.max(0, Math.min(100, (remaining / limit) * 100));
    const fill = h('div', { class: 'bar-fill' + (pct < 10 ? ' low' : pct < 25 ? ' warn' : '') });
    fill.style.width = pct.toFixed(1) + '%';
    return h('div', null, h('div', null, formatBytes(remaining), h('span', { class: 'text-muted' }, ' / ' + formatBytes(limit))), h('div', { class: 'bar-track' }, fill));
  }

  function formModal(title, fields, submitLabel, onSubmit) {
    const form = h('form', { class: 'forms-sample', novalidate: true }, fields);
    const m = modal(title, form, [
      { label: 'Cancel', class: 'btn-dark', onClick: (close) => close() },
      { label: submitLabel, class: 'btn-primary', onClick: (close) => submit(close) },
    ]);
    async function submit(close) {
      try { await onSubmit(form); close(); } catch (e) { if (e && e.status === 401) { close(); showLogin(); } else toast(errorText(e), 'error'); }
    }
    form.addEventListener('submit', (ev) => { ev.preventDefault(); submit(m.close); });
    return m;
  }

  const num = (form, id) => Number(valueOf(form, id) || 0);

  // ------------------------------------------------------------------ dashboard

  pages.dashboard = async function () {
    const s = await api('GET', '/api/stats');
    const tile = (label, value, icon, href) => h('div', { class: 'col-6 col-md-3' }, h('a', { href, class: 'text-decoration-none' }, h('div', { class: 'card' },
      h('div', { class: 'card-body text-center' }, h('i', { class: 'fa fa-2x ' + icon + ' mb-2' }), h('div', { class: 'stat-num' }, value.toLocaleString()), h('div', { class: 'stat-label' }, label)))));
    if (me.defaultPassword) {
      content.appendChild(h('div', { class: 'alert alert-warning d-flex justify-content-between align-items-center' },
        h('span', null, h('i', { class: 'fa fa-warning me-2' }), 'You are still using the default password. Please change it.'),
        h('a', { class: 'btn btn-sm btn-warning', href: '#/account' }, 'Change password')));
    }
    content.appendChild(h('div', { class: 'row g-3 mb-3' },
      tile('Users', s.users, 'fa-user', '#/users'), tile('Online now', s.online, 'fa-wifi', '#/online'),
      tile('Routers', s.routers, 'fa-server', '#/routers'), tile('Profiles', s.profiles, 'fa-id-card', '#/profiles')));
    if (s.routers === 0) content.appendChild(h('div', { class: 'alert alert-info' }, 'Add your first router (MikroTik) on the Routers page so it can use this RADIUS server.'));
  };

  // ------------------------------------------------------------------ users

  let usersState = { search: '', offset: 0 };
  const PAGE = 50;

  pages.users = async function (args) {
    if (args[0]) return userPage(Number(args[0]));
    const holder = h('div');
    const searchBox = h('input', { class: 'form-control mb-3', placeholder: 'Search users...', value: usersState.search });
    let wait = null;
    searchBox.addEventListener('input', () => { clearTimeout(wait); wait = setTimeout(() => { usersState.search = searchBox.value.trim(); usersState.offset = 0; load(); }, 250); });
    content.appendChild(card('Users', [btn('+ Create User', 'btn-dark', createUserModal)], searchBox, holder));

    async function load() {
      try {
        const data = await api('GET', '/api/users?limit=' + PAGE + '&offset=' + usersState.offset + '&search=' + encodeURIComponent(usersState.search));
        clear(holder);
        const rows = data.items.map((u) => h('tr', null,
          h('td', null, h('a', { href: '#/users/' + u.id, class: u.enable ? '' : 'name-disabled' }, u.username)),
          h('td', { class: 'mono' }, u.password), h('td', null, u.sharedUsers), h('td', null, u.enable ? badge('enabled', 'success') : badge('disabled', 'secondary')),
          h('td', { class: 'truncate' }, u.comment), h('td', null, formatDate(u.createdAt)),
          h('td', { class: 'text-end' }, btn('', 'btn-outline-secondary', () => editUserModal(u, load), 'fa-edit'), ' ', btn('', 'btn-outline-danger', () => deleteUser(u, load), 'fa-trash'))));
        holder.appendChild(table(['Username', 'Password', 'Shared', 'State', 'Comment', 'Created', ''], rows, 'No users.'));
        const last = Math.min(data.total, usersState.offset + PAGE);
        holder.appendChild(h('div', { class: 'd-flex justify-content-between align-items-center' },
          h('span', { class: 'text-muted' }, data.total ? (usersState.offset + 1) + ' - ' + last + ' of ' + data.total : '0 users'),
          h('div', { class: 'd-flex gap-2' },
            btn('Prev', 'btn-dark', () => { usersState.offset = Math.max(0, usersState.offset - PAGE); load(); }),
            btn('Next', 'btn-dark', () => { if (last < data.total) { usersState.offset += PAGE; load(); } }))));
      } catch (e) { fail(e); }
    }
    load();
  };

  async function profileOptions(withNone) {
    const list = await api('GET', '/api/profiles');
    return (withNone ? [{ value: 0, label: '(none)' }] : []).concat(list.map((p) => ({ value: p.id, label: p.name })));
  }

  async function createUserModal() {
    const options = await profileOptions(true);
    formModal('New user', [
      field('Username', { id: 'username' }), field('Password', { id: 'password' }),
      field('Shared users', { id: 'shared', type: 'number', value: 1, min: 1 }),
      field('Profile', { id: 'profile', type: 'select', options }),
      field('Comment', { id: 'comment' }),
    ], 'Create', async (f) => {
      const body = { username: valueOf(f, 'username'), password: valueOf(f, 'password'), sharedUsers: num(f, 'shared'), comment: valueOf(f, 'comment') };
      if (num(f, 'profile')) body.profileId = num(f, 'profile');
      const r = await api('POST', '/api/users', body);
      toast('User created', 'success');
      location.hash = '#/users/' + r.id;
    });
  }

  function editUserModal(u, after) {
    formModal('Edit ' + u.username, [
      field('Username', { id: 'username', value: u.username }), field('Password', { id: 'password', value: u.password }),
      field('Shared users', { id: 'shared', type: 'number', value: u.sharedUsers, min: 1 }),
      field('Comment', { id: 'comment', value: u.comment }), field('Enabled', { id: 'enable', type: 'checkbox', value: u.enable }),
    ], 'Save', async (f) => {
      await api('PUT', '/api/users/' + u.id, { username: valueOf(f, 'username'), password: valueOf(f, 'password'), sharedUsers: num(f, 'shared'), comment: valueOf(f, 'comment'), enable: valueOf(f, 'enable') });
      toast('Saved', 'success');
      after();
    });
  }

  async function deleteUser(u, after) {
    if (!(await confirmBox('Delete user', 'Delete "' + u.username + '" with all its profiles and sessions?', 'Delete', true))) return;
    try { await api('DELETE', '/api/users/' + u.id); toast('Deleted', 'success'); after(); } catch (e) { fail(e); }
  }

  async function userPage(id) {
    const holder = h('div');
    content.appendChild(holder);
    async function load() {
      const [u, sessions] = await Promise.all([api('GET', '/api/users/' + id), api('GET', '/api/users/' + id + '/sessions?limit=30')]);
      clear(holder);
      const info = h('div', { class: 'row mb-3' },
        [['Password', h('span', { class: 'mono' }, u.password)], ['Shared users', u.sharedUsers], ['State', u.enable ? badge('enabled', 'success') : badge('disabled', 'secondary')],
          ['Created', formatDate(u.createdAt)], ['Comment', u.comment || '-']].map((p) => h('div', { class: 'col-6 col-md-3 mb-2' }, h('div', { class: 'k-label' }, p[0]), h('div', null, p[1]))));
      holder.appendChild(card(u.username, [
        btn('Edit', 'btn-outline-secondary', () => editUserModal(u, load), 'fa-edit'),
        btn('Disconnect', 'btn-outline-warning', async () => { try { await api('POST', '/api/users/' + id + '/disconnect'); toast('Disconnect sent', 'success'); } catch (e) { fail(e); } }, 'fa-plug'),
        btn('Delete', 'btn-outline-danger', async () => { if (await confirmBox('Delete user', 'Delete "' + u.username + '"?', 'Delete', true)) { try { await api('DELETE', '/api/users/' + id); location.hash = '#/users'; } catch (e) { fail(e); } } }, 'fa-trash'),
        h('a', { class: 'btn btn-sm btn-dark', href: '#/users' }, 'Back')], info));

      const rows = u.profiles.map((p) => h('tr', null,
        h('td', null, p.name), h('td', null, statusBadge(p.status)),
        h('td', null, p.status === 'waiting' ? formatSeconds(p.remainingSeconds) + ' (not started)' : formatSeconds(p.remainingSeconds)),
        h('td', null, bar(p.downloadRemaining, p.downloadLimit)), h('td', null, bar(p.uploadRemaining, p.uploadLimit)),
        h('td', { class: 'text-end' }, btn('', 'btn-outline-danger', async () => {
          if (!(await confirmBox('Remove profile', 'Remove "' + p.name + '" from this user?', 'Remove', true))) return;
          try { await api('DELETE', '/api/users/' + id + '/profiles/' + p.id); load(); } catch (e) { fail(e); }
        }, 'fa-trash'))));
      holder.appendChild(card('Profiles', [btn('+ Add profile', 'btn-dark', async () => {
        const options = await profileOptions(false);
        if (!options.length) { toast('Create a profile first', 'warning'); return; }
        formModal('Add profile', [field('Profile', { id: 'profile', type: 'select', options })], 'Add', async (f) => {
          await api('POST', '/api/users/' + id + '/profiles', { profileId: num(f, 'profile') }); toast('Profile added', 'success'); load();
        });
      })], table(['Profile', 'State', 'Time left', 'Download left', 'Upload left', ''], rows, 'No profile.')));
      holder.appendChild(card('Sessions', [], sessionTable(sessions)));
    }
    await load();
  }

  function sessionTable(list, withActions, reload) {
    const now = Math.floor(Date.now() / 1000);
    const rows = list.map((s) => h('tr', null,
      withActions ? h('td', null, h('a', { href: '#/users/' + s.userId }, s.username)) : null,
      h('td', null, routerNames[s.routerId] || s.routerId), h('td', { class: 'mono' }, s.framedIp), h('td', { class: 'mono' }, s.callingStationId),
      h('td', null, formatDate(s.startedAt)), h('td', null, formatSeconds((s.active ? now : s.endedAt || s.lastUpdate) - s.startedAt)),
      h('td', null, formatBytes(s.downloadBytes)), h('td', null, formatBytes(s.uploadBytes)),
      h('td', null, s.active ? badge('online', 'success') : (s.terminateCause || 'ended')),
      withActions && s.active ? h('td', { class: 'text-end' }, btn('', 'btn-outline-warning', async () => {
        try { await api('POST', '/api/sessions/' + s.id + '/disconnect'); toast('Disconnect sent', 'success'); setTimeout(reload, 1500); } catch (e) { fail(e); }
      }, 'fa-plug')) : (withActions ? h('td') : null)));
    const heads = ['Router', 'IP', 'MAC', 'Started', 'Duration', 'Download', 'Upload', 'State'];
    return table(withActions ? ['User'].concat(heads, ['']) : heads, rows, 'No sessions.');
  }

  // ------------------------------------------------------------------ online

  pages.online = async function () {
    const holder = h('div');
    content.appendChild(card('Online Users', [h('span', { class: 'text-muted small align-self-center' }, 'refreshes every 10 s')], holder));
    async function load() {
      try {
        const data = await api('GET', '/api/sessions/online?limit=500');
        clear(holder);
        holder.appendChild(h('p', { class: 'text-muted' }, data.total + ' online'));
        holder.appendChild(sessionTable(data.items, true, load));
      } catch (e) { fail(e); }
    }
    await load();
    timer = setInterval(load, 10000);
  };

  // ------------------------------------------------------------------ profiles

  const unitSeconds = { hours: 3600, days: 86400 };

  function profileFields(p) {
    let unit = 'days', value = 0;
    if (p && p.validitySeconds) { unit = p.validitySeconds % 86400 === 0 ? 'days' : 'hours'; value = p.validitySeconds / unitSeconds[unit]; }
    return [
      field('Name', { id: 'name', value: p ? p.name : '' }), field('Name for users', { id: 'nameForUsers', value: p ? p.nameForUsers : '' }),
      h('div', { class: 'row' },
        h('div', { class: 'col-7' }, field('Validity (0 = never expires)', { id: 'validity', type: 'number', value: value, min: 0 })),
        h('div', { class: 'col-5' }, field('Unit', { id: 'unit', type: 'select', value: unit, options: [{ value: 'days', label: 'days' }, { value: 'hours', label: 'hours' }] }))),
      field('Start counting at', { id: 'startWith', type: 'select', value: p ? p.startWith : 'first-auth', options: [{ value: 'first-auth', label: 'first login' }, { value: 'assigned', label: 'the moment it is given' }] }),
      field('Download limit, GB (0 = unlimited)', { id: 'dl', type: 'number', value: p ? p.downloadLimit / GB : 0, min: 0 }),
      field('Upload limit, GB (0 = unlimited)', { id: 'ul', type: 'number', value: p ? p.uploadLimit / GB : 0, min: 0 }),
      field('Rate limit (MikroTik, e.g. 5M/10M)', { id: 'rate', value: p ? p.rateLimit : '' }),
    ];
  }

  function profileBody(f) {
    return { name: valueOf(f, 'name'), nameForUsers: valueOf(f, 'nameForUsers') || valueOf(f, 'name'),
      validitySeconds: Math.round(num(f, 'validity') * unitSeconds[valueOf(f, 'unit')]), startWith: valueOf(f, 'startWith'),
      downloadLimit: Math.round(num(f, 'dl') * GB), uploadLimit: Math.round(num(f, 'ul') * GB), rateLimit: valueOf(f, 'rate') };
  }

  pages.profiles = async function () {
    const holder = h('div');
    content.appendChild(card('Profiles', [btn('+ Create Profile', 'btn-dark', () => formModal('New profile', profileFields(null), 'Create', async (f) => { await api('POST', '/api/profiles', profileBody(f)); toast('Created', 'success'); load(); }))], holder));
    async function load() {
      const list = await api('GET', '/api/profiles');
      clear(holder);
      holder.appendChild(table(['Name', 'Validity', 'Starts', 'Download', 'Upload', 'Rate', ''], list.map((p) => h('tr', null,
        h('td', null, p.name), h('td', null, p.validitySeconds ? formatSeconds(p.validitySeconds) : 'Never expires'), h('td', null, p.startWith === 'first-auth' ? 'first login' : 'when given'),
        h('td', null, p.downloadLimit ? formatBytes(p.downloadLimit) : 'Unlimited'), h('td', null, p.uploadLimit ? formatBytes(p.uploadLimit) : 'Unlimited'), h('td', { class: 'mono' }, p.rateLimit),
        h('td', { class: 'text-end' },
          btn('', 'btn-outline-secondary', () => formModal('Edit ' + p.name, profileFields(p), 'Save', async (f) => { await api('PUT', '/api/profiles/' + p.id, profileBody(f)); toast('Saved', 'success'); load(); }), 'fa-edit'), ' ',
          btn('', 'btn-outline-danger', async () => { if (await confirmBox('Delete profile', 'Delete "' + p.name + '"?', 'Delete', true)) { try { await api('DELETE', '/api/profiles/' + p.id); load(); } catch (e) { fail(e); } } }, 'fa-trash')))), 'No profiles.'));
    }
    await load();
  };

  // ------------------------------------------------------------------ routers

  function routerFields(r) {
    return [
      field('Name', { id: 'name', value: r ? r.name : '' }),
      field('Address (IPv4)', { id: 'address', value: r ? r.address : '', hint: '0.0.0.0 = any address that has no router of its own (use a strong secret)' }),
      field('RADIUS secret', { id: 'secret', value: r ? r.secret : '' }),
      field('CoA / Disconnect port', { id: 'coaPort', type: 'number', value: r ? r.coaPort : 3799, min: 1, max: 65535 }),
      field('CoA secret (empty = same as RADIUS secret)', { id: 'coaSecret', value: r ? r.coaSecret : '' }),
      field('Enabled', { id: 'enable', type: 'checkbox', value: r ? r.enable : true }),
    ];
  }
  const routerBody = (f) => ({ name: valueOf(f, 'name'), address: valueOf(f, 'address'), secret: valueOf(f, 'secret'), coaPort: num(f, 'coaPort'), coaSecret: valueOf(f, 'coaSecret'), enable: valueOf(f, 'enable') });

  async function refreshRouterNames() { routerNames = {}; (await api('GET', '/api/routers')).forEach((r) => { routerNames[r.id] = r.name; }); }

  pages.routers = async function () {
    const holder = h('div');
    content.appendChild(card('Routers', [btn('+ Add Router', 'btn-dark', () => formModal('New router', routerFields(null), 'Create', async (f) => {
      const r = await api('POST', '/api/routers', routerBody(f));
      toast(r.warning || 'Created', r.warning ? 'warning' : 'success'); await refreshRouterNames(); load();
    }))], holder));
    async function load() {
      const list = await api('GET', '/api/routers');
      clear(holder);
      holder.appendChild(table(['Name', 'Address', 'CoA port', 'State', ''], list.map((r) => h('tr', null,
        h('td', null, r.name), h('td', { class: 'mono' }, r.address === '0.0.0.0' ? '0.0.0.0 (any)' : r.address), h('td', null, r.coaPort), h('td', null, r.enable ? badge('enabled', 'success') : badge('disabled', 'secondary')),
        h('td', { class: 'text-end' },
          btn('', 'btn-outline-secondary', () => formModal('Edit ' + r.name, routerFields(r), 'Save', async (f) => { await api('PUT', '/api/routers/' + r.id, routerBody(f)); toast('Saved', 'success'); await refreshRouterNames(); load(); }), 'fa-edit'), ' ',
          btn('', 'btn-outline-danger', async () => { if (await confirmBox('Delete router', 'Delete "' + r.name + '"?', 'Delete', true)) { try { await api('DELETE', '/api/routers/' + r.id); await refreshRouterNames(); load(); } catch (e) { fail(e); } } }, 'fa-trash')))), 'No routers yet.'));
      holder.appendChild(h('p', { class: 'text-muted small mt-3' }, 'On the MikroTik: /radius add service=ppp,hotspot address=<this server> secret=<secret> ; /radius incoming set accept=yes port=<CoA port>'));
    }
    await load();
  };

  // ------------------------------------------------------------------ owners (main owner)

  pages.owners = async function () {
    const holder = h('div');
    content.appendChild(card('Owners', [btn('+ Create Owner', 'btn-dark', () => formModal('New owner', [
      field('Username', { id: 'username' }), field('Name', { id: 'name' }), field('Password (min 6)', { id: 'password', type: 'password', autocomplete: 'new-password' })], 'Create', async (f) => {
      await api('POST', '/api/owners', { username: valueOf(f, 'username'), name: valueOf(f, 'name') || valueOf(f, 'username'), password: valueOf(f, 'password') }); toast('Created', 'success'); load();
    }))], holder));
    async function load() {
      const list = await api('GET', '/api/owners');
      clear(holder);
      holder.appendChild(table(['Username', 'Name', 'Panel', 'Portal', 'Role', 'State', 'Created', ''], list.map((o) => h('tr', null,
        h('td', null, o.username), h('td', null, o.name), h('td', { class: 'mono' }, addr(o.panelHost, o.panelPath, '-')), h('td', { class: 'mono' }, addr(o.portalHost, o.portalPath, '-')), h('td', null, o.isMain ? badge('main', 'info') : 'owner'), h('td', null, o.enable ? badge('enabled', 'success') : badge('disabled', 'secondary')), h('td', null, formatDate(o.createdAt)),
        h('td', { class: 'text-end' },
          btn('', 'btn-outline-secondary', () => formModal('Edit ' + o.username, [field('Name', { id: 'name', value: o.name }), o.isMain ? null : field('Enabled', { id: 'enable', type: 'checkbox', value: o.enable })], 'Save', async (f) => {
            await api('PUT', '/api/owners/' + o.id, { name: valueOf(f, 'name'), enable: o.isMain ? true : valueOf(f, 'enable') }); toast('Saved', 'success'); load(); }), 'fa-edit'), ' ',
          btn('', 'btn-outline-info', async () => {
            const s = await api('GET', '/api/owners/' + o.id + '/sites');
            formModal('Addresses of ' + o.username, siteFields(s), 'Save', async (f) => { await api('PUT', '/api/owners/' + o.id + '/sites', siteBody(f)); toast('Saved', 'success'); load(); });
          }, 'fa-globe'), ' ',
          btn('', 'btn-outline-warning', () => formModal('New password for ' + o.username, [field('Password (min 6)', { id: 'password', type: 'password', autocomplete: 'new-password' })], 'Change', async (f) => {
            await api('POST', '/api/owners/' + o.id + '/password', { newPassword: valueOf(f, 'password') }); toast('Password changed', 'success'); }), 'fa-key'), ' ',
          o.isMain ? null : btn('', 'btn-outline-danger', async () => { if (await confirmBox('Delete owner', 'Delete "' + o.username + '" with ALL its users, profiles and routers?', 'Delete', true)) { try { await api('DELETE', '/api/owners/' + o.id); load(); } catch (e) { fail(e); } } }, 'fa-trash')))), 'No owners.'));
    }
    await load();
  };

  // ------------------------------------------------------------------ settings (main owner)

  const SETTING_LABELS = [
    ['radius.auth_port', 'RADIUS authentication port'], ['radius.acct_port', 'RADIUS accounting port'], ['radius.coa_port', 'Default CoA port'],
    ['radius.interim_interval', 'Interim update interval (seconds)'], ['radius.session_keep_days', 'Keep ended sessions (days, 0 = forever)'],
    ['web.port', 'Web port (owner panels and user portals)'],
  ];

  pages.settings = async function () {
    const values = await api('GET', '/api/settings');
    const form = h('form', { class: 'forms-sample col-lg-6 px-0', novalidate: true }, SETTING_LABELS.map((s) => field(s[1], { id: 's' + s[0].replace(/\W/g, '_'), type: 'number', value: values[s[0]] })),
      h('button', { class: 'btn btn-primary', type: 'submit' }, 'Save'));
    form.addEventListener('submit', async (ev) => {
      ev.preventDefault();
      const body = {};
      SETTING_LABELS.forEach((s) => { body[s[0]] = Number(valueOf(form, 's' + s[0].replace(/\W/g, '_'))); });
      try { await api('PUT', '/api/settings', body); toast('Saved. Restart MikroBase to apply the ports.', 'success'); } catch (e) { fail(e); }
    });
    content.appendChild(card('Settings', [], form));

    // the database: copy everything into another one and continue there
    const db = await api('GET', '/api/system/database');
    const type = h('select', { id: 'dbType', class: 'form-control' }, h('option', { value: 'sqlite' }, 'SQLite (a file)'), h('option', { value: 'postgres' }, 'PostgreSQL'));
    const target = h('input', { id: 'dbTarget', class: 'form-control' });
    const hint = h('small', { class: 'text-muted' });
    const sync = () => {
      const pg = type.value === 'postgres';
      target.placeholder = pg ? 'host=127.0.0.1 port=5432 dbname=mikrobase user=mikrobase password=...' : 'mikrobase.db';
      hint.textContent = pg ? 'The database must exist and be empty. The connection to PostgreSQL is not encrypted: use it on a trusted network.' : 'Path of the new file (it must not hold MikroBase data yet).';
    };
    type.addEventListener('change', sync); sync();
    const go = h('button', { class: 'btn btn-warning', type: 'button' }, 'Copy the data and switch');
    go.addEventListener('click', async () => {
      if (!target.value.trim()) { toast('Enter the target', 'error'); return; }
      if (!(await confirmBox('Switch database', 'All data is copied to the new database, then MikroBase restarts on it. RADIUS is paused meanwhile. The current database stays untouched as a backup.', 'Switch', false))) return;
      go.disabled = true;
      try {
        await api('POST', '/api/system/database', type.value === 'postgres' ? { type: 'postgres', connection: target.value.trim() } : { type: 'sqlite', sqlitePath: target.value.trim() });
        toast('Done. MikroBase is restarting, sign in again in a few seconds.', 'success');
        setTimeout(() => location.reload(), 4000);
      } catch (e) { go.disabled = false; fail(e); }
    });
    content.appendChild(card('Database', [], h('p', null, 'Now using: ', h('strong', null, db.type === 'postgres' ? 'PostgreSQL (' + db.postgresHost + ')' : 'SQLite (' + db.sqlitePath + ')')),
      h('div', { class: 'forms-sample col-lg-8 px-0' }, h('div', { class: 'form-group mb-3' }, h('label', { class: 'form-label' }, 'Switch to'), type), h('div', { class: 'form-group mb-3' }, h('label', { class: 'form-label' }, 'SQLite file or PostgreSQL connection'), target), hint, h('div', { class: 'mt-3' }, go))));
  };

  // ------------------------------------------------------------------ addresses of the panels

  function siteFields(s) {
    return [
      h('h5', { class: 'mt-2' }, 'Owner panel (you and your staff sign in here)'),
      field('Domain or sub-domain', { id: 'panelHost', value: s.panelHost, hint: 'for example panel.myshop.com (empty = any domain). Point its DNS record to this server.' }),
      field('Path', { id: 'panelPath', value: s.panelPath, hint: 'for example /manage (empty = the root of the domain)' }),
      h('h5', { class: 'mt-4' }, 'User portal (your customers sign in here)'),
      field('Domain or sub-domain', { id: 'portalHost', value: s.portalHost, hint: 'for example my.myshop.com' }),
      field('Path', { id: 'portalPath', value: s.portalPath, hint: 'for example /account' }),
    ];
  }
  const siteBody = (f) => ({ panelHost: valueOf(f, 'panelHost'), panelPath: valueOf(f, 'panelPath'), portalHost: valueOf(f, 'portalHost'), portalPath: valueOf(f, 'portalPath') });
  const addr = (host, path, fallback) => (host || path) ? (host || location.hostname) + (path || '') + '/' : fallback;

  pages.sites = async function () {
    const s = await api('GET', '/api/me/sites');
    const form = h('form', { class: 'forms-sample col-lg-6 px-0', novalidate: true }, siteFields(s), h('button', { class: 'btn btn-primary', type: 'submit' }, 'Save'));
    const info = h('p', { class: 'text-muted small' }, 'Both panels are served on the same port as this page. With nothing set, the owner panel is the root of the server and the user portal is at /portal/ (your customers must then also enter your name).');
    form.addEventListener('submit', async (ev) => {
      ev.preventDefault();
      try { await api('PUT', '/api/me/sites', siteBody(form)); toast('Saved. Panel: ' + addr(valueOf(form, 'panelHost'), valueOf(form, 'panelPath'), '(default)') + '  Portal: ' + addr(valueOf(form, 'portalHost'), valueOf(form, 'portalPath'), '/portal/'), 'success'); }
      catch (e) { fail(e); }
    });
    content.appendChild(card('My addresses', [], info, form));
  };

  // ------------------------------------------------------------------ my account

  pages.account = async function () {
    const form = h('form', { class: 'forms-sample col-lg-5 px-0', novalidate: true },
      field('Current password', { id: 'cur', type: 'password', autocomplete: 'current-password' }),
      field('New password (min 6)', { id: 'new', type: 'password', autocomplete: 'new-password' }),
      field('Repeat the new password', { id: 'new2', type: 'password', autocomplete: 'new-password' }),
      h('button', { class: 'btn btn-primary', type: 'submit' }, 'Change password'));
    form.addEventListener('submit', async (ev) => {
      ev.preventDefault();
      if (valueOf(form, 'new') !== valueOf(form, 'new2')) { toast('The new passwords differ', 'error'); return; }
      try {
        await api('POST', '/api/me/password', { currentPassword: valueOf(form, 'cur'), newPassword: valueOf(form, 'new') });
        me.defaultPassword = false; toast('Password changed', 'success'); form.reset();
      } catch (e) { fail(e); }
    });
    content.appendChild(card('My account: ' + me.username, [], form));
  };

  // ------------------------------------------------------------------ boot

  api('GET', '/api/me').then((data) => { me = data.owner; start(); }).catch(() => showLogin());
})();
