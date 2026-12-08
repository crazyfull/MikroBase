import { computed, onMounted, reactive, ref } from '../../res/vue.esm-browser.prod.js'
import AppTabs from '../components/ui/AppTabs.js'
import BaseButton from '../components/ui/BaseButton.js'
import SwitchToggle from '../components/ui/SwitchToggle.js'
import { authApi, settingsApi } from '../api/index.js'
import { useAuthStore } from '../stores/auth.js'
import { useConfirm } from '../composables/useConfirm.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { isValidSlug } from '../utils/validators.js'

export default {
  name: 'SettingsView',
  components: { AppTabs, BaseButton, SwitchToggle },
  setup() {
    const auth = useAuthStore()
    const notify = useNotify()
    const { confirm } = useConfirm()

    const tabs = computed(() => [
      { key: 'account', label: 'Account' },
      { key: 'sites', label: 'Addresses' },
      { key: 'cleanup', label: 'Cleanup' },
      ...(auth.isMainOwner
        ? [
            { key: 'radius', label: 'RADIUS' },
            { key: 'history', label: 'History' },
            { key: 'web', label: 'Web server' },
            { key: 'database', label: 'Database' },
          ]
        : []),
    ])
    const tab = ref('account')
    const busy = reactive({})
    const restartNeeded = ref(false)

    async function run(flag, fn, okMessage) {
      busy[flag] = true
      try {
        const r = await fn()
        if (okMessage) notify.success(okMessage)
        return r ?? true
      } catch (e) {
        notify.error(errorMessage(e))
        return false
      } finally {
        busy[flag] = false
      }
    }

    // ---- account
    const pw = reactive({ current: '', new: '', confirm: '' })
    async function changePassword() {
      if (pw.new !== pw.confirm) return notify.error('Passwords are not equal.')
      if (pw.new.length < 6) return notify.error('The new password must be at least 6 characters.')
      if (await run('password', () => authApi.changePassword(pw.current, pw.new), 'Password changed successfully.')) {
        Object.assign(pw, { current: '', new: '', confirm: '' })
        if (auth.user) auth.user.defaultPassword = false
      }
    }

    // ---- addresses
    const sites = reactive({ panelHost: '', panelPath: '', portalHost: '', portalPath: '' })
    async function saveSites() {
      for (const p of [sites.panelPath, sites.portalPath]) if (p && !isValidSlug(p.trim())) return notify.error('A path may hold letters, digits, "_" and "-" (for example /manage).')
      await run('sites', () => settingsApi.saveMySites({ ...sites }), 'The addresses were saved. They work right away.')
    }

    // ---- cleanup of long expired users
    const cleanup = reactive({ auto: 0, days: 30, count: null })
    const saveCleanupAuto = () => run('cleanauto', () => settingsApi.saveCleanup(Number(cleanup.auto)), 'Saved.')
    async function countCleanup() {
      const days = Number(cleanup.days)
      if (!(days >= 1)) return notify.error('Enter the number of days (1 or more).')
      if (await run('cleancount', async () => { cleanup.count = (await settingsApi.runCleanup(days, true)).count }, null)) return
    }
    async function runCleanup() {
      const days = Number(cleanup.days)
      if (!(days >= 1)) return notify.error('Enter the number of days (1 or more).')
      await countCleanup()
      if (!cleanup.count) return notify.info ? notify.info('No user matches.') : notify.success('No user matches.')
      if (!(await confirm({ title: 'Delete expired users', message: `Permanently delete ${cleanup.count} user(s) whose profiles all expired ${days} or more days ago?`, confirmText: 'Delete', variant: 'danger' }))) return
      if (await run('cleanrun', async () => { const r = await settingsApi.runCleanup(days, false); notify.success(`${r.deleted} user(s) deleted.`) }, null)) cleanup.count = null
    }

    // ---- main owner settings
    const values = reactive({
      'radius.auth_port': 1812, 'radius.acct_port': 1813, 'radius.coa_port': 3799, 'radius.interim_interval': 300,
      'radius.session_keep_days': 90, 'radius.max_sessions_per_user': 100, 'stats.radius_days': 30, 'stats.server_days': 7, 'stats.radius_interval': 60, 'stats.server_interval': 5, 'web.port': 8080, 'web.session_minutes': 10080,
    })
    const saveValues = (keys, flag) =>
      run(flag, async () => {
        const body = {}
        for (const k of keys) body[k] = Number(values[k])
        await settingsApi.save(body)
        restartNeeded.value = restartNeeded.value || keys.some((k) => /port$/.test(k))
      }, 'Saved.')

    // ---- HTTPS
    const https = reactive({ enabled: false, port: 8443, forceHttps: false, mode: 'selfsigned', certPath: '', keyPath: '', certPem: '', keyPem: '', source: 'pem' })
    let webPortSaved = 0
    // one Save button for the whole tab: port, login lifetime and HTTPS
    // a new self-signed certificate for the address the panel is opened with; it is stored when Save is pressed
    async function generateCertificate() {
      if (https.certPem && !(await confirm({ title: 'Generate certificate', message: 'The certificate and key in the fields are replaced by a new one.', confirmText: 'Generate', variant: 'warning' }))) return
      await run('cert', async () => {
        const c = await settingsApi.generateCertificate(location.hostname)
        https.certPem = c.certPem
        https.keyPem = c.keyPem
        https.source = 'pem'
      }, 'Generated. Press Save to use it; browsers will ask once to trust it and then remember.')
    }

    async function saveWeb() {
      if (https.forceHttps && !https.enabled) return notify.error('Force HTTPS needs HTTPS to be enabled.')
      if (https.enabled && https.forceHttps && !(await confirm({ title: 'Force HTTPS', message: 'After the restart the plain HTTP port only redirects to HTTPS. If the certificate does not work you lose the panel; then run "mikrobase --reset-https" on the server. Continue?', confirmText: 'Save', variant: 'warning' }))) return
      const portBefore = webPortSaved
      if (!(await run('https', () => settingsApi.save({ 'web.port': Number(values['web.port']), 'web.session_minutes': Number(values['web.session_minutes']) }), null))) return
      webPortSaved = Number(values['web.port'])
      if (webPortSaved !== portBefore) restartNeeded.value = true
      const body = { enabled: https.enabled, port: Number(https.port), forceHttps: https.forceHttps, mode: https.mode }
      if (https.mode === 'custom') {
        if (https.source === 'pem') Object.assign(body, { certPem: https.certPem, keyPem: https.keyPem })
        else Object.assign(body, { certPath: https.certPath, keyPath: https.keyPath })
      }
      if (await run('https', () => settingsApi.saveHttps(body), 'Saved. Restart MikroBase to apply it.')) {
        restartNeeded.value = true
        Object.assign(https, { certPem: '', keyPem: '' })
      }
    }
    async function restart() {
      if (!(await confirm({ title: 'Restart MikroBase', message: 'The RADIUS and web servers restart now (a few seconds). Continue?', confirmText: 'Restart', variant: 'warning' }))) return
      if (await run('restart', () => settingsApi.restart(), 'Restarting... the page reloads in a few seconds.')) {
        setTimeout(() => location.reload(), 5000)
      }
    }

    // ---- database
    const db = reactive({ current: null, type: 'sqlite', target: '' })
    const dbHint = computed(() => (db.type === 'postgres' ? 'The database must exist and be empty. The connection to PostgreSQL is not encrypted: use it on a trusted network.' : 'Path of the new file (it must not hold MikroBase data yet).'))
    async function switchDatabase() {
      if (!db.target.trim()) return notify.error('Enter the target.')
      if (!(await confirm({ title: 'Switch database', message: 'All data is copied to the new database, then MikroBase restarts on it. RADIUS is paused meanwhile. The current database stays untouched as a backup.', confirmText: 'Switch', variant: 'warning' }))) return
      const body = db.type === 'postgres' ? { type: 'postgres', connection: db.target.trim() } : { type: 'sqlite', sqlitePath: db.target.trim() }
      if (await run('db', () => settingsApi.switchDatabase(body), 'Done. MikroBase is restarting, sign in again in a few seconds.')) setTimeout(() => location.reload(), 4000)
    }

    async function load() {
      try {
        Object.assign(sites, await settingsApi.mySites())
        cleanup.auto = (await settingsApi.cleanup()).days
        if (auth.isMainOwner) {
          Object.assign(values, await settingsApi.get())
          webPortSaved = Number(values['web.port'])
          const h = await settingsApi.https()
          Object.assign(https, { enabled: h.enabled, port: h.port, forceHttps: h.forceHttps, mode: h.mode, certPath: h.certPath, keyPath: h.keyPath, source: h.certPath ? 'path' : 'pem' })
          db.current = await settingsApi.database()
        }
      } catch (e) {
        notify.error(errorMessage(e))
      }
    }
    onMounted(load)

    const sitePreview = computed(() => `${sites.panelHost || location.hostname}${sites.panelPath || ''}/`)
    const portalPreview = computed(() => `${sites.portalHost || location.hostname}${sites.portalPath || '/portal'}/`)

    return { cleanup, saveCleanupAuto, countCleanup, runCleanup, auth, tabs, tab, busy, restartNeeded, pw, changePassword, sites, saveSites, sitePreview, portalPreview, values, saveValues, https, generateCertificate, location: window.location, saveWeb, restart, db, dbHint, switchDatabase }
  },
  template: `
  <div class="row"><div class="grid-margin"><div class="card"><div class="card-body">
    <div v-if="restartNeeded" class="alert alert-warning d-flex justify-content-between align-items-center">
      <span><i class="fa fa-warning me-2"></i>Port or HTTPS changes apply after a restart.</span>
      <BaseButton variant="warning" :loading="busy.restart" class="btn-sm" @click="restart">Restart now</BaseButton>
    </div>
    <AppTabs v-model="tab" :tabs="tabs">
      <form v-show="tab === 'account'" class="forms-sample mb-4" @submit.prevent="changePassword">
        <h4>Change Password</h4>
        <p class="card-description">The password of user "{{ auth.user?.username }}" will be changed.</p>
        <hr />
        <div class="col-lg-6 px-0">
          <div class="form-group"><label>Current password</label><input v-model="pw.current" type="password" class="form-control" autocomplete="current-password" /></div>
          <div class="form-group"><label>New password</label><input v-model="pw.new" type="password" class="form-control" autocomplete="new-password" /></div>
          <div class="form-group"><label>Confirm password</label><input v-model="pw.confirm" type="password" class="form-control" autocomplete="new-password" /></div>
        </div>
        <BaseButton type="submit" :loading="busy.password">Save</BaseButton>
      </form>

      <form v-show="tab === 'sites'" class="forms-sample mb-4" @submit.prevent="saveSites">
        <p class="card-description">The addresses of your panel and your customers' portal. Both are served on the same port as this page. Point the DNS record of a domain to this server.</p>
        <hr />
        <div class="col-lg-6 px-0">
          <h6>Panel <small class="text-muted">{{ sitePreview }}</small></h6>
          <div class="form-group"><label>Domain or sub-domain</label><input v-model="sites.panelHost" class="form-control" placeholder="panel.myshop.com (empty = any domain)" /></div>
          <div class="form-group"><label>Path</label><input v-model="sites.panelPath" class="form-control" placeholder="/manage (empty = the root)" /></div>
          <h6 class="mt-4">User portal <small class="text-muted">{{ portalPreview }}</small></h6>
          <div class="form-group"><label>Domain or sub-domain</label><input v-model="sites.portalHost" class="form-control" placeholder="my.myshop.com" /></div>
          <div class="form-group"><label>Path</label><input v-model="sites.portalPath" class="form-control" placeholder="/account" /></div>
        </div>
        <p class="text-muted small">Lost the address? On the server run <code>mikrobase --sites</code> to see it and <code>mikrobase --reset-sites</code> to clear every domain and path (then the panel is at <code>/</code> and the portal at <code>/portal</code> of the server address).</p>
        <BaseButton type="submit" :loading="busy.sites">Save</BaseButton>
      </form>

      <div v-show="tab === 'cleanup'" class="forms-sample mb-4">
        <p class="card-description">Users whose profiles are all expired (none active or unused) can be deleted a number of days after their last profile ended.</p>
        <hr />
        <div class="col-lg-6 px-0">
          <form class="form-group" @submit.prevent="saveCleanupAuto">
            <label>Automatic clean-up (days after expiry, 0 = off)</label>
            <div class="input-group"><input v-model="cleanup.auto" type="number" min="0" max="3650" class="form-control" /><BaseButton type="submit" variant="outline-secondary" :loading="busy.cleanauto">Save</BaseButton></div>
            <small class="text-muted">checked every hour; deleted users cannot be restored.</small>
          </form>
          <hr />
          <div class="form-group">
            <label>Clean now: expired for at least (days)</label>
            <input v-model="cleanup.days" type="number" min="1" max="3650" class="form-control" @input="cleanup.count = null" />
            <small v-if="cleanup.count !== null" class="text-muted">{{ cleanup.count }} user(s) match.</small>
          </div>
          <BaseButton variant="outline-secondary" class="me-2" :loading="busy.cleancount" @click="countCleanup">Preview</BaseButton>
          <BaseButton variant="danger" :loading="busy.cleanrun" @click="runCleanup">Delete</BaseButton>
        </div>
      </div>

      <form v-if="auth.isMainOwner" v-show="tab === 'radius'" class="forms-sample mb-4" @submit.prevent="saveValues(['radius.auth_port', 'radius.acct_port', 'radius.coa_port', 'radius.interim_interval'], 'radius')">
        <p class="card-description">RADIUS ports apply after a restart.</p>
        <hr />
        <div class="col-lg-6 px-0">
          <div class="form-group"><label>Authentication port</label><input v-model="values['radius.auth_port']" type="number" class="form-control" /></div>
          <div class="form-group"><label>Accounting port</label><input v-model="values['radius.acct_port']" type="number" class="form-control" /></div>
          <div class="form-group"><label>Default CoA port</label><input v-model="values['radius.coa_port']" type="number" class="form-control" /></div>
          <div class="form-group"><label>Interim update interval (seconds)</label><input v-model="values['radius.interim_interval']" type="number" class="form-control" /></div>
        </div>
        <BaseButton type="submit" :loading="busy.radius">Save</BaseButton>
      </form>

      <form v-if="auth.isMainOwner" v-show="tab === 'history'" class="forms-sample mb-4" @submit.prevent="saveValues(['radius.session_keep_days', 'radius.max_sessions_per_user', 'stats.radius_days', 'stats.server_days', 'stats.radius_interval', 'stats.server_interval'], 'history')">
        <h5>Session history</h5>
        <p class="card-description">The session history is a ring: only the newest sessions of every user are kept.</p>
        <div class="col-lg-6 px-0">
          <div class="form-group"><label>Sessions kept per user</label><input v-model="values['radius.max_sessions_per_user']" type="number" min="10" class="form-control" /><small class="text-muted">default 100, the oldest ended sessions are removed</small></div>
          <div class="form-group"><label>Keep ended sessions (days, 0 = forever)</label><input v-model="values['radius.session_keep_days']" type="number" min="0" class="form-control" /></div>
        </div>
        <hr />
        <h5>Dashboard graphs</h5>
        <p class="card-description">How long the history is kept and how finely it is saved. A finer interval gives sharper peaks but more rows (1 second = 86,400 rows per day for the server, and per member for RADIUS). The values are collected in memory and written in batches, so the load on the database stays small. Old history is deleted every hour.</p>
        <div class="row">
          <div class="col-lg-6">
            <div class="form-group"><label>RADIUS traffic and requests: keep (days)</label><input v-model="values['stats.radius_days']" type="number" min="1" max="3650" class="form-control" /><small class="text-muted">default 30</small></div>
            <div class="form-group"><label>RADIUS traffic and requests: one point per (seconds)</label><input v-model="values['stats.radius_interval']" type="number" min="1" max="3600" class="form-control" /><small class="text-muted">default 60, a point per member</small></div>
          </div>
          <div class="col-lg-6">
            <div class="form-group"><label>Server and MikroBase load: keep (days)</label><input v-model="values['stats.server_days']" type="number" min="1" max="365" class="form-control" /><small class="text-muted">default 7</small></div>
            <div class="form-group"><label>Server and MikroBase load: sample every (seconds)</label><input v-model="values['stats.server_interval']" type="number" min="1" max="3600" class="form-control" /><small class="text-muted">default 5, each sample is the average of that interval</small></div>
          </div>
        </div>
        <BaseButton type="submit" :loading="busy.history">Save</BaseButton>
      </form>

      <form v-if="auth.isMainOwner" v-show="tab === 'web'" class="forms-sample mb-4" @submit.prevent="saveWeb">
        <p class="card-description">The web port serves every panel and user portal (told apart by domain and path).</p>
        <hr />
        <div class="col-lg-6 px-0">
          <div class="form-group">
            <label>HTTP port</label>
            <input v-model="values['web.port']" type="number" class="form-control" />
          </div>
          <div class="form-group">
            <label>Stay signed in (minutes without activity)</label>
            <input v-model="values['web.session_minutes']" type="number" min="5" class="form-control" />
            <small class="text-muted">default 10080 (7 days). Applies to panels and portals; used now, no restart needed.</small>
          </div>
          <hr />
          <h6>HTTPS</h6>
          <div class="form-group"><label class="me-2">Enable HTTPS</label><SwitchToggle v-model="https.enabled" /></div>
          <div class="form-group"><label>HTTPS port</label><input v-model="https.port" type="number" min="1" max="65535" class="form-control" :disabled="!https.enabled" /></div>
          <div class="form-group"><label class="me-2">Force HTTPS</label><SwitchToggle v-model="https.forceHttps" /><small class="d-block text-muted">the plain HTTP port only redirects to HTTPS</small></div>
          <div class="form-group">
            <label>Certificate</label>
            <select v-model="https.mode" class="form-select" :disabled="!https.enabled"><option value="selfsigned">Self-signed (made automatically)</option><option value="custom">My own certificate and key</option></select>
          </div>
          <template v-if="https.enabled && https.mode === 'custom'">
            <div class="form-group">
              <select v-model="https.source" class="form-select"><option value="pem">Paste the certificate and key</option><option value="path">Files on the server</option></select>
            </div>
            <template v-if="https.source === 'pem'">
              <div class="form-group"><BaseButton variant="outline-primary" :loading="busy.cert" @click="generateCertificate"><i class="fa fa-fw fa-key"></i> Generate certificate</BaseButton>
                <small class="d-block text-muted">Makes a self-signed certificate (10 years) for {{ location.hostname }} and fills both fields. Because it is saved, it stays the same after restarts and the browser has to trust it only once.</small></div>
              <div class="form-group"><label>Certificate (PEM, with the chain)</label><textarea v-model="https.certPem" rows="5" class="form-control" placeholder="-----BEGIN CERTIFICATE-----" spellcheck="false"></textarea></div>
              <div class="form-group"><label>Private key (PEM)</label><textarea v-model="https.keyPem" rows="5" class="form-control" placeholder="-----BEGIN PRIVATE KEY-----" spellcheck="false"></textarea></div>
              <small v-if="https.certPath" class="text-muted d-block mb-2">Now in use: {{ https.certPath }} (leave empty to keep it)</small>
            </template>
            <template v-else>
              <div class="form-group"><label>Certificate file</label><input v-model="https.certPath" class="form-control" placeholder="/etc/ssl/mikrobase/cert.pem" /></div>
              <div class="form-group"><label>Private key file</label><input v-model="https.keyPath" class="form-control" placeholder="/etc/ssl/mikrobase/key.pem" /></div>
            </template>
          </template>
        </div>
        <BaseButton type="submit" :loading="busy.https">Save</BaseButton>
      </form>

      <div v-if="auth.isMainOwner" v-show="tab === 'database'" class="forms-sample mb-4">
        <p class="card-description">Copy everything into another database and continue there.</p>
        <hr />
        <p v-if="db.current">Now using: <strong>{{ db.current.type === 'postgres' ? 'PostgreSQL (' + db.current.postgresHost + ')' : 'SQLite (' + db.current.sqlitePath + ')' }}</strong></p>
        <div class="col-lg-8 px-0">
          <div class="form-group"><label>Switch to</label><select v-model="db.type" class="form-select"><option value="sqlite">SQLite (a file)</option><option value="postgres">PostgreSQL</option></select></div>
          <div class="form-group"><label>{{ db.type === 'postgres' ? 'PostgreSQL connection' : 'SQLite file' }}</label><input v-model="db.target" class="form-control" :placeholder="db.type === 'postgres' ? 'host=127.0.0.1 port=5432 dbname=mikrobase user=mikrobase password=...' : 'mikrobase.db'" autocomplete="off" /><small class="text-muted">{{ dbHint }}</small></div>
        </div>
        <BaseButton variant="warning" :loading="busy.db" @click="switchDatabase">Copy the data and switch</BaseButton>
      </div>
    </AppTabs>
  </div></div></div></div>
  `,
}
