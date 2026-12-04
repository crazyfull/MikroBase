// MikroBase user portal: an end user signs in and sees time / volume left, sessions, changes the password.
(function () {
  'use strict';
  const { h, api, toast, formatBytes, formatSeconds, formatDate, field, valueOf, clear } = MB;
  const app = document.getElementById('app');
  let timer = null;

  function showLogin(needSeller) {
    if (timer) { clearInterval(timer); timer = null; }
    clear(app);
    const form = h('form', { class: 'forms-sample', novalidate: true },
      h('div', { class: 'text-center mb-4' }, h('h3', null, 'MikroBase'), h('p', { class: 'text-muted' }, 'Sign in to see your account')),
      field('Username', { id: 'user', autocomplete: 'username' }),
      field('Password', { id: 'pass', type: 'password', autocomplete: 'current-password' }),
      needSeller ? field('Seller (the name of the one who sold you the account)', { id: 'seller' }) : null,
      h('button', { class: 'btn btn-primary w-100', type: 'submit' }, 'Sign in'));
    form.addEventListener('submit', async (ev) => {
      ev.preventDefault();
      const body = { username: valueOf(form, 'user'), password: valueOf(form, 'pass') };
      if (needSeller) body.seller = valueOf(form, 'seller');
      try { await api('POST', '/api/login', body); showAccount(); }
      catch (e) {
        if (e.status === 409 && !needSeller) { toast(e.message, 'warning'); showLogin(true); } else toast(e.message, 'error');
      }
    });
    app.appendChild(h('div', { class: 'login-wrap' }, h('div', { class: 'card login-card' }, h('div', { class: 'card-body' }, form))));
  }

  const card = (title, ...body) => h('div', { class: 'card mb-3' }, h('div', { class: 'card-body' }, h('h4', { class: 'card-title' }, title), body));
  const badge = (text, tone) => h('span', { class: 'badge bg-' + tone }, text);

  function meter(label, remaining, limit) {
    if (remaining < 0 || !limit) return h('div', { class: 'mb-3' }, h('div', { class: 'k-label' }, label), h('div', null, 'Unlimited'));
    const pct = Math.max(0, Math.min(100, (remaining / limit) * 100));
    const fill = h('div', { class: 'bar-fill' + (pct < 10 ? ' low' : pct < 25 ? ' warn' : '') });
    fill.style.width = pct.toFixed(1) + '%';
    return h('div', { class: 'mb-3' }, h('div', { class: 'k-label' }, label),
      h('div', null, formatBytes(remaining), h('span', { class: 'text-muted' }, ' left of ' + formatBytes(limit))), h('div', { class: 'bar-track' }, fill));
  }

  function profileCard(p) {
    const tone = p.status === 'active' ? 'success' : p.status === 'waiting' ? 'warning' : 'danger';
    let timeLine;
    if (p.status === 'waiting') timeLine = 'Starts with your first login (' + (p.validitySeconds ? formatSeconds(p.validitySeconds) : 'no time limit') + ')';
    else if (p.remainingSeconds < 0) timeLine = 'No time limit';
    else timeLine = formatSeconds(p.remainingSeconds) + ' left' + (p.expiresAt ? ', ends ' + formatDate(p.expiresAt) : '');
    return card(p.nameForUsers || p.name, h('div', { class: 'mb-3' }, badge(p.status, tone), p.rateLimit ? h('span', { class: 'ms-2 text-muted mono' }, p.rateLimit) : null),
      h('div', { class: 'mb-3' }, h('div', { class: 'k-label' }, 'Time'), h('div', null, timeLine)),
      meter('Download', p.downloadRemaining, p.downloadLimit), meter('Upload', p.uploadRemaining, p.uploadLimit));
  }

  async function showAccount() {
    let me;
    try { me = await api('GET', '/api/me'); } catch (e) { showLogin(false); return; }
    clear(app);
    const sessions = h('div');
    const passForm = h('form', { class: 'forms-sample', novalidate: true },
      field('Current password', { id: 'cur', type: 'password', autocomplete: 'current-password' }),
      field('New password (min 4)', { id: 'new', type: 'password', autocomplete: 'new-password' }),
      field('Repeat the new password', { id: 'new2', type: 'password', autocomplete: 'new-password' }),
      h('button', { class: 'btn btn-primary', type: 'submit' }, 'Change password'));
    passForm.addEventListener('submit', async (ev) => {
      ev.preventDefault();
      if (valueOf(passForm, 'new') !== valueOf(passForm, 'new2')) { toast('The new passwords differ', 'error'); return; }
      try { await api('POST', '/api/password', { currentPassword: valueOf(passForm, 'cur'), newPassword: valueOf(passForm, 'new') }); toast('Password changed', 'success'); passForm.reset(); }
      catch (e) { toast(e.message, 'error'); }
    });
    const header = h('div', { class: 'd-flex justify-content-between align-items-center mb-3' },
      h('div', null, h('h3', { class: 'mb-0' }, me.username), h('div', { class: 'text-muted' }, me.seller ? 'Provider: ' + me.seller : '')),
      h('button', { class: 'btn btn-dark btn-sm', onclick: async () => { try { await api('POST', '/api/logout'); } catch (e) { /* ignore */ } showLogin(false); } }, h('i', { class: 'fa fa-sign-out me-1' }), 'Log out'));
    const status = h('div', { class: 'mb-3' }, me.enable ? badge('enabled', 'success') : badge('disabled', 'danger'), ' ',
      me.onlineSessions ? badge(me.onlineSessions + ' online now', 'info') : null);
    app.appendChild(h('div', { class: 'container py-4 portal-wrap' }, header, status,
      me.profiles.length ? me.profiles.map(profileCard) : card('Service', h('p', { class: 'text-muted mb-0' }, 'You have no active service. Contact your provider.')),
      card('Usage (recent sessions)', h('div', { class: 'row' },
        h('div', { class: 'col-6' }, h('div', { class: 'k-label' }, 'Downloaded'), h('div', { class: 'stat-num' }, formatBytes(me.recentDownloadBytes))),
        h('div', { class: 'col-6' }, h('div', { class: 'k-label' }, 'Uploaded'), h('div', { class: 'stat-num' }, formatBytes(me.recentUploadBytes))))),
      card('Sessions', sessions), card('Change password', passForm)));
    renderSessions(sessions, me.sessions);
    timer = setInterval(async () => { try { renderSessions(sessions, await api('GET', '/api/sessions')); } catch (e) { if (e.status === 401) showLogin(false); } }, 15000);
  }

  function renderSessions(holder, list) {
    clear(holder);
    const now = Math.floor(Date.now() / 1000);
    holder.appendChild(h('div', { class: 'table-responsive' }, h('table', { class: 'table table-hover table-sm' },
      h('thead', null, h('tr', null, ['Started', 'Duration', 'IP', 'Download', 'Upload', 'State'].map((x) => h('th', null, x)))),
      h('tbody', null, list.length ? list.map((s) => h('tr', null, h('td', null, formatDate(s.startedAt)),
        h('td', null, formatSeconds((s.active ? now : s.endedAt || s.lastUpdate) - s.startedAt)), h('td', { class: 'mono' }, s.framedIp),
        h('td', null, formatBytes(s.downloadBytes)), h('td', null, formatBytes(s.uploadBytes)), h('td', null, s.active ? badge('online', 'success') : 'ended')))
        : h('tr', null, h('td', { class: 'empty-row', colspan: 6 }, 'No sessions yet.'))))));
  }

  showAccount();
})();
