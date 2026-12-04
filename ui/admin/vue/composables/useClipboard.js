import { notify } from './useNotify.js'

export function useClipboard() {
  async function copy(text) {
    try {
      await navigator.clipboard.writeText(text)
    } catch {
      // Fallback for insecure contexts / old browsers
      const ta = document.createElement('textarea')
      ta.value = text
      ta.style.position = 'fixed'
      ta.style.opacity = '0'
      document.body.appendChild(ta)
      ta.select()
      const ok = document.execCommand('copy')
      document.body.removeChild(ta)
      if (!ok) {
        notify.error('Copy failed.')
        return false
      }
    }
    notify.success('Copied.')
    return true
  }
  return { copy }
}
