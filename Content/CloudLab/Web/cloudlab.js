// Only allowlisted starting views can set Unreal flags. Runtime input stays in the game.
(() => {
  const views = new Map([
    ['cumulus', ['Afternoon clouds']],
    ['tower', ['Above the storm', '-CloudTower']],
    ['rain', ['Under a downpour', '-CloudRain']],
    ['sunset', ['Golden hour', '-CloudSunset']],
    ['night', ['By moonlight', '-CloudNight']],
    ['flight', ['Through the marine layer', '-CloudFlight']],
    ['fog', ['Coastal fog', '-CloudFog']],
  ])
  const view = new URLSearchParams(location.search).get('scene')
  const [title, ...args] = views.get(view) ?? views.get('cumulus')
  window.ueExtraArgs = args
  document.title = title + ' · OpenClouds · OpenLevelKit'

  const style = document.createElement('link')
  style.rel = 'stylesheet'
  style.href = new URL('cloudlab.css', document.currentScript.src)
  document.head.append(style)

  window.ue.shell.register({
    show(container) {
      const label = document.createElement('div')
      label.id = 'cloudlab-title'
      label.textContent = title
      const brand = document.createElement('small')
      brand.textContent = 'OPENLEVELKIT   /   CLOUDLAB'
      label.prepend(brand)
      container.append(label)
      document.getElementById('cover').setAttribute('aria-labelledby', label.id)
    },
  })
})()
