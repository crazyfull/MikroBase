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

/** The order of the profiles of one user: active first, then the waiting ones (in the order they will start), then the expired ones (newest first). */
export function sortProfiles(profiles = []) {
  const rank = { active: 0, waiting: 1 }
  const list = profiles.map((p, i) => ({ p, i }))
  list.sort((a, b) => {
    const ra = rank[a.p.status] ?? 2
    const rb = rank[b.p.status] ?? 2
    if (ra !== rb) return ra - rb
    if (ra === 2) return (b.p.endedAt || 0) - (a.p.endedAt || 0) || b.i - a.i
    return a.i - b.i
  })
  return list.map((x) => x.p)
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
  // an expired profile counts below zero: the time since it ended, e.g. "-2 d 3 h"
  if (profile.status === 'expired') return formatDuration(remainingSeconds(profile), { parts: 2 })
  return formatDuration(profile.remainingSeconds, { parts: 2 })
}

export function remainingSeconds(profile) {
  if (!profile) return -Number.MAX_SAFE_INTEGER
  if (profile.status === 'waiting') return Number.MAX_SAFE_INTEGER - 1
  if (!profile.expiresAt) return Number.MAX_SAFE_INTEGER
  if (profile.status === 'expired') {
    const ended = profile.expiresAt && profile.expiresAt <= Date.now() / 1000 ? profile.expiresAt : profile.endedAt
    return ended ? Math.min(-1, Math.floor(ended - Date.now() / 1000)) : -1
  }
  return profile.remainingSeconds
}

/** The volume of a profile in one short text: the USED part of the limit, e.g. "30 GB/50 GB · ↓ 7 GB/10 GB". */
export function profileVolumeText(p) {
  const left = (remaining, limit) => (!limit ? null : `${formatBytes(Math.min(limit, Math.max(0, limit - remaining)))}/${formatBytes(limit)}`)
  const parts = []
  const total = left(p.totalRemaining, p.totalLimit)
  if (total) parts.push(total)
  const dl = left(p.downloadRemaining, p.downloadLimit)
  if (dl) parts.push(`↓ ${dl}`)
  const ul = left(p.uploadRemaining, p.uploadLimit)
  if (ul) parts.push(`↑ ${ul}`)
  return parts.length ? parts.join(' · ') : 'unlimited'
}
