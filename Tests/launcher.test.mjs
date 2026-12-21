import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import vm from 'node:vm'

const fromProject = file => readFileSync(new URL('../' + file, import.meta.url), 'utf8')
const script = new vm.Script(fromProject('Content/CloudLab/Web/cloudlab.js'))

test('only known starting views can set game flags', () => {
  for (const [key, expected] of [
    ['cumulus', []], ['tower', ['-CloudTower']], ['rain', ['-CloudRain']],
    ['sunset', ['-CloudSunset']], ['night', ['-CloudNight']],
    ['flight', ['-CloudFlight']], ['fog', ['-CloudFog']],
    ['rain%20-CloudTower', []], ['RAIN', []], ['constructor', []], ['unknown', []],
  ]) {
    const window = { ue: { shell: { register() {} } } }
    const document = { head: { append() {} }, currentScript: { src: 'https://localhost/cloudlab.js' }, createElement: () => ({}) }
    const location = { search: '?scene=' + key + '&args=-CloudRain&check=1' }
    script.runInNewContext({ window, location, document, URL, URLSearchParams })
    assert.deepEqual(Array.from(window.ueExtraArgs), expected)
  }
})

test('Shipping ignores arbitrary link arguments and prepares both renderer tiers', () => {
  const ini = fromProject('Platforms/Wasm/Config/WasmEngine.ini')
  assert.match(ini, /^QueryArgs=Off$/m)
  assert.match(ini, /^PageArgs=.* -WebGPUSyncPipelines$/m)
  assert.match(ini, /^bTargetMobileDeferredTier=True$/m)
  assert.match(ini, /^bTargetDesktopTier=False$/m)
})
