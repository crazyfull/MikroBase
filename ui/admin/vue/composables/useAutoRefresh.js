import { onBeforeUnmount, onMounted, ref } from '../../res/vue.esm-browser.prod.js'

/**
 * Reloads with `fn` every `seconds` (only while the tab is visible) and counts down to the next reload.
 * `refresh()` reloads now. `spinning` stays on for at least 700 ms so the click is always visible.
 */
export function useAutoRefresh(fn, seconds) {
  const left = ref(seconds)
  const spinning = ref(false)
  let timer = null

  async function refresh() {
    if (spinning.value) return
    spinning.value = true
    left.value = seconds
    const started = Date.now()
    try {
      await fn()
    } finally {
      const rest = 700 - (Date.now() - started)
      if (rest > 0) await new Promise((r) => setTimeout(r, rest))
      spinning.value = false
      left.value = seconds
    }
  }
  const onVisible = () => {
    if (!document.hidden) refresh()
  }
  onMounted(() => {
    refresh()
    timer = setInterval(() => {
      if (document.hidden || spinning.value) return
      if (--left.value <= 0) refresh()
    }, 1000)
    document.addEventListener('visibilitychange', onVisible)
  })
  onBeforeUnmount(() => {
    clearInterval(timer)
    document.removeEventListener('visibilitychange', onVisible)
  })
  return { left, spinning, refresh }
}
