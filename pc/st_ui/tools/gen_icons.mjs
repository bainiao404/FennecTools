// Generates monochrome SVG resources from the Vue design mockup icon catalog.
// Usage: node tools/gen_icons.mjs
import { mkdir, writeFile } from 'node:fs/promises'
import { icons } from '../../../design/pc-ui-mockup/src/icons.js'

const out = new URL('../icons/', import.meta.url)
await mkdir(out, { recursive: true })

for (const [name, body] of Object.entries(icons)) {
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="#000000" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round">${body.replaceAll('currentColor', '#000000')}</svg>\n`
  await writeFile(new URL(`${name}.svg`, out), svg)
}
console.log(`generated ${Object.keys(icons).length} icons`)