import { computed, onMounted, ref } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import RefreshButton from '../components/ui/RefreshButton.js'
import { ownersApi, trafficApi } from '../api/index.js'
import { useAuthStore } from '../stores/auth.js'
import { useConfirm } from '../composables/useConfirm.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { useAutoRefresh } from '../composables/useAutoRefresh.js'
import { formatBytes } from '../utils/format.js'

// Total traffic of the users of a member, one row per period of 30 days. Everybody can look at their own rows;
// only the main owner can reset the current period or delete an old one.
export default {
  name: 'TrafficView',
  components: { PageHeader, RefreshButton },
  setup() {
    const auth = useAuthStore()
    const notify = useNotify()
    const { confirm } = useConfirm()
    const rows = ref([])
    const members = ref([])
    const memberId = ref(0) // 0 = my own traffic
    const loaded = ref(false)

    const canManage = computed(() => auth.isMainOwner)
    const date = (t) => (t ? new Date(t * 1000).toLocaleDateString() : '—')
    const memberName = computed(() => {
      const m = members.value.find((x) => x.id === memberId.value)
      return m ? m.username : 'My traffic'
    })

    async function load() {
      try {
        rows.value = memberId.value ? await trafficApi.of(memberId.value) : await trafficApi.mine()
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        loaded.value = true
      }
    }
    async function pick() { rows.value = []; loaded.value = false; await load() }
    async function reset() {
      const id = memberId.value || auth.user.id
      if (!(await confirm({ title: 'Reset traffic', message: 'Set the current period to 0 and start it now? The bytes counted so far in this period are lost.', confirmText: 'Reset', variant: 'warning' }))) return
      try { await trafficApi.reset(id); notify.success('The current period was reset.'); await load() } catch (e) { notify.error(errorMessage(e)) }
    }
    async function remove(row) {
      const id = memberId.value || auth.user.id
      if (!(await confirm({ title: 'Delete period', message: `Delete the period ${date(row.start)} – ${date(row.end)}?`, confirmText: 'Delete', variant: 'danger' }))) return
      try { await trafficApi.remove(id, row.id); notify.success('The period was deleted.'); await load() } catch (e) { notify.error(errorMessage(e)) }
    }

    onMounted(async () => {
      if (canManage.value) {
        try { members.value = await ownersApi.list() } catch { /* the select stays empty */ }
      }
    })
    const { left, spinning, refresh } = useAutoRefresh(load, 60)
    return { rows, members, memberId, loaded, canManage, date, memberName, formatBytes, pick, reset, remove, left, spinning, refresh, auth }
  },
  template: `
  <div class="row"><div class="grid-margin"><div class="card"><div class="card-body">
    <PageHeader title="Traffic">
      <RefreshButton :spinning="spinning" :left="left" @click="refresh" />
    </PageHeader>
      <p class="card-description">Download and upload of all users, in periods of 30 days. It is saved every 10 minutes and is kept when users are deleted.</p>
      <div v-if="canManage" class="form-group col-md-4 px-0">
        <label>Member</label>
        <select v-model.number="memberId" class="form-control" @change="pick">
          <option :value="0">My own users ({{ auth.user.username }})</option>
          <option v-for="m in members.filter(x => x.id !== auth.user.id)" :key="m.id" :value="m.id">{{ m.username }}<template v-if="m.name"> — {{ m.name }}</template></option>
        </select>
      </div>
      <div class="table-responsive">
        <table class="table table-hover">
          <thead><tr><th>Period</th><th>Download</th><th>Upload</th><th>Total</th><th v-if="canManage" class="text-end">Actions</th></tr></thead>
          <tbody>
            <tr v-if="!loaded"><td :colspan="canManage ? 5 : 4" class="text-center text-muted">Loading...</td></tr>
            <tr v-else-if="!rows.length"><td :colspan="canManage ? 5 : 4" class="text-center text-muted">No traffic recorded yet.</td></tr>
            <tr v-for="r in rows" :key="r.id">
              <td>{{ date(r.start) }} – {{ date(r.end) }} <span v-if="r.current" class="ms-1 text-success">(current)</span></td>
              <td>{{ formatBytes(r.download) }}</td>
              <td>{{ formatBytes(r.upload) }}</td>
              <td>{{ formatBytes(r.download + r.upload) }}</td>
              <td v-if="canManage" class="text-end">
                <button v-if="r.current" class="btn btn-sm btn-outline-warning head-btn" title="Reset to 0 and start now" @click="reset"><i class="fa fa-fw fa-undo"></i></button>
                <button v-else class="btn btn-sm btn-outline-danger head-btn" title="Delete this period" @click="remove(r)"><i class="fa fa-fw fa-trash"></i></button>
              </td>
            </tr>
          </tbody>
        </table>
      </div>
  </div></div></div>`,
}
