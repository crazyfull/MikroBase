import { computed, onBeforeUnmount, onMounted, reactive, ref, watch } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import RefreshButton from '../components/ui/RefreshButton.js'
import AppTabs from '../components/ui/AppTabs.js'
import BaseButton from '../components/ui/BaseButton.js'
import SwitchToggle from '../components/ui/SwitchToggle.js'
import { cloudApi } from '../api/index.js'
import { useAuthStore } from '../stores/auth.js'
import { useConfirm } from '../composables/useConfirm.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { useAutoRefresh } from '../composables/useAutoRefresh.js'
import { formatBytes } from '../utils/format.js'

// Backups on Google Drive. Every owner takes backups and restores its own part; the main owner also backs up and
// restores everything and sets Google Drive up. Requests wait in one queue on the server and run one by one.
export default {
  name: 'CloudView',
  components: { PageHeader, RefreshButton, AppTabs, BaseButton, SwitchToggle },
  setup() {
    const auth = useAuthStore()
    const notify = useNotify()
    const { confirm } = useConfirm()
    const isMain = computed(() => auth.isMainOwner)

    const tab = ref('backups')
    const tabs = computed(() => [
      { key: 'backups', label: 'Backups' },
      { key: 'history', label: 'History' },
      ...(isMain.value ? [{ key: 'settings', label: 'Settings' }] : []),
    ])
    const status = ref({ configured: true, queue: [], minIntervalMinutes: 0 })
    const backups = ref([])
    const history = ref([])
    const quota = ref(null)
    const loaded = ref(false)
    const listError = ref('')
    const busy = reactive({})
    const queueActive = computed(() => status.value.queue.length > 0)

    const when = (t) => (t ? new Date(t * 1000).toLocaleString() : '—')
    const scopeText = (s) => (s === 'full' ? 'Everything' : 'One panel')
    const actionText = (a) => (a === 'backup' ? 'Backup' : 'Restore')
    const usedPercent = computed(() => (quota.value && quota.value.limit ? Math.min(100, (quota.value.used / quota.value.limit) * 100) : 0))

    async function loadStatus() {
      try { status.value = await cloudApi.status() } catch (e) { notify.error(errorMessage(e)) }
    }
    async function loadBackups() {
      if (!status.value.configured) { backups.value = []; listError.value = ''; return }
      try { backups.value = await cloudApi.backups(); listError.value = '' } catch (e) { listError.value = errorMessage(e) }
    }
    async function loadHistory() {
      try { history.value = await cloudApi.history(100) } catch (e) { notify.error(errorMessage(e)) }
    }
    async function loadQuota() {
      if (!isMain.value || !status.value.configured) return
      try { quota.value = await cloudApi.quota() } catch { quota.value = null }
    }
    async function load() {
      await loadStatus()
      await Promise.all([loadBackups(), loadHistory(), loadQuota()])
      loaded.value = true
    }

    async function run(flag, fn, okMessage) {
      busy[flag] = true
      try { await fn(); if (okMessage) notify.success(okMessage); return true } catch (e) { notify.error(errorMessage(e)); return false } finally { busy[flag] = false }
    }

    async function backupNow(scope) {
      if (await run('backup' + scope, () => cloudApi.backup(isMain.value ? { scope } : {}), 'The backup was added to the queue.')) await loadStatus()
    }
    async function restore(b, mine) {
      const ownPart = !isMain.value || mine || b.scope === 'owner'
      const text = ownPart
        ? 'All the settings and users of your panel are replaced by the ones in this backup (' + when(b.createdAt) + '). A safety copy of the current data is made first.'
        : 'EVERYTHING (all members) is replaced by the data of this backup (' + when(b.createdAt) + ') and MikroBase restarts. A safety copy of the current data is made first.'
      if (!(await confirm({ title: 'Restore backup', message: text, confirmText: 'Restore', variant: 'danger' }))) return
      const body = ownPart && b.scope === 'full' ? { ownerId: auth.user.id } : {}
      if (await run('r' + b.id, () => cloudApi.restore(b.id, body), 'The restore was added to the queue.')) await loadStatus()
    }
    async function removeBackup(b) {
      if (!(await confirm({ title: 'Delete backup', message: `Delete ${b.name} from Google Drive?`, confirmText: 'Delete', variant: 'danger' }))) return
      if (await run('d' + b.id, () => cloudApi.remove(b.id), 'The backup was deleted.')) await loadBackups()
    }

    // ---- settings (main owner)
    const form = reactive({ clientId: '', clientSecret: '', refreshToken: '', clientSecretSet: false, refreshTokenSet: false, folder: 'default', autoEnabled: false, autoHours: 24, keepBackups: 7, minIntervalMinutes: 10, historyKeep: 100 })
    async function loadSettings() {
      if (!isMain.value) return
      try {
        const s = await cloudApi.settings()
        Object.assign(form, s, { clientSecret: '', refreshToken: '' })
      } catch (e) { notify.error(errorMessage(e)) }
    }
    async function saveSettings() {
      const body = {
        clientId: form.clientId.trim(), folder: form.folder.trim(), autoEnabled: form.autoEnabled,
        autoHours: Number(form.autoHours), keepBackups: Number(form.keepBackups),
        minIntervalMinutes: Number(form.minIntervalMinutes), historyKeep: Number(form.historyKeep),
      }
      if (form.clientSecret) body.clientSecret = form.clientSecret.trim()
      if (form.refreshToken) body.refreshToken = form.refreshToken.trim()
      if (await run('settings', () => cloudApi.saveSettings(body), 'Settings saved.')) { await loadSettings(); await load() }
    }

    // ---- recovery key: the access data lives in the database, so it is not inside the backups; keep a copy outside
    const kitText = ref('')
    async function downloadKit() {
      await run('kit', async () => {
        const kit = await cloudApi.recovery()
        const url = URL.createObjectURL(new Blob([JSON.stringify(kit, null, 2)], { type: 'application/json' }))
        const a = document.createElement('a')
        a.href = url
        a.download = 'mikrobase-cloud-recovery.json'
        document.body.appendChild(a)
        a.click()
        a.remove()
        setTimeout(() => URL.revokeObjectURL(url), 5000)
      })
    }
    function pickKitFile(e) {
      const file = e.target.files && e.target.files[0]
      if (!file) return
      const reader = new FileReader()
      reader.onload = () => { kitText.value = String(reader.result || '') }
      reader.readAsText(file)
      e.target.value = ''
    }
    async function importKit() {
      let kit
      try { kit = JSON.parse(kitText.value) } catch (e) { return notify.error('This is not a recovery key.') }
      if (await run('kit', () => cloudApi.importRecovery(kit), 'The recovery key is loaded. Your backups are listed now.')) {
        kitText.value = ''
        await loadSettings()
        await load()
      }
    }

    // ---- "Connect to Google": Google shows a page where a short code is typed; the refresh token comes by itself
    const connectInfo = ref(null)
    let pollTimer = null
    function stopConnect() { clearTimeout(pollTimer); pollTimer = null; connectInfo.value = null }
    async function pollConnect(deviceCode, seconds, until) {
      if (!connectInfo.value || connectInfo.value.deviceCode !== deviceCode) return
      if (Date.now() > until) { stopConnect(); return notify.error('The code expired. Try again.') }
      try {
        const r = await cloudApi.authPoll(deviceCode)
        if (r.status === 'done') { stopConnect(); notify.success('Connected to Google Drive.'); await loadSettings(); await load(); return }
        if (r.status === 'denied') { stopConnect(); return notify.error('Access was not allowed on the Google page.') }
        if (r.status === 'expired') { stopConnect(); return notify.error('The code expired. Try again.') }
        if (r.status === 'failed') { stopConnect(); return notify.error(r.message || 'Google refused.') }
      } catch (e) { /* a network hiccup: try again */ }
      pollTimer = setTimeout(() => pollConnect(deviceCode, seconds, until), seconds * 1000)
    }
    async function connect() {
      if (!form.clientId.trim() || (!form.clientSecret && !form.clientSecretSet)) return notify.error('Enter the client id and the client secret first.')
      const body = { clientId: form.clientId.trim() }
      if (form.clientSecret) body.clientSecret = form.clientSecret.trim()
      if (!(await run('connect', async () => {
        await cloudApi.saveSettings(body)
        const a = await cloudApi.authStart()
        connectInfo.value = a
        pollTimer = setTimeout(() => pollConnect(a.deviceCode, Math.max(3, a.interval || 5), Date.now() + (a.expiresIn || 1800) * 1000), Math.max(3, a.interval || 5) * 1000)
        await loadSettings()
      }))) return
    }

    const { left, spinning, refresh } = useAutoRefresh(load, 30)
    // while requests are waiting or running the queue is looked at more often
    let fast = null
    watch(queueActive, (active) => {
      clearInterval(fast)
      fast = null
      if (active) fast = setInterval(async () => { await loadStatus(); if (!queueActive.value) { loadBackups(); loadHistory(); loadQuota() } }, 2500)
    })
    onMounted(loadSettings)
    onBeforeUnmount(() => { clearInterval(fast); clearTimeout(pollTimer) })

    return { kitText, downloadKit, pickKitFile, importKit, auth, isMain, tab, tabs, status, backups, history, quota, loaded, listError, busy, queueActive, when, scopeText, actionText, usedPercent, formatBytes, backupNow, restore, removeBackup, form, saveSettings, connect, connectInfo, stopConnect, left, spinning, refresh }
  },
  template: `
  <div class="row"><div class="grid-margin"><div class="card"><div class="card-body">
    <PageHeader title="Cloud">
      <RefreshButton :spinning="spinning" :left="left" @click="refresh" />
    </PageHeader>
    <p class="card-description">Backups on Google Drive, in the folder Mikrobase/{{ status.folder || 'default' }}.
      <template v-if="!isMain">You can take a backup and restore your own panel (its settings and users) from any backup.</template></p>

    <div v-if="!status.configured" class="alert alert-warning">
      Google Drive is not set up yet.<template v-if="isMain"> Open the Settings tab and enter the Google access data.</template><template v-else> Ask the main owner to set it up.</template>
    </div>

    <div v-if="status.queue.length" class="alert alert-info">
      <strong>Queue</strong>
      <div v-for="j in status.queue" :key="j.id" class="small">
        <i class="fa fa-fw" :class="j.running ? 'fa-spinner fa-spin' : 'fa-clock-o'"></i>
        {{ actionText(j.action) }} ({{ scopeText(j.scope) }}) by {{ j.by }} — {{ j.running ? j.stage : 'waiting' }}
      </div>
    </div>

    <div v-if="isMain && quota" class="mb-3">
      <div class="d-flex justify-content-between small mb-1">
        <span>Google Drive space</span>
        <span>{{ formatBytes(quota.used) }}<template v-if="quota.limit"> of {{ formatBytes(quota.limit) }} ({{ usedPercent.toFixed(1) }}%)</template><template v-else> used</template></span>
      </div>
      <div class="progress" style="height: 10px;"><div class="progress-bar" :class="usedPercent > 90 ? 'bg-danger' : usedPercent > 75 ? 'bg-warning' : 'bg-success'" role="progressbar" :style="{ width: (quota.limit ? usedPercent : 0) + '%' }"></div></div>
    </div>

    <AppTabs v-model="tab" :tabs="tabs">
      <div v-show="tab === 'backups'">
        <div class="mb-3 d-flex flex-wrap gap-2 align-items-center">
          <BaseButton v-if="isMain" :loading="busy.backupfull" :disabled="!status.configured" @click="backupNow('full')"><i class="fa fa-fw fa-cloud-upload"></i> Back up everything</BaseButton>
          <BaseButton :variant="isMain ? 'outline-primary' : 'primary'" :loading="busy.backupowner" :disabled="!status.configured" @click="backupNow('owner')"><i class="fa fa-fw fa-cloud-upload"></i> Back up my panel</BaseButton>
          <span v-if="status.minIntervalMinutes" class="text-muted small">At least {{ status.minIntervalMinutes }} minute(s) between two backups.</span>
        </div>
        <div v-if="listError" class="alert alert-danger">{{ listError }}</div>
        <div class="table-responsive">
          <table class="table table-hover">
            <thead><tr><th>Date</th><th>Type</th><th class="d-none d-md-table-cell">By</th><th class="d-none d-sm-table-cell">Size</th><th class="text-end">Actions</th></tr></thead>
            <tbody>
              <tr v-if="!loaded"><td colspan="5" class="text-center text-muted">Loading...</td></tr>
              <tr v-else-if="!backups.length"><td colspan="5" class="text-center text-muted">No backups yet.</td></tr>
              <tr v-for="b in backups" :key="b.id">
                <td>{{ when(b.createdAt) }}</td>
                <td>{{ scopeText(b.scope) }}<template v-if="b.scope === 'owner' && b.ownerName"> ({{ b.ownerName }})</template></td>
                <td class="d-none d-md-table-cell">{{ b.createdBy || '—' }}</td>
                <td class="d-none d-sm-table-cell">{{ formatBytes(b.size) }}</td>
                <td class="text-end"><div class="d-inline-flex flex-nowrap gap-1">
                  <button class="btn btn-sm btn-outline-primary head-btn" :disabled="busy['r' + b.id]" :title="isMain && b.scope === 'full' ? 'Restore everything' : 'Restore my panel'" @click="restore(b, false)"><i class="fa fa-fw fa-undo"></i></button>
                  <button v-if="isMain && b.scope === 'full'" class="btn btn-sm btn-outline-secondary head-btn" title="Restore only my own panel from this backup" @click="restore(b, true)"><i class="fa fa-fw fa-user"></i></button>
                  <button v-if="isMain" class="btn btn-sm btn-outline-danger head-btn" title="Delete" :disabled="busy['d' + b.id]" @click="removeBackup(b)"><i class="fa fa-fw fa-trash"></i></button>
                </div></td>
              </tr>
            </tbody>
          </table>
        </div>
      </div>

      <div v-show="tab === 'history'">
        <div class="table-responsive">
          <table class="table table-hover">
            <thead><tr><th>Date</th><th>Action</th><th>Type</th><th>By</th><th>Result</th><th>Time</th></tr></thead>
            <tbody>
              <tr v-if="!history.length"><td colspan="6" class="text-center text-muted">Nothing yet.</td></tr>
              <tr v-for="h in history" :key="h.id">
                <td>{{ when(h.at) }}</td>
                <td>{{ actionText(h.action) }}</td>
                <td>{{ scopeText(h.scope) }}</td>
                <td>{{ h.by }}</td>
                <td><span v-if="h.success" class="text-success"><i class="fa fa-fw fa-check"></i> Success</span><span v-else class="text-danger" :title="h.message"><i class="fa fa-fw fa-times"></i> Failed<template v-if="h.message"> — {{ h.message }}</template></span></td>
                <td>{{ h.seconds }} s</td>
              </tr>
            </tbody>
          </table>
        </div>
      </div>

      <form v-if="isMain" v-show="tab === 'settings'" class="forms-sample" @submit.prevent="saveSettings">
        <h4>Google Drive</h4>
        <p class="card-description">In the Google Cloud console turn the Google Drive API on and create an OAuth client of the type <b>"TVs and Limited Input devices"</b>. Enter its client id and secret and press <b>Connect to Google</b>: no token has to be copied by hand. MikroBase sees only the files it created itself. Set the publishing status of the OAuth consent screen to <b>In production</b>, otherwise Google ends the access after 7 days. If the access ends anyway, press Connect again.</p>
        <hr />
        <div class="col-lg-6 px-0">
          <div class="form-group"><label>Client ID</label><input v-model="form.clientId" class="form-control" autocomplete="off" /></div>
          <div class="form-group"><label>Client secret</label><input v-model="form.clientSecret" type="password" class="form-control" autocomplete="new-password" :placeholder="form.clientSecretSet ? 'saved — type to replace' : ''" /></div>
          <div class="form-group">
            <BaseButton :loading="busy.connect" variant="success" @click="connect"><i class="fa fa-fw fa-google"></i> Connect to Google</BaseButton>
            <span v-if="form.refreshTokenSet && !connectInfo" class="text-success small ms-2"><i class="fa fa-fw fa-check"></i> connected</span>
          </div>
          <div v-if="connectInfo" class="alert alert-info">
            1. Open <a :href="connectInfo.verificationUrl" target="_blank" rel="noopener">{{ connectInfo.verificationUrl }}</a><br />
            2. Type this code: <strong style="font-size: 1.3em; letter-spacing: 2px;">{{ connectInfo.userCode }}</strong> and allow the access.<br />
            <span class="small"><i class="fa fa-fw fa-spinner fa-spin"></i> Waiting for Google... </span>
            <a href="#" class="small ms-2" @click.prevent="stopConnect">cancel</a>
          </div>
          <div class="form-group"><label>Refresh token <span class="text-muted small">(set by Connect; can be typed by hand)</span></label><input v-model="form.refreshToken" type="password" class="form-control" autocomplete="new-password" :placeholder="form.refreshTokenSet ? 'saved — type to replace' : ''" /></div>
          <div class="form-group"><label>Folder</label>
            <div class="input-group"><span class="input-group-text">Mikrobase /</span><input v-model="form.folder" class="form-control" maxlength="64" /></div>
          </div>
        </div>
        <h4 class="mt-4">Automatic backup and limits</h4>
        <hr />
        <div class="col-lg-6 px-0">
          <div class="form-group"><label class="me-2">Automatic full backup</label><SwitchToggle v-model="form.autoEnabled" /></div>
          <div class="form-group"><label>Back up every (hours)</label><input v-model="form.autoHours" type="number" min="1" max="8760" class="form-control" /></div>
          <div class="form-group"><label>Backups kept in the cloud (the newest ones; for everything and for each panel)</label><input v-model="form.keepBackups" type="number" min="1" max="1000" class="form-control" /></div>
          <div class="form-group"><label>Least gap between two backups (minutes)</label><input v-model="form.minIntervalMinutes" type="number" min="0" class="form-control" /></div>
          <div class="form-group"><label>Entries kept in the history</label><input v-model="form.historyKeep" type="number" min="10" class="form-control" /></div>
        </div>
        <BaseButton type="submit" :loading="busy.settings">Save</BaseButton>
      </form>

      <div v-if="isMain && tab === 'settings'" class="mt-5">
        <hr />
        <h5>Recovery key</h5>
        <p class="card-description">The Google access data is stored in the database of this server, so it is <b>not</b> in the backups: if the server is lost, a new one cannot reach Google Drive without it.
          Download the key now and keep it somewhere safe (it holds the client secret and the access token: treat it like a password). On a new server open this page and load the key: the backups appear and can be restored.</p>
        <div class="d-flex flex-wrap gap-2 mb-3">
          <BaseButton type="button" :loading="busy.kit" :disabled="!form.clientId || !form.clientSecretSet" @click="downloadKit">Download recovery key</BaseButton>
        </div>
        <div class="form-group col-lg-8 px-0">
          <label>Load a recovery key (on a new server)</label>
          <textarea v-model="kitText" rows="4" class="form-control" placeholder='{"mikrobase": "cloud-recovery", ...}'></textarea>
          <div class="d-flex flex-wrap gap-2 mt-2 align-items-center">
            <input type="file" accept=".json,application/json" @change="pickKitFile" />
            <BaseButton type="button" :loading="busy.kit" :disabled="!kitText.trim()" @click="importKit">Load</BaseButton>
          </div>
          <small class="text-muted">If Google refuses the saved access token (it expired), press Connect to Google once more: the client id and secret stay.</small>
        </div>
      </div>
    </AppTabs>
  </div></div></div>`,
}
