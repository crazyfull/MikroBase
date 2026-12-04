import { formatDuration, formatBytes } from './format.js'

/** The profile that matters for the list: the active one, otherwise the first waiting one, otherwise the newest. */
export function pickActiveProfile(profiles = []) {
  return (
    profiles.find((p) => p.status === 'active') ??
    [...profiles].reverse().find((p) => p.status === 'waiting') ??
    profiles[0] ??
    null
  )
}

/** Flags used to colour the user name in the table. */
export function userFlags(user, profile) {
  return {
    online: (user.online ?? 0) > 0,
    expired: !!profile && profile.status === 'expired',
    disabled: !user.enable,
  }
}

/** Text shown in the "Remaining time" column. */
export function remainingLabel(profile) {
  if (!profile) return '—'
  if (profile.status === 'waiting') return 'unused'
  if (profile.status === 'expired') return 'expired'
  if (!profile.expiresAt) return 'unlimited'
  return formatDuration(profile.remainingSeconds, { parts: 2 })
}

export function remainingSeconds(profile) {
  if (!profile) return -Number.MAX_SAFE_INTEGER
  if (profile.status === 'waiting') return Number.MAX_SAFE_INTEGER - 1
  if (profile.status === 'expired') return -1
  if (!profile.expiresAt) return Number.MAX_SAFE_INTEGER
  return profile.remainingSeconds
}

/** The volume of a profile in one short text, e.g. "↓ 3 GB / 10 GB · ↑ ∞ · Σ 20 GB". */
export function profileVolumeText(p) {
  const left = (remaining, limit) => (!limit ? null : `${formatBytes(Math.max(0, remaining))}/${formatBytes(limit)}`)
  const parts = []
  const total = left(p.totalRemaining, p.totalLimit)
  if (total) parts.push(`Both ${total}`)
  const dl = left(p.downloadRemaining, p.downloadLimit)
  if (dl) parts.push(`↓ ${dl}`)
  const ul = left(p.uploadRemaining, p.uploadLimit)
  if (ul) parts.push(`↑ ${ul}`)
  return parts.length ? parts.join(' · ') : 'unlimited'
}
