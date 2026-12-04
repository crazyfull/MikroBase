/** Bytes -> "12.3 GB" (decimal units, like most ISPs bill). */
export function formatBytes(value) {
  let bytes = Number(value)
  if (!Number.isFinite(bytes) || bytes <= 0) return '0 Bytes'
  const units = ['Bytes', 'KB', 'MB', 'GB', 'TB', 'PB']
  let i = 0
  while (bytes >= 1000 && i < units.length - 1) {
    bytes /= 1000
    i++
  }
  if (i <= 2) return `${Math.floor(bytes)} ${units[i]}`
  return `${bytes.toFixed(i === 3 ? 1 : 2)} ${units[i]}`
}

const UNITS = [
  ['year', 365 * 86400],
  ['month', 30 * 86400],
  ['day', 86400],
  ['hour', 3600],
  ['minute', 60],
  ['second', 1],
]

const LABELS = {
  en: {
    year: ['year', 'years'],
    month: ['month', 'months'],
    day: ['day', 'days'],
    hour: ['hour', 'hours'],
    minute: ['minute', 'minutes'],
    second: ['sec', 'sec'],
  },
  fa: {
    year: ['سال', 'سال'],
    month: ['ماه', 'ماه'],
    day: ['روز', 'روز'],
    hour: ['ساعت', 'ساعت'],
    minute: ['دقیقه', 'دقیقه'],
    second: ['ثانیه', 'ثانیه'],
  },
}

/**
 * Seconds -> "2 months 5 days" (the first `parts` non-zero units). Negative input gets a "-" prefix.
 * Years are only used when `years: true` (uptimes); user expiry is shown in months like before.
 */
export function formatDuration(totalSeconds, { parts = 2, locale = 'en', years = false } = {}) {
  const labels = LABELS[locale] ?? LABELS.en
  const sign = totalSeconds < 0 ? '-' : ''
  let rest = Math.floor(Math.abs(Number(totalSeconds) || 0))
  const out = []

  for (const [unit, size] of UNITS) {
    if (unit === 'year' && !years) continue
    const n = Math.floor(rest / size)
    rest -= n * size
    if (n > 0 && out.length < parts) {
      out.push(`${n} ${labels[unit][n === 1 ? 0 : 1]}`)
    }
  }
  if (out.length === 0) out.push(`0 ${labels.second[1]}`)
  return sign + out.join(locale === 'fa' ? ' و ' : ' ')
}

/** MikroTik uptime "1w6d18h3s" -> seconds. */
export function parseMikrotikUptime(text) {
  const m = /(?:(\d+)w)?(?:(\d+)d)?(?:(\d+)h)?(?:(\d+)m)?(?:(\d+)s)?/.exec(String(text ?? '')) ?? []
  const [, w, d, h, min, s] = m.map((x) => parseInt(x, 10) || 0)
  return w * 604800 + d * 86400 + h * 3600 + min * 60 + s
}

export function formatMikrotikUptime(text, options = {}) {
  return formatDuration(parseMikrotikUptime(text), { parts: 3, years: true, ...options })
}

/** Persian/Arabic-Indic digits -> ASCII digits. */
export function toLatinDigits(text) {
  return String(text ?? '').replace(/[۰-۹٠-٩]/g, (ch) => {
    const code = ch.charCodeAt(0)
    return String(code >= 0x06f0 ? code - 0x06f0 : code - 0x0660)
  })
}

/** Bytes -> value + unit for the profile form: 5000000000 -> { value: 5, unit: 'GB' } (0 stays 0 MB). */
export function splitBytes(bytes) {
  const n = Number(bytes) || 0
  if (n <= 0) return { value: 0, unit: 'GB' }
  if (n % 1e9 === 0) return { value: n / 1e9, unit: 'GB' }
  return { value: +(n / 1e6).toFixed(3), unit: 'MB' }
}
export const joinBytes = (value, unit) => Math.round((Number(value) || 0) * (unit === 'GB' ? 1e9 : 1e6))

/** "Both"/download/upload counter, short: "3.2 / 10 GB" (left / limit) or "∞" */
export function volumeShort(remaining, limit) {
  if (!limit || remaining < 0) return '∞'
  return `${formatBytes(Math.max(0, remaining))} / ${formatBytes(limit)}`
}
