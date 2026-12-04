import { computed, onMounted, ref, watch } from '../../res/vue.esm-browser.prod.js'
import PageHeader from '../components/ui/PageHeader.js'
import SearchInput from '../components/ui/SearchInput.js'
import BaseButton from '../components/ui/BaseButton.js'
import DropdownMenu from '../components/ui/DropdownMenu.js'
import UserForm from '../components/users/UserForm.js'
import EditUserModal from '../components/users/EditUserModal.js'
import ProfilePickerModal from '../components/users/ProfilePickerModal.js'
import { usersApi } from '../api/index.js'
import { useCatalogStore } from '../stores/catalog.js'
import { useConfirm } from '../composables/useConfirm.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'
import { usePolling } from '../composables/usePolling.js'
import { useTableSort } from '../composables/useTableSort.js'
import { emptyUserForm, userFormPayload, validateUserForm } from '../composables/useUserForm.js'
import { formatBytes } from '../utils/format.js'
import { pickActiveProfile, profileVolumeText, remainingLabel, remainingSeconds, userFlags } from '../utils/userStatus.js'
import { useRouter } from '../router.js'

const PAGE = 50

export default {
  name: 'UsersView',
  components: { PageHeader, SearchInput, BaseButton, DropdownMenu, UserForm, EditUserModal, ProfilePickerModal },
  setup() {
    const catalog = useCatalogStore()
    const notify = useNotify()
    const router = useRouter()
    const { confirm } = useConfirm()

    // ---- list (search and paging are done by the server) ---------------------------------------
    const search = ref('')
    const items = ref([])
    const total = ref(0)
    const offset = ref(0)
    const loaded = ref(false)
    const flashId = ref(0)

    const rows = computed(() =>
      items.value.map((u) => {
        const profile = pickActiveProfile(u.profiles)
        return {
          key: u.id,
          user: u,
          profile,
          volume: profile ? profileVolumeText(profile) : '',
          flags: userFlags(u, profile),
          remaining: remainingLabel(profile),
          remainingSeconds: remainingSeconds(profile),
        }
      }),
    )
    const { sorted, toggle, icon } = useTableSort(rows, {
      name: (r) => r.user.username,
      profile: (r) => (r.profile ? r.profile.name.toLowerCase() : ''),
      remaining: (r) => r.remainingSeconds,
      download: (r) => r.user.totalDownload,
      shared: (r) => r.user.sharedUsers,
    })

    async function reload(silent = false) {
      try {
        const data = await usersApi.list({ search: search.value.trim(), limit: PAGE, offset: offset.value })
        items.value = data.items
        total.value = data.total
        loaded.value = true
      } catch (e) {
        if (!silent) notify.error('Could not load users: ' + errorMessage(e))
      }
    }
    let wait = null
    watch(search, () => {
      clearTimeout(wait)
      wait = setTimeout(() => { offset.value = 0; reload() }, 250)
    })
    const page = (delta) => {
      const next = offset.value + delta * PAGE
      if (next < 0 || next >= total.value) return
      offset.value = next
      reload()
    }
    const rangeText = computed(() => (total.value ? `${offset.value + 1} - ${Math.min(total.value, offset.value + PAGE)} of ${total.value}` : '0 users'))

    // ---- create ---------------------------------------------------------------------------------
    const showCreate = ref(false)
    const creating = ref(false)
    const form = emptyUserForm()
    const errors = ref({})

    function openCreate() {
      Object.assign(form, { enabled: true, username: '', password: '', profileId: catalog.profiles[0]?.id ?? 0, shared: 1, phone: '', email: '', telegram: '', description: '' })
      errors.value = {}
      showCreate.value = true
    }

    async function createUser() {
      errors.value = validateUserForm(form, 'create')
      if (Object.keys(errors.value).length) return
      creating.value = true
      try {
        const r = await usersApi.create(userFormPayload(form, 'create'))
        notify.success(`The user ${form.username} was created.`)
        showCreate.value = false
        search.value = ''
        offset.value = 0
        await reload()
        flashId.value = r.id
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        creating.value = false
      }
    }

    // ---- row actions ----------------------------------------------------------------------------
    const editId = ref(null)
    const renewUser = ref(null)
    const addProfileUser = ref(null)
    const busy = ref(false)

    async function deleteUser(u) {
      if (!(await confirm({ title: 'Permanently delete user', message: `Are you sure you want to delete "${u.username}" with all its profiles and sessions?`, confirmText: 'Delete', variant: 'danger' }))) return
      try {
        await usersApi.remove(u.id)
        notify.success(`User "${u.username}" has been permanently deleted.`)
        await reload()
      } catch (e) {
        notify.error(errorMessage(e))
      }
    }

    async function renew(profileId) {
      busy.value = true
      try {
        await usersApi.renew(renewUser.value.id, profileId)
        notify.success(`The subscription for user "${renewUser.value.username}" has been renewed.`)
        renewUser.value = null
        await reload()
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        busy.value = false
      }
    }

    async function addProfile(profileId) {
      busy.value = true
      try {
        await usersApi.addProfile(addProfileUser.value.id, profileId)
        notify.success(`Profile added to ${addProfileUser.value.username}.`)
        addProfileUser.value = null
        await reload()
      } catch (e) {
        notify.error(errorMessage(e))
      } finally {
        busy.value = false
      }
    }

    async function removeProfile(u, p) {
      try {
        await usersApi.removeProfile(u.id, p.id)
        notify.success(`${p.name} profile deleted from ${u.username}.`)
        await reload()
      } catch (e) {
        notify.error(errorMessage(e))
      }
    }

    onMounted(async () => {
      await Promise.allSettled([reload(), catalog.loadProfiles(true).catch((e) => notify.error('Could not load profiles: ' + errorMessage(e)))])
    })
    usePolling(() => !showCreate.value && reload(true), 60_000)
    watch(flashId, (n) => n && setTimeout(() => (flashId.value = 0), 2000))

    return { catalog, router, formatBytes, search, items, total, offset, loaded, flashId, rows, sorted, toggle, icon, reload, page, rangeText, showCreate, creating, form, errors, openCreate, createUser, editId, renewUser, addProfileUser, busy, deleteUser, renew, addProfile, removeProfile }
  },
  template: `
  <div class="row"><div class="grid-margin"><div class="card">
    <div v-if="showCreate" class="card-body">
      <PageHeader title="New User" />
      <form class="forms-sample mb-4" novalidate @submit.prevent="createUser">
        <div class="col-lg-6 px-0"><UserForm :form="form" :errors="errors" mode="create" /></div>
        <BaseButton type="submit" :loading="creating" class="me-2 btn-fw">Create</BaseButton>
        <BaseButton variant="dark" @click="showCreate = false">Cancel</BaseButton>
      </form>
    </div>

    <div v-show="!showCreate" class="card-body">
      <PageHeader title="Users">
        <button class="btn btn-dark btn-sm fs-6" @click="openCreate">+ Create User</button>
      </PageHeader>
      <SearchInput v-model="search" :count="total" />
      <div class="table-responsive">
        <table class="table table-hover table-sm">
          <thead>
            <tr>
              <th width="2%"></th>
              <th class="sortable" @click="toggle('name')">Users<i class="fa" :class="icon('name')"></i></th>
              <th class="sortable" @click="toggle('profile')">Profile<i class="fa" :class="icon('profile')"></i></th>
              <th class="sortable" @click="toggle('remaining')">Remaining time<i class="fa" :class="icon('remaining')"></i></th>
              <th class="sortable" @click="toggle('download')">Total download<i class="fa" :class="icon('download')"></i></th>
              <th class="sortable" width="2%" @click="toggle('shared')">Shared<i class="fa" :class="icon('shared')"></i></th>
            </tr>
          </thead>
          <tbody>
            <tr v-for="r in sorted" :key="r.key" :class="{ 'row-new': flashId === r.key }">
              <td class="text-center">
                <DropdownMenu menu-class="navbar-dropdown">
                  <template #trigger="{ toggle: open }"><a class="fa fa-lg fa-bars cursor-pointer" @click.prevent="open"></a></template>
                  <h6 class="p-2 mb-1 header text-center">{{ r.user.username }}</h6>
                  <div class="dropdown-divider"></div>
                  <li>
                    <a class="dropdown-item dropdown-item-list preview-item lh-base" @click="router.push('user', { id: r.user.id })"><i class="fa fa-sm fa-info-circle"></i><div class="mx-2">Details</div></a>
                    <div class="dropdown-divider"></div>
                    <a class="dropdown-item dropdown-item-list preview-item lh-base" @click="editId = r.user.id"><i class="fa fa-sm fa-edit"></i><div class="mx-2">Edit</div></a>
                    <div class="dropdown-divider"></div>
                    <a class="dropdown-item dropdown-item-list preview-item lh-base" @click="renewUser = r.user"><i class="fa fa-sm fa-spin fa-refresh"></i><div class="mx-2">Renewal</div></a>
                    <div class="dropdown-divider"></div>
                    <a class="dropdown-item dropdown-item-list preview-item lh-base" @click="addProfileUser = r.user"><i class="fa fa-sm fa-plus"></i><div class="mx-2">Add Profile</div></a>
                    <div class="dropdown-divider"></div>
                    <a class="dropdown-item dropdown-item-list preview-item lh-base" @click="deleteUser(r.user)"><i class="fa fa-sm fa-trash text-danger"></i><div class="mx-2">Delete</div></a>
                  </li>
                </DropdownMenu>
              </td>
              <td class="name ps-2">
                <DropdownMenu v-if="r.user.profiles.length" wrapper-class="dropdown">
                  <template #trigger="{ toggle: open }">
                    <label class="dropdown-toggle cursor-pointer" :class="{ online: r.flags.online, expired: r.flags.expired, 'fst-italic disabled': r.flags.disabled }" @click.prevent="open">{{ r.user.username }}</label>
                  </template>
                  <h6 class="p-2 mb-2 header text-center">Profiles</h6>
                  <template v-for="(p, i) in r.user.profiles" :key="p.id">
                    <div v-if="i" class="dropdown-divider"></div>
                    <li>
                      <div class="dropdown-item preview-item dropdown-item-list">
                        <a class="fa fa-lg fa-trash" title="Remove profile" @click.stop="removeProfile(r.user, p)"></a>
                        <div class="mx-3"><span class="main-text">{{ p.name }}</span><p class="text-muted mb-0">{{ p.status }}</p></div>
                      </div>
                    </li>
                  </template>
                </DropdownMenu>
                <label v-else :class="{ online: r.flags.online, 'fst-italic disabled': r.flags.disabled }">{{ r.user.username }}</label>
              </td>
              <td>
                <template v-if="r.profile"><span>{{ r.profile.name }}</span><small class="d-block text-muted">{{ r.volume }}</small></template>
                <span v-else class="text-muted">—</span>
              </td>
              <td class="duration">{{ r.remaining }}</td>
              <td class="bandwidth">{{ formatBytes(r.user.totalDownload) }}</td>
              <td class="limituser">{{ r.user.sharedUsers }} User</td>
            </tr>
            <tr v-if="loaded && !sorted.length"><td colspan="6" class="text-center text-muted py-4">No users.</td></tr>
          </tbody>
        </table>
      </div>
      <div class="d-flex justify-content-between align-items-center">
        <span class="text-muted">{{ rangeText }}</span>
        <div class="d-flex gap-2">
          <button class="btn btn-dark btn-sm" :disabled="offset === 0" @click="page(-1)">Prev</button>
          <button class="btn btn-dark btn-sm" :disabled="offset + 50 >= total" @click="page(1)">Next</button>
        </div>
      </div>
    </div>
  </div></div></div>

  <EditUserModal v-if="editId" :user-id="editId" @saved="reload()" @close="editId = null" />
  <ProfilePickerModal v-if="renewUser" :title="'Renewal · ' + renewUser.username" :message="'All profiles of &quot;' + renewUser.username + '&quot; will be deleted and the chosen profile is given as the new one. Are you sure?'" confirm-text="Renew" confirm-variant="warning" :busy="busy" @confirm="renew" @close="renewUser = null" />
  <ProfilePickerModal v-if="addProfileUser" :title="addProfileUser.username + ' · Add new profile'" confirm-text="Add" :busy="busy" @confirm="addProfile" @close="addProfileUser = null" />
  `,
}
