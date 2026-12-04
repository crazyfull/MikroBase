import { onMounted, reactive, ref } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import AppModal from '../components/ui/AppModal.js'
import BaseButton from '../components/ui/BaseButton.js'
import SwitchToggle from '../components/ui/SwitchToggle.js'
import { routersApi } from '../api/index.js'
import { useCatalogStore } from '../stores/catalog.js'
import { useConfirm } from '../composables/useConfirm.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { usePolling } from '../composables/usePolling.js'

const emptyForm = () => ({ name: '', address: '', secret: '', coaPort: 3799, coaSecret: '', enable: true })

export default {
  name: 'RoutersView',
  components: { PageHeader, AppModal, BaseButton, SwitchToggle },
  setup() {
    const catalog = useCatalogStore()
    const notify = useNotify()
    const { confirm } = useConfirm()
    const modalOpen = ref(false)
    const editingId = ref(null)
    const saving = ref(false)
    const form = reactive(emptyForm())
    const loaded = ref(false)

    async function load() {
      try {
        await catalog.loadRouters()
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        loaded.value = true
      }
    }
    const openCreate = () => { Object.assign(form, emptyForm()); editingId.value = null; modalOpen.value = true }
    const openEdit = (r) => {
      Object.assign(form, { name: r.name, address: r.address, secret: r.secret, coaPort: r.coaPort, coaSecret: r.coaSecret, enable: r.enable })
      editingId.value = r.id
      modalOpen.value = true
    }

    async function save() {
      if (!form.name.trim() || !form.address.trim() || !form.secret) return notify.error('Name, address and secret are required.')
      saving.value = true
      try {
        const body = { name: form.name.trim(), address: form.address.trim(), secret: form.secret, coaPort: Number(form.coaPort), coaSecret: form.coaSecret, enable: form.enable }
        const r = editingId.value ? await routersApi.update(editingId.value, body) : await routersApi.create(body)
        if (r && r.warning) notify.warning(r.warning)
        else notify.success(`The router ${body.name} was saved.`)
        modalOpen.value = false
        await load()
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        saving.value = false
      }
    }

    async function remove(r) {
      if (!(await confirm({ title: 'Permanently delete router', message: `Are you sure you want to delete "${r.name}"?`, confirmText: 'Delete', variant: 'danger' }))) return
      try { await routersApi.remove(r.id); notify.success(`The router ${r.name} was deleted.`); await load() } catch (e) { notify.error(errorMessage(e)) }
    }
    async function reset(r) {
      const all = r === 'all'
      if (!(await confirm({ title: 'Reset statistics', message: all ? 'Reset the counters of all routers?' : `Reset the counters of "${r.name}"?`, confirmText: 'Reset', variant: 'warning' }))) return
      try { await routersApi.resetStats(all ? 'all' : r.id); notify.success('The statistics were reset.'); await load() } catch (e) { notify.error(errorMessage(e)) }
    }

    const n = (v) => Number(v || 0).toLocaleString()
    const since = (t) => (t ? new Date(t * 1000).toLocaleString() : 'start')
    onMounted(load)
    usePolling(load, 15_000)

    return { catalog, modalOpen, editingId, saving, form, loaded, openCreate, openEdit, save, remove, reset, n, since }
  },
  template: `
  <div class="row"><div class="grid-margin"><div class="card"><div class="card-body">
    <PageHeader title="Routers">
      <button class="btn btn-outline-warning btn-sm" :disabled="!catalog.routers.length" @click="reset('all')"><i class="fa fa-refresh me-1"></i>Reset all statistics</button>
      <button class="btn btn-dark btn-sm fs-6" @click="openCreate">+ Add Router</button>
    </PageHeader>
    <div class="table-responsive">
      <table class="table table-hover">
        <thead><tr><th>Name</th><th>Address</th><th>CoA port</th><th>State</th>
          <th title="Access-Request packets">Auth requests</th><th title="Access-Accept answers">Accepted</th><th title="Access-Reject answers">Rejected</th><th title="Accounting-Request packets">Accounting requests</th><th title="Packets that could not be understood or verified">Broken requests</th>
          <th width="2%"></th><th width="2%"></th><th width="2%"></th></tr></thead>
        <tbody>
          <tr v-for="r in catalog.routers" :key="r.id">
            <td>{{ r.name }}</td>
            <td>{{ r.address === '0.0.0.0' ? '0.0.0.0 (any)' : r.address }}</td>
            <td>{{ r.coaPort }}</td>
            <td><span class="badge" :class="r.enable ? 'badge-success' : 'badge-secondary'">{{ r.enable ? 'enabled' : 'disabled' }}</span></td>
            <td>{{ n(r.stats.authRequests) }}</td><td>{{ n(r.stats.authAccepts) }}</td><td>{{ n(r.stats.authRejects) }}</td>
            <td>{{ n(r.stats.acctRequests) }}</td><td>{{ n(r.stats.badRequests) }}</td>
            <td class="text-center"><a class="fa fa-lg fa-refresh cursor-pointer" :title="'Reset statistics (since ' + since(r.stats.resetAt) + ')'" @click="reset(r)"></a></td>
            <td class="text-center"><a class="fa fa-lg fa-trash cursor-pointer" title="Delete" @click="remove(r)"></a></td>
            <td class="text-center"><a class="fa fa-lg fa-edit cursor-pointer" title="Edit" @click="openEdit(r)"></a></td>
          </tr>
          <tr v-if="loaded && !catalog.routers.length"><td colspan="12" class="text-center text-muted py-4">No routers yet.</td></tr>
        </tbody>
      </table>
    </div>
    <p class="text-muted small mt-3">On the MikroTik: /radius add service=ppp,hotspot address=&lt;this server&gt; secret=&lt;secret&gt; ; /radius incoming set accept=yes port=&lt;CoA port&gt;</p>
  </div></div></div></div>

  <AppModal v-model="modalOpen" :title="editingId ? 'Edit router' : 'Add a new router'" static-backdrop>
    <form @submit.prevent="save">
      <div class="form-group"><label>Enable</label> <SwitchToggle v-model="form.enable" /></div>
      <div class="form-group"><label>Name</label><input v-model="form.name" class="form-control" maxlength="64" /></div>
      <div class="form-group"><label>Address (IPv4)</label><input v-model="form.address" class="form-control" placeholder="192.168.88.1" /><small class="text-muted">0.0.0.0 = any address that has no router of its own (use a strong secret)</small></div>
      <div class="form-group"><label>RADIUS secret</label><input v-model="form.secret" class="form-control" autocomplete="off" /></div>
      <div class="row">
        <div class="col-md-5 form-group"><label>CoA / Disconnect port</label><input v-model.number="form.coaPort" type="number" min="1" max="65535" class="form-control" /></div>
        <div class="col-md-7 form-group"><label>CoA secret</label><input v-model="form.coaSecret" class="form-control" placeholder="empty = same as RADIUS secret" autocomplete="off" /></div>
      </div>
      <button type="submit" hidden></button>
    </form>
    <template #footer="{ close }">
      <BaseButton variant="secondary" @click="close">Cancel</BaseButton>
      <BaseButton :loading="saving" @click="save">{{ editingId ? 'Save' : 'Create' }}</BaseButton>
    </template>
  </AppModal>
  `,
}
