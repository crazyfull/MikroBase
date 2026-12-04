import { onBeforeUnmount, onMounted } from '../../res/vue.esm-browser.prod.js'

/** Calls `fn` every `intervalMs` while the tab is visible, and once when it becomes visible again. */
export function usePolling(fn, intervalMs) {
  let timer = null
  const onVisible = () => {
    if (!document.hidden) fn()
  }
  onMounted(() => {
    timer = setInterval(() => {
      if (!document.hidden) fn()
    }, intervalMs)
    document.addEventListener('visibilitychange', onVisible)
  })
  onBeforeUnmount(() => {
    clearInterval(timer)
    document.removeEventListener('visibilitychange', onVisible)
  })
}
