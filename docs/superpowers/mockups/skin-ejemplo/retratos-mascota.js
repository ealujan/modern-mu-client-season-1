'use strict';
// node retratos-mascota.js DATA_DIR THREE_DIR OUT_DIR: the portraits of the example skin's pet window (mascota.rcss),
// the game's own Dark Horse and Dark Raven, at 4 px a dp, and their flat outlines that show when the pet is missing.
// DATA_DIR is Client/assets/Data and THREE_DIR the folder with nicegui's three.js bundle (nicegui/elements/scene/dist);
// `mutools` comes from `pip install Client/tools/mutools[web,gltf]`. Copy OUT_DIR's PNGs to the skin.
const { execFileSync } = require('child_process');
const fs = require('fs');
const http = require('http');
const os = require('os');
const path = require('path');
const { chromium } = require(require.resolve('playwright', { paths: ['/opt/node-tools', process.cwd()] }));
const [data, three, out] = process.argv.slice(2);

// `at` is a moment of `action`, from 0 to 1. The camera's and the lights' angles are in degrees: around the pet, from its
// front to its left, and up; a light's are from the camera's. `size` is in dp.
const portraits = [
  {
    model: 'DarkHorse', action: 6, at: 0.5, side: 42, up: 7, lens: 40, sky: ['#fff3e2', '#6a5f50', 3.2],
    lights: [['#fff1dc', 4.6, -35, 40], ['#ffdca6', 2.6, 150, 40], ['#ffffff', 0.8, 45, 5]],
    chrome: 12, // the mesh over which the client adds Chrome01, in gold (DrawDarkHorse)
    dark: 0.4,
    pictures: [{ name: 'mascota-caballo', size: [140, 150] }, { name: 'mascota-sin-caballo', size: [108, 116], flat: true }],
  },
  {
    model: 'darkspirit', action: 0, at: 0, side: 30, up: 41, lens: 32, sky: ['#e2e8ff', '#767c98', 8],
    lights: [['#eaf0ff', 8.5, -35, 45], ['#ffeed2', 3.5, 160, 35], ['#dfe6ff', 3, 45, 5]],
    meshes: [2, 3], // the only ones that the client draws (DrawDarkSpirit)
    dark: 0,
    pictures: [{ name: 'mascota-cuervo', size: [150, 64] }, { name: 'mascota-sin-cuervo', size: [150, 64], flat: true }],
  },
];

