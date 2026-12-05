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
  if (!profile.expiresAt) return 'unlimited'
  // an expired profile still shows the time that was left when it ended
  if (profile.status === 'expired') return profile.remainingSeconds > 0 ? formatDuration(profile.remainingSeconds, { parts: 2 }) : '0'
  return formatDuration(profile.remainingSeconds, { parts: 2 })
}

export function remainingSeconds(profile) {
  if (!profile) return -Number.MAX_SAFE_INTEGER
  if (profile.status === 'waiting') return Number.MAX_SAFE_INTEGER - 1
  if (!profile.expiresAt) return Number.MAX_SAFE_INTEGER
  if (profile.status === 'expired') return profile.remainingSeconds - 1e9
  return profile.remainingSeconds
}

/** The volume of a profile in one short text, e.g. "20 GB/50 GB · ↓ 3 GB/10 GB". */
export function profileVolumeText(p) {
  const left = (remaining, limit) => (!limit ? null : `${formatBytes(Math.max(0, remaining))}/${formatBytes(limit)}`)
  const parts = []
  const total = left(p.totalRemaining, p.totalLimit)
  if (total) parts.push(total)
  const dl = left(p.downloadRemaining, p.downloadLimit)
  if (dl) parts.push(`↓ ${dl}`)
  const ul = left(p.uploadRemaining, p.uploadLimit)
  if (ul) parts.push(`↑ ${ul}`)
  return parts.length ? parts.join(' · ') : 'unlimited'
}
