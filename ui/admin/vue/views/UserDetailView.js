import { computed, onMounted, ref } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import EditUserModal from '../components/users/EditUserModal.js'
import ProfilePickerModal from '../components/users/ProfilePickerModal.js'
import { usersApi, sessionsApi } from '../api/index.js'
import { route, useRouter } from '../router.js'
import { useCatalogStore } from '../stores/catalog.js'
import { useConfirm } from '../composables/useConfirm.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { usePolling } from '../composables/usePolling.js'
import { formatBytes, formatDuration } from '../utils/format.js'
import { profileVolumeText, remainingLabel, sortProfiles } from '../utils/userStatus.js'

export default {
  name: 'UserDetailView',
  components: { PageHeader, EditUserModal, ProfilePickerModal },
  setup() {
    const id = Number(route.params.id)
    const notify = useNotify()
    const router = useRouter()
    const catalog = useCatalogStore()
    const { confirm } = useConfirm()
    const user = ref(null)
    const sessions = ref([])
    const editing = ref(false)
    const renewing = ref(false)
    const adding = ref(false)
    const busy = ref(false)
    const now = ref(Math.floor(Date.now() / 1000))

    async function load() {
      try {
        const [u, s] = await Promise.all([usersApi.get(id), usersApi.sessions(id, 100)])
        user.value = u
        sessions.value = Array.isArray(s) ? s : s.items ?? []
        now.value = Math.floor(Date.now() / 1000)
      } catch (e) {
        notify.error(errorMessage(e))
        if (e.status === 404) router.push('users')
      }
    }

    const info = computed(() => {
      const u = user.value
      if (!u) return []
      return [
        ['Password', u.password],
        ['Shared users', u.sharedUsers],
        ['State', u.enable ? 'enabled' : 'disabled'],
        ['Phone number', u.phone || '—'],
        ['Email', u.email || '—'],
        ['Telegram ID', u.telegram ? '@' + u.telegram.replace(/^@/, '') : '—'],
        ['Total download', formatBytes(u.totalDownload)],
        ['Total upload', formatBytes(u.totalUpload)],
        ['Total uptime', formatDuration(u.totalUptime, { parts: 3, years: true })],
        ['Created', new Date(u.createdAt * 1000).toLocaleString()],
      ]
    })
    const tone = (s) => (s === 'active' ? 'success' : s === 'waiting' ? 'warning' : 'danger')
    const date = (t) => (t ? new Date(t * 1000).toLocaleString() : '—')
    const duration = (s) => formatDuration((s.active ? now.value : s.endedAt || s.lastUpdate) - s.startedAt, { parts: 2 })

    async function removeProfile(p) {
      if (!(await confirm({ title: 'Remove profile', message: `Remove "${p.name}" from this user?`, confirmText: 'Remove', variant: 'danger' }))) return
      try { await usersApi.removeProfile(id, p.id); await load() } catch (e) { notify.error(errorMessage(e)) }
    }
    async function addProfile(profileId) {
      busy.value = true
      try { await usersApi.addProfile(id, profileId); notify.success('Profile added.'); adding.value = false; await load() } catch (e) { notify.error(errorMessage(e)) } finally { busy.value = false }
    }
    async function renew(profileId) {
      busy.value = true
      try { await usersApi.renew(id, profileId); notify.success('The subscription was renewed.'); renewing.value = false; await load() } catch (e) { notify.error(errorMessage(e)) } finally { busy.value = false }
    }
    async function disconnect() {
      try { await usersApi.disconnect(id); notify.success('Disconnect sent.') } catch (e) { notify.error(errorMessage(e)) }
    }
    async function disconnectSession(s) {
      try { await sessionsApi.disconnect(s.id); notify.success('Disconnect sent.'); setTimeout(load, 1500) } catch (e) { notify.error(errorMessage(e)) }
    }
    async function remove() {
      if (!(await confirm({ title: 'Permanently delete user', message: `Are you sure you want to delete "${user.value.username}"?`, confirmText: 'Delete', variant: 'danger' }))) return
      try { await usersApi.remove(id); router.push('users') } catch (e) { notify.error(errorMessage(e)) }
    }

    onMounted(async () => { await catalog.loadProfiles(true).catch(() => {}); await catalog.loadRouters().catch(() => {}); await load() })
    usePolling(load, 20_000)

    return { catalog, user, sessions, editing, renewing, adding, busy, info, tone, date, duration, formatBytes, profileVolumeText, remainingLabel, sortProfiles, load, removeProfile, addProfile, renew, disconnect, disconnectSession, remove }
  },
  template: `
  <div class="row" v-if="user"><div class="grid-margin">
    <div class="card mb-3"><div class="card-body">
      <PageHeader :title="'User · ' + user.username">
        <a class="btn btn-outline-dark btn-sm head-btn" href="#/users" title="Back"><i class="fa fa-fw fa-arrow-left"></i><span class="d-none d-md-inline">Back</span></a>
        <button class="btn btn-outline-secondary btn-sm head-btn" title="Edit" @click="editing = true"><i class="fa fa-fw fa-pencil"></i><span class="d-none d-md-inline">Edit</span></button>
        <button class="btn btn-outline-warning btn-sm head-btn" title="Renewal" @click="renewing = true"><i class="fa fa-fw fa-refresh"></i><span class="d-none d-md-inline">Renewal</span></button>
        <button class="btn btn-outline-warning btn-sm head-btn" title="Disconnect" @click="disconnect"><i class="fa fa-fw fa-plug"></i><span class="d-none d-md-inline">Disconnect</span></button>
        <button class="btn btn-outline-danger btn-sm head-btn" title="Delete" @click="remove"><i class="fa fa-fw fa-trash"></i><span class="d-none d-md-inline">Delete</span></button>
      </PageHeader>
      <div class="row">
        <div v-for="p in info" :key="p[0]" class="col-6 col-md-4 col-lg-3 mb-3">
          <div class="text-muted small">{{ p[0] }}</div>
          <div class="text-break" :dir="p[0] === 'Description' ? 'auto' : null">{{ p[1] }}</div>
        </div>
        <div class="col-12 mb-2" v-if="user.description"><div class="text-muted small">Description</div><div dir="auto" style="white-space: pre-line">{{ user.description }}</div></div>
      </div>
    </div></div>

    <div class="card mb-3"><div class="card-body">
      <PageHeader title="Profiles"><button class="btn btn-dark btn-sm" @click="adding = true"><i class="fa fa-fw fa-plus"></i>Add Profile</button></PageHeader>
      <div class="table-responsive"><table class="table table-sm">
        <thead><tr><th>State</th><th>Profile</th><th>Time left</th><th>Volume (used / limit)</th><th>Speed</th><th width="2%"></th></tr></thead>
        <tbody>
          <tr v-for="p in sortProfiles(user.profiles)" :key="p.id">
            <td><span class="badge" :class="'badge-' + tone(p.status)">{{ p.status }}</span></td>
            <td>{{ p.name }}</td>
            <td>{{ remainingLabel(p) }}<small v-if="p.expiresAt && p.status === 'active'" class="d-block text-muted">{{ date(p.expiresAt) }}</small><small v-else-if="p.status === 'expired' && p.endedAt" class="d-block text-muted">expired {{ date(p.endedAt) }}</small></td>
            <td>{{ profileVolumeText(p) }}</td>
            <td><small>↑ {{ p.rateUpload || '∞' }} · ↓ {{ p.rateDownload || '∞' }}</small></td>
            <td class="text-center"><a class="fa fa-lg fa-trash cursor-pointer" title="Remove" @click="removeProfile(p)"></a></td>
          </tr>
          <tr v-if="!user.profiles.length"><td colspan="6" class="text-center text-muted py-3">No profile.</td></tr>
        </tbody>
      </table></div>
    </div></div>

    <div class="card"><div class="card-body">
      <PageHeader title="Sessions" />
      <div class="table-responsive"><table class="table table-hover table-sm">
        <thead><tr><th width="2%"></th><th>Router</th><th>IP</th><th>MAC</th><th>Started</th><th>Duration</th><th>Download</th><th>Upload</th><th>State</th></tr></thead>
        <tbody>
          <tr v-for="s in sessions" :key="s.id">
            <td class="text-center"><a v-if="s.active" class="fa fa-lg fa-close cursor-pointer" title="Disconnect" @click="disconnectSession(s)"></a></td>
            <td>{{ catalog.routerName(s.routerId) }}</td><td>{{ s.framedIp }}</td><td>{{ s.callingStationId }}</td>
            <td>{{ date(s.startedAt) }}</td><td>{{ duration(s) }}</td>
            <td>{{ formatBytes(s.downloadBytes) }}</td><td>{{ formatBytes(s.uploadBytes) }}</td>
            <td><span v-if="s.active" class="badge badge-success">online</span><span v-else class="text-muted">{{ s.terminateCause || 'ended' }}</span></td>
          </tr>
          <tr v-if="!sessions.length"><td colspan="9" class="text-center text-muted py-3">No sessions yet.</td></tr>
        </tbody>
      </table></div>
    </div></div>
  </div></div>
  <div v-else class="text-center text-muted py-5">Loading...</div>

  <EditUserModal v-if="editing" :user-id="user.id" @saved="load" @close="editing = false" />
  <ProfilePickerModal v-if="renewing" :title="'Renewal · ' + user.username" message="All profiles of this user will be deleted and the chosen profile is given as the new one. Are you sure?" confirm-text="Renew" confirm-variant="warning" :busy="busy" @confirm="renew" @close="renewing = false" />
  <ProfilePickerModal v-if="adding" :title="user.username + ' · Add new profile'" confirm-text="Add" :busy="busy" @confirm="addProfile" @close="adding = false" />
  `,
}
