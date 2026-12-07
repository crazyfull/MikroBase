import { createApp } from '../res/vue.esm-browser.prod.js'
import { startRouter } from './router.js'
import AdminLayout from './layouts/AdminLayout.js'
import LoginView from './views/LoginView.js'
import ConfirmHost from './components/ui/ConfirmHost.js'
import ToastHost from './components/ui/ToastHost.js'
import { useAuthStore } from './stores/auth.js'
import { hideLoadingScreen } from './utils/loading.js'

const auth = useAuthStore()

const App = {
  components: { AdminLayout, LoginView, ConfirmHost, ToastHost },
  setup: () => ({ auth }),
  template: '<LoginView v-if="!auth.user" /><AdminLayout v-else /><ConfirmHost /><ToastHost />',
}

;(async function () {
  await auth.load() // who is signed in? (GET api/me)
  await startRouter()
  createApp(App).mount('#app')
  hideLoadingScreen()
  if (window.mikrobaseBootOk) window.mikrobaseBootOk()
})().catch(function (error) {
  console.error('MikroBase failed to start:', error)
  if (window.mikrobaseBootFailed) window.mikrobaseBootFailed(error)
})