// In the page: poses, lights and draws the model far larger than it is needed and with hard edges, so that making it
// smaller is what smooths them and no color of a background is left in them.
async function draw(portrait) {
  const { THREE, GLTFLoader } = await import('/three.js');
  const { scene: pet, animations } = await new GLTFLoader().loadAsync(`/${portrait.model}.glb`);
  const meshes = [];
  pet.traverse((part) => { if (part.isMesh) meshes.push(part); });
  meshes.forEach((mesh, index) => {
    mesh.visible = !portrait.meshes || portrait.meshes.includes(index);
    mesh.castShadow = mesh.receiveShadow = true;
    // As the client: the texture by the light, with no shine of its own.
    const { map, transparent, alphaTest } = mesh.material;
    mesh.material = new THREE.MeshLambertMaterial({ map, transparent, alphaTest: alphaTest && 0.5, side: THREE.DoubleSide });
  });
  if (portrait.chrome !== undefined) {
    const shine = meshes[portrait.chrome].clone();
    const matcap = await new THREE.TextureLoader().loadAsync('/chrome.jpg');
    matcap.colorSpace = THREE.SRGBColorSpace;
    shine.material = new THREE.MeshMatcapMaterial({ matcap, color: '#ffcc4d', blending: THREE.AdditiveBlending, depthWrite: false, side: THREE.DoubleSide });
    shine.castShadow = false;
    meshes[portrait.chrome].parent.add(shine);
  }
  const mixer = new THREE.AnimationMixer(pet);
  mixer.clipAction(animations[portrait.action]).play();
  mixer.setTime(portrait.at * animations[portrait.action].duration);
  pet.updateMatrixWorld(true);

  const bounds = new THREE.Box3();
  for (const mesh of meshes.filter((part) => part.visible)) {
    mesh.computeBoundingBox();
    bounds.union(mesh.boundingBox.clone().applyMatrix4(mesh.matrixWorld));
  }
  const middle = bounds.getCenter(new THREE.Vector3());
  const radius = bounds.getSize(new THREE.Vector3()).length() / 2;
  const radians = THREE.MathUtils.degToRad;
  const from = (side, up, far) => new THREE.Vector3().setFromSphericalCoords(far, radians(90 - up), radians(side)).add(middle);

  const scene = new THREE.Scene();
  scene.add(pet, new THREE.HemisphereLight(...portrait.sky));
  portrait.lights.forEach(([color, strength, side, up], index) => {
    const light = new THREE.DirectionalLight(color, strength);
    light.position.copy(from(portrait.side + side, up, radius * 3));
    light.target.position.copy(middle);
    scene.add(light, light.target);
    if (index > 0) return;
    light.castShadow = true;
    Object.assign(light.shadow.camera, { left: -radius, bottom: -radius, right: radius, top: radius, near: radius, far: radius * 5 });
    Object.assign(light.shadow, { bias: -0.0005, normalBias: 1.2, radius: 5, intensity: 0.75 });
    light.shadow.mapSize.set(4096, 4096);
  });
  const camera = new THREE.PerspectiveCamera(portrait.lens, 1, radius / 10, radius * 50);
  camera.position.copy(from(portrait.side, portrait.up, radius / Math.sin(radians(portrait.lens / 2))));
  camera.lookAt(middle);
  const side = 2400;
  const renderer = new THREE.WebGLRenderer({ alpha: true, preserveDrawingBuffer: true });
  renderer.setSize(side, side);
  renderer.shadowMap.enabled = true;
  renderer.render(scene, camera);

  const canvas = (width, height) => {
    const context = Object.assign(document.createElement('canvas'), { width, height }).getContext('2d', { willReadFrequently: true });
    context.imageSmoothingQuality = 'high';
    return context;
  };
  const whole = canvas(side, side);
  whole.drawImage(renderer.domElement, 0, 0);
  const seen = { left: side, top: side, right: 0, bottom: 0 };
  whole.getImageData(0, 0, side, side).data.forEach((value, index) => {
    if (index % 4 !== 3 || value === 0) return;
    const x = ((index - 3) / 4) % side, y = Math.floor(index / 4 / side);
    Object.assign(seen, { left: Math.min(seen.left, x), top: Math.min(seen.top, y), right: Math.max(seen.right, x + 1), bottom: Math.max(seen.bottom, y + 1) });
  });
  const width = seen.right - seen.left, height = seen.bottom - seen.top;

  // As the outlines of the inventory's empty boxes: the shape in one dark tone, with a lighter edge (the mockup tints it).
  // A pixel is of the edge as far as its alpha is over the least alpha around it.
  const outline = (picture, w, h) => {
    const pixels = picture.getImageData(0, 0, w, h);
    const alpha = pixels.data.filter((value, index) => index % 4 === 3);
    for (let at = 0; at < alpha.length; at++) {
      const x = at % w, y = Math.floor(at / w);
      let inner = 255;
      for (let dy = -2; dy <= 2; dy++) {
        for (let dx = -2; dx <= 2; dx++) {
          const inside = x + dx >= 0 && x + dx < w && y + dy >= 0 && y + dy < h;
          inner = Math.min(inner, inside ? alpha[at + dy * w + dx] : 0);
        }
      }
      const tone = Math.round(255 * Math.min(1, 0.42 + 0.58 * ((alpha[at] - inner) / 255)) / 4) * 4;
      pixels.data.fill(tone, at * 4, at * 4 + 3);
    }
    picture.putImageData(pixels, 0, 0);
  };

  return portrait.pictures.map(({ name, size, flat }) => {
    const [w, h] = size.map((dp) => dp * 4);
    // An outline's edge needs a clear pixel around it.
    const inset = flat ? 4 : 0;
    const scale = Math.min((w - 2 * inset) / width, (h - 2 * inset) / height);
    const picture = canvas(w, h);
    picture.drawImage(whole.canvas, seen.left, seen.top, width, height, (w - width * scale) / 2, (h - height * scale) / 2, width * scale, height * scale);
    if (flat) {
      outline(picture, w, h);
      return { name, trimmed: width / height, png: picture.canvas.toDataURL('image/png').split(',')[1] };
    }
    // Darker toward the feet, as the well is.
    const shade = picture.createLinearGradient(0, h * 0.45, 0, h);
    shade.addColorStop(0, 'transparent');
    shade.addColorStop(1, `rgba(8, 9, 11, ${portrait.dark})`);
    picture.globalCompositeOperation = 'source-atop';
    picture.fillStyle = shade;
    picture.fillRect(0, 0, w, h);
    // Steps of 4 in a color cannot be seen and take a third off the file.
    const pixels = picture.getImageData(0, 0, w, h);
    for (let at = 0; at < pixels.data.length; at += 4) {
      const [red, green, blue] = pixels.data.subarray(at, at + 3);
      [red, green, blue].forEach((value, part) => { pixels.data[at + part] = Math.round(value / 4) * 4; });
    }
    picture.putImageData(pixels, 0, 0);
    return { name, trimmed: width / height, png: picture.canvas.toDataURL('image/png').split(',')[1] };
  });
}

(async () => {
  const models = fs.mkdtempSync(path.join(os.tmpdir(), 'mascotas-'));
  for (const { model } of portraits) execFileSync('mutools', ['gltf', 'export', path.join(data, 'skill', `${model}.bmd`), '--output', path.join(models, `${model}.glb`)]);
  const pages = {
    '/': ['text/html', () => '<!doctype html>'],
    '/three.js': ['text/javascript', () => fs.readFileSync(path.join(three, 'index.js'))],
    '/chrome.jpg': ['image/jpeg', () => fs.readFileSync(path.join(data, 'Effect', 'Chrome01.OZJ')).subarray(24)],
  };
  const server = http.createServer((request, response) => {
    const [type, body] = pages[request.url] || ['model/gltf-binary', () => fs.readFileSync(path.join(models, path.basename(request.url)))];
    response.setHeader('content-type', type);
    response.end(body());
  });
  await new Promise((listening) => server.listen(0, '127.0.0.1', listening));
  const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  const page = await browser.newPage();
  await page.goto(`http://127.0.0.1:${server.address().port}/`);
  for (const portrait of portraits) {
    for (const { name, trimmed, png } of await page.evaluate(draw, portrait)) {
      const bytes = Buffer.from(png, 'base64');
      fs.writeFileSync(path.join(out, `${name}.png`), bytes);
      console.log(`${name}.png  ${Math.round(bytes.length / 1024)} KB, ${trimmed.toFixed(3)} as wide as high`);
    }
  }
  await browser.close();
  server.close();
  fs.rmSync(models, { recursive: true });
})();
