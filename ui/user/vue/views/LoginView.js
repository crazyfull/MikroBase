import { onBeforeUnmount, onMounted, reactive, ref } from '../../res/vue.esm-browser.prod.js'
import BaseButton from '../components/ui/BaseButton.js'
import { useAuthStore } from '../stores/auth.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'

export default {
  name: 'LoginView',
  components: { BaseButton },
  setup() {
    const notify = useNotify()
    const auth = useAuthStore()
    const form = reactive({ username: '', password: '', seller: '' })
    const loading = ref(false)
    const needSeller = ref(false)

    onMounted(() => { for (let i = 0; i < 2; i++) { const d = document.createElement('div'); d.className = 'firefly'; d.dataset.login = '1'; document.body.appendChild(d) } })
    onBeforeUnmount(() => document.querySelectorAll('[data-login]').forEach((d) => d.remove()))

    async function submit() {
      // the user name is always compared trimmed and in lower case
      const username = form.username.trim().toLowerCase()
      if (!username || !form.password) return notify.error('Enter your username and password.')
      loading.value = true
      try {
        await auth.login(username, form.password, needSeller.value ? form.seller.trim() : '')
        if (!location.hash || location.hash === '#/') location.hash = '#/dashboard'
      } catch (e) {
        if (e.status === 409 && !needSeller.value) {
          needSeller.value = true // the same user name exists at more than one seller
          notify.warning(errorMessage(e))
        } else notify.error(errorMessage(e))
      } finally {
        loading.value = false
      }
    }
    return { form, loading, needSeller, submit }
  },
  template: `
    <div class="container-fluid page-body-wrapper">
      <div class="container-login">
        <div class="card-center">
          <div class="card-login" id="loginForm" style="max-width: 380px">
            <form @submit.prevent="submit">
              <div class="card-header page-header btn-group-vertical">
                <h4 class="page-title mb-1">My account</h4>
              </div>
              <div class="card-body">
                <div class="form-group mb-4">
                  <div class="input-group">
                    <div class="input-group-prepend"><span class="input-group-text fa fa-user"></span></div>
                    <input v-model="form.username" type="text" class="form-control" name="user" placeholder="username" autocomplete="username" autocapitalize="off" />
                  </div>
                </div>
                <div class="form-group mb-4">
                  <div class="input-group">
                    <div class="input-group-prepend"><span class="input-group-text fa fa-lock"></span></div>
                    <input v-model="form.password" type="password" class="form-control" name="pass" placeholder="password" autocomplete="current-password" />
                  </div>
                </div>
                <div v-if="needSeller" class="form-group">
                  <div class="input-group">
                    <div class="input-group-prepend"><span class="input-group-text fa fa-shopping-cart"></span></div>
                    <input v-model="form.seller" type="text" class="form-control" name="seller" placeholder="seller (who sold you the account)" autocomplete="off" />
                  </div>
                </div>
              </div>
              <div class="card-footer card" style="border: 0px">
                <BaseButton type="submit" variant="outline-warning" :loading="loading" class="btn-lg">Log in</BaseButton>
              </div>
            </form>
          </div>
        </div>
      </div>
    </div>
  `,
}
