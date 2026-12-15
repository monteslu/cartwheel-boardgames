// Inspect the delivered WebPs in a real browser at desktop and phone scales.
// Pass a Cartwheel checkout with the Chromium test dependency installed.
import { resolve, join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { mkdirSync } from 'node:fs';
import assert from 'node:assert/strict';
const engine = resolve(process.argv[2] || 'deps/cartwheel-engine');
const { chromium } = await import(join(engine, 'deps/wasmcart-wgpu/node_modules/playwright/index.mjs'));
const { launchChromium } = await import(join(engine,'tools/lib/chromium.mjs'));
const out = resolve('out/gate/gallery-layout');
mkdirSync(out, { recursive: true });
const { browser } = await launchChromium(chromium, out);
try {
  for (const [width, deviceScaleFactor] of [[360,3],[1360,1],[1920,1]]) {
    const page = await browser.newPage({ viewport: { width, height: 900 }, deviceScaleFactor });
    await page.goto(pathToFileURL(resolve('docs/gallery/maps/index.html')).href);
    const images = page.locator('article > a > img');
    assert.equal(await images.count(),7);
    await images.evaluateAll(imgs => Promise.all(imgs.map(img => { img.loading = 'eager'; return img.decode(); })));
    for (const layout of ['grid','fit','native']) {
      await page.locator('[data-layout="'+layout+'"]').click();
      await images.first().scrollIntoViewIfNeeded();
      const sizes = await images.evaluateAll(imgs => imgs.map(img => ({
        original: [img.naturalWidth,img.naturalHeight], width: img.getBoundingClientRect().width*devicePixelRatio,
        height: img.getBoundingClientRect().height*devicePixelRatio, container: img.parentElement.clientWidth*devicePixelRatio,
        filter: getComputedStyle(img).filter, overflow: getComputedStyle(img.parentElement).overflow
      })));
      for (const s of sizes) {
        assert.deepEqual(s.original,[1920,1080]);
        assert.equal(s.filter,'none');
        if (layout === 'native') {
          assert.equal(s.width,1920);
          assert.equal(s.height,1080);
          assert.equal(s.overflow,'auto');
        } else assert(s.width > 0 && s.width <= s.container+2);
      }
      await page.screenshot({ path: join(out,width+'-'+layout+'.png') });
      console.log(width,layout,sizes[0].width,sizes[0].height);
    }
    await page.locator('[data-layout="fit"]').click();
    await images.first().click();
    assert.equal(await images.first().evaluate(img => img.getBoundingClientRect().width*devicePixelRatio),1920);
    const control = await page.addStyleTag({ content:'.native article > a > img {width: 75% !important;}' });
    assert.notEqual(await images.first().evaluate(img => img.getBoundingClientRect().width*devicePixelRatio),1920);
    await control.evaluate(node => node.remove());
    await page.close();
  }
} finally { await browser.close(); }
