// Generated from the Vue SFC layout: one component per file, no build step needed.
import { onBeforeUnmount, onMounted, reactive, ref } from '../../res/vue.esm-browser.prod.js'
import BaseButton from '../components/ui/BaseButton.js'
import { useAuthStore } from '../stores/auth.js'
import { useNotify, errorMessage } from '../composables/useNotify.js'

export default {
  name: 'LoginView',
  components: { BaseButton },
  props: {},
  setup(props, { emit }) {
  const notify = useNotify()
  const auth = useAuthStore()
  // decorative fireflies behind the login card
  onMounted(() => { for (let i = 0; i < 2; i++) { const d = document.createElement('div'); d.className = 'firefly'; d.dataset.login = '1'; document.body.appendChild(d) } })
  onBeforeUnmount(() => document.querySelectorAll('[data-login]').forEach((d) => d.remove()))

  const form = reactive({ username: '', password: '', remember: false })
  const loading = ref(false)

  async function submit() {
    if (!form.username.trim() || !form.password) {
      notify.error('Enter your username and password.')
      return
    }
    loading.value = true
    try {
      await auth.login(form.username.trim(), form.password)
      if (!location.hash || location.hash === '#/') location.hash = '#/dashboard'
    } catch (e) {
      notify.error(errorMessage(e))
    } finally {
      loading.value = false
    }
  }

    return { useNotify, errorMessage, notify, form, loading, submit }
  },
  template: `
    <div class="container-fluid page-body-wrapper">
      <div class="container-login">
        <div class="card-center">
          <div class="card-login" id="loginForm" style="max-width: 380px">
            <form @submit.prevent="submit">
              <div class="card-header page-header btn-group-vertical">
                <h4 class="page-title mb-1">MikroBase</h4>
              </div>
              <div class="card-body">
                <div class="form-group mb-4">
                  <div class="input-group">
                    <div class="input-group-prepend"><span class="input-group-text fa fa-user"></span></div>
                    <input v-model="form.username" type="text" class="form-control" name="user" placeholder="username" autocomplete="username" />
                  </div>
                </div>
                <div class="form-group">
                  <div class="input-group">
                    <div class="input-group-prepend"><span class="input-group-text fa fa-lock"></span></div>
                    <input v-model="form.password" type="password" class="form-control" name="pass" placeholder="password" autocomplete="current-password" />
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
