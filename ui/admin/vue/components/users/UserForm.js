import SwitchToggle from '../ui/SwitchToggle.js'
import { useCatalogStore } from '../../stores/catalog.js'
import { toLatinDigits } from '../../utils/format.js'

export default {
  name: 'UserForm',
  components: { SwitchToggle },
  props: {
    form: { type: Object, required: true },
    errors: { type: Object, default: () => ({}) },
    mode: { type: String, default: 'create' }, // create | edit
  },
  setup(props) {
    const catalog = useCatalogStore()
    const onPhone = (e) => {
      props.form.phone = toLatinDigits(e.target.value).replace(/\s/g, '')
    }
    // the user name is always saved trimmed and lower case: show it like that while typing
    const onUsername = (e) => {
      props.form.username = e.target.value.trim().toLowerCase()
      e.target.value = props.form.username
    }
    return { catalog, onPhone, onUsername }
  },
  template: `
  <div>
    <div class="form-group">
      <label class="me-2">Enable</label>
      <SwitchToggle v-model="form.enabled" />
    </div>

    <div class="form-group">
      <label>Username</label>
      <input :value="form.username" type="text" class="form-control" :class="{ 'is-invalid': errors.username }" placeholder="username" autocomplete="off" autocapitalize="off" @input="onUsername" />
      <div class="invalid-feedback">{{ errors.username }}</div>
    </div>
    <div class="form-group">
      <label>Password</label>
      <input v-model="form.password" type="text" class="form-control" :class="{ 'is-invalid': errors.password }" placeholder="password" autocomplete="off" />
      <div class="invalid-feedback">{{ errors.password }}</div>
    </div>

    <div v-if="mode === 'create'" class="form-group">
      <label>Profile</label>
      <select v-model.number="form.profileId" class="form-select">
        <option :value="0">(none)</option>
        <option v-for="p in catalog.profiles" :key="p.id" :value="p.id">{{ p.name }}</option>
      </select>
    </div>
    <div class="form-group">
      <label>Shared users</label>
      <input v-model="form.shared" type="text" inputmode="numeric" class="form-control" :class="{ 'is-invalid': errors.shared }" />
      <div class="invalid-feedback">{{ errors.shared }}</div>
    </div>

    <div class="row">
      <div class="col-md-6">
        <div class="form-group">
          <label>Phone number</label>
          <input :value="form.phone" type="text" class="form-control" placeholder="0912xxxxxxx" inputmode="tel" @input="onPhone" />
        </div>
      </div>
      <div class="col-md-6">
        <div class="form-group">
          <label>Email</label>
          <input v-model="form.email" type="email" class="form-control" placeholder="name@example.com" autocomplete="off" />
        </div>
      </div>
    </div>
    <div class="form-group">
      <label>Telegram ID</label>
      <div class="input-group">
        <div class="input-group-prepend"><span class="input-group-text">@</span></div>
        <input v-model="form.telegram" type="text" class="form-control" placeholder="telegram id" autocomplete="off" />
      </div>
    </div>
    <div class="form-group">
      <label>Description</label>
      <textarea v-model="form.description" class="form-control" rows="3" dir="auto"></textarea>
    </div>
  </div>
  `,
}
