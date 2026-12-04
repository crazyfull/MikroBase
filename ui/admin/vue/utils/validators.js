export const normalizeUsername = (v) => String(v ?? '').trim().toLowerCase()

export const isValidUsername = (v) =>
  typeof v === 'string' && v.length >= 1 && v.length <= 64 && /^[a-z0-9]+([._@-][a-z0-9]+)*$/.test(v)

export const isValidPassword = (v) => typeof v === 'string' && v.length > 0 && v.length <= 128 && /^[\x20-\x7E]+$/.test(v)

export const isValidRate = (v) => !v || /^[0-9]+[kKmMgG]?$/.test(v)

export const isValidSlug = (v) => /^\/?[A-Za-z0-9_-]{1,64}$/.test(v)
