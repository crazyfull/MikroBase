import { reactive } from '../../res/vue.esm-browser.prod.js'
import { isValidPassword, isValidUsername, normalizeUsername } from '../utils/validators.js'

export function emptyUserForm() {
  return reactive({
    enabled: true,
    username: '',
    password: '',
    profileId: 0,
    shared: 1,
    phone: '',
    email: '',
    telegram: '',
    description: '',
  })
}

/** @returns {Record<string,string>} field -> message (empty object = valid) */
export function validateUserForm(form, mode) {
  const errors = {}
  if (mode === 'create') {
    const name = normalizeUsername(form.username)
    if (!name) errors.username = 'Enter a username.'
    else if (!isValidUsername(name)) errors.username = 'Letters, digits and . _ @ - only.'
  }
  if (!form.password) errors.password = 'Enter a password.'
  else if (!isValidPassword(form.password)) errors.password = 'Printable ASCII characters only.'
  const shared = String(form.shared).trim()
  if (!(/^\d+$/.test(shared) && Number(shared) >= 1 && Number(shared) <= 999)) errors.shared = 'Between 1 and 999.'
  return errors
}

export function userFormPayload(form, mode) {
  const body = {
    password: form.password,
    sharedUsers: Number(String(form.shared).trim()),
    enable: form.enabled,
    description: form.description,
    phone: form.phone,
    email: form.email,
    telegram: form.telegram,
  }
  if (mode === 'create') {
    body.username = normalizeUsername(form.username)
    if (form.profileId) body.profileId = form.profileId
  } else {
    body.username = normalizeUsername(form.username)
  }
  return body
}
