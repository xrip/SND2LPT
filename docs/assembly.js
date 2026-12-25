'use strict';

const {
  Scene, WebGLRenderer, OrthographicCamera, PerspectiveCamera, Mesh, MeshStandardMaterial, Group, Vector3,
  Box3, DirectionalLight, HemisphereLight, PMREMGenerator, PCFSoftShadowMap,
  MathUtils, OrbitControls, GLTFLoader, STLLoader, RoomEnvironment, mergeGeometries
} = THREE;

const byId = id => document.getElementById(id);
const stage = byId('stage');
const message = byId('status');
const spread = byId('spread');
const parts = new Map();
const scene = new Scene();
const orbitCamera = new PerspectiveCamera(30, 1, 0.5, 2500);
const planCamera = new OrthographicCamera(-50, 50, 50, -50, 1, 600);
let camera = orbitCamera;
const center = new Vector3(17, 4, 19.5);
const views = {
  home: [0.62, 0.93, 1], top: [0, 1, 0.0001], bottom: [0, -1, 0.0001],
  left: [-1, 0, 0], right: [1, 0, 0]
};
let renderer, controls, motion, pending, lastTime;

const diy = document.body.classList.contains('diy');
const chip = byId('chip');
const design = byId('design');
const query = new URL(location.href).searchParams;
const universal = !diy && query.get('board') !== 'dedicated';
const ch32 = query.get('chip') === 'ch32';
const chipKey = ch32 ? 'ch32' : 'py32';
const prefix = universal ? 'universal/' + chipKey + '/' : (ch32 ? 'ch32/' : '');
const casePath = universal ? '../case/universal/' : '../case/';
const boardName = ch32 ? 'ch32vox' : 'py32vox';
const boardFile = prefix + (universal ? 'board' : boardName) + '.glb';
const mcuRef = universal && ch32 ? 'U2' : 'U1';
const bom = new Map();
const descriptions = {
  [mcuRef]: ch32 ? 'CH32V003F4P6' : 'PY32F003F18P6TU', SW1: 'MODE / BOOT0', J1: 'DB25 male',
  J2: diy ? '5 V input' : 'USB-C power', J3: diy ? 'Stereo header' : '3.5 mm stereo',
  J4: 'UART / ISP', R1: '1 kΩ · Left', R2: '1 kΩ · Right',
  R3: '330 Ω · BUSY', R4: '330 Ω · PE', C1: '100 nF · Supply', C2: '100 nF · Reset',
  C3: '10 nF · Left', C4: '10 nF · Right', C5: '10 µF · Left', C6: '10 µF · Right'
};
if (ch32) {
  Object.assign(descriptions, {J4: 'SWIO / NRST', SW1: 'MODE · GND'});
  delete descriptions.R3;
  delete descriptions.R4;
}
if (universal) {
  views.bottom = [0, -1, -0.0001];
  delete descriptions.SW1;
  descriptions.J4 = 'TX RX 5V G SWIO BOOT';
}
if (diy) {
  Object.assign(descriptions, {adapter: 'SSOP20 adapter', core: 'Perfboard'});
  Object.assign(views, {bottom: [0, -1, -0.0001], left: [0, 0, -1], right: [0, 0, 1]});
  center.set(20, 1, 23);
}

function boardAsset(path) {
  if (universal) {
    if (path === 'pinout') path = 'universal/pinout.svg';
    else if (path === 'py32vox.svg') path = 'universal/universal.svg';
    else if (path === '../case/print.3mf') path = casePath + 'print.3mf';
    else path = prefix + path.replace('../case/', '').replace('py32vox_3d_', '');
  } else if (path === 'pinout') {
    path = ch32 ? 'ch32/pinout.svg' : '../PY32F003F18P6TU.png';
  } else if (ch32 && path !== '../case/print.3mf') {
    path = prefix + path.replace('../case/', '').replace('py32vox', boardName);
  }
  return window.packedAssets?.[path] ?? path;
}

function setupVariant() {
  chip.value = chipKey;
  if (design) design.value = universal ? 'universal' : 'dedicated';
  document.title = descriptions[mcuRef] + (diy ? ' · DIY' : ' · PCB') + ' | py32vox';
  chip.onchange = () => {
    const url = new URL(location.href);
    url.searchParams.set('chip', chip.value);
    if (design) url.searchParams.set('board', design.value);
    if (byId('bomList')) {
      const state = {
        hidden: [...parts].filter(([, p]) => !p.input.checked).map(([key]) => key),
        spread: spread.value,
        bom: !byId('bomList').hidden,
        selected,
        plan: camera === planCamera,
        direction: camera.position.clone().sub(controls.target).normalize().toArray(),
        zoom: camera.zoom
      };
      // File URLs can disable storage. The variant URL works in either case.
      try { sessionStorage.setItem(url.href, JSON.stringify(state)); } catch {}
    }
    location.assign(url);
  };
  if (design) design.onchange = chip.onchange;
  const other = byId('otherBoard');
  if (ch32) other.href += '?chip=ch32';
  for (const node of document.querySelectorAll('[data-asset]')) {
    node[node.tagName === 'IMG' ? 'src' : 'href'] = boardAsset(node.dataset.asset);
  }
  if (!diy) {
    byId('mcuLabel').textContent = descriptions[mcuRef] + (mcuRef === 'U2' ? ' on bottom' : ' on top');
    if (universal) byId('parts').querySelector('a[download]').download = 'universal.3mf';
    const tab = [...document.querySelectorAll('[data-tab]')].find(btn => '#' + btn.dataset.tab === location.hash);
    if (tab) tab.click();
  }
}

async function loadPerfboard() {
  const {scene: model} = await new GLTFLoader().loadAsync(modelURL('perfboard.glb'));
  const layers = {
    core: ['Perfboard', '#178c58', 0],
    components: ['Components', '#adc2da', 14],
    adapter: ['SSOP20 adapter', '#66bd89', 14],
    U1: ['MCU', '#536476', 24],
    J1: ['DB25', '#d3d8dd', 0],
    solder: ['Solder joints', '#abb4be', 0],
    links: ['DB25 links', '#f5c030', -5],
    supply: ['Power & ground', '#e75042', -10],
    data: [ch32 ? 'Data & SWIO' : 'Data & ISP', '#488ee8', -15],
    control: ['Control', '#b486f3', -20],
    audio: ['Stereo', '#35d7c6', -25]
  };
  for (const [name, args] of Object.entries(layers)) addPart(name, ...args);
  for (const node of [...model.children]) {
    const ref = node.name;
    const layer = parts.get(ref) ?? parts.get('components');
    node.traverse(mesh => {
      if (!mesh.isMesh) return;
      mesh.castShadow = mesh.receiveShadow = true;
      if (descriptions[ref]) registerMesh(ref, mesh, layer);
    });
    layer.group.add(node);
  }
}

function registerMesh(ref, mesh, layer) {
  if (!bom.has(ref)) bom.set(ref, {layer, meshes: []});
  mesh.userData.ref = ref;
  mesh.userData.original = mesh.material;
  bom.get(ref).meshes.push(mesh);
}

let selected = [];
const highlight = new THREE.MeshStandardMaterial({color: 0xffc154, emissive: 0xff7608, emissiveIntensity: 0.95});
function showRefs(refs) {
  const next = refs.filter(ref => bom.has(ref));
  let changed = false;
  for (const [ref, item] of bom) {
    const on = next.includes(ref);
    item.row.setAttribute('aria-pressed', on);
    if (on && !item.layer.input.checked) {
      item.layer.input.checked = true;
      changed = true;
    }
    for (const mesh of item.meshes) mesh.material = on ? highlight : mesh.userData.original;
  }
  selected = next;
  const badge = byId('picked');
  badge.hidden = !next.length;
  badge.textContent = next.join(' · ') + '   ×';
  if (next.length) {
    spin(false);
    if (!diy && parts.get('lid').input.checked && Number(spread.value) < 15) {
      for (const item of parts.values()) if (item.distance) item.input.checked = false;
      changed = true;
    }
    const bottom = next.includes('U2');
    if (bottom !== (camera.position.y < controls.target.y)) view(bottom ? 'bottom' : 'top');
    openBom(true);
    bom.get(next[0]).row.scrollIntoView({block:'nearest'});
  }
  if (changed) updateVisibility();
  requestDraw();
}

function openBom(on) {
  if (byId('layers').hidden !== on) byId('parts').scrollTop = 0;
  byId('layers').hidden = on;
  byId('bomList').hidden = !on;
  byId('bomBtn').setAttribute('aria-pressed', on);
  byId('layersBtn').setAttribute('aria-pressed', !on);
}

function setupBom(canvas) {
  const side = byId('parts');
  const layers = document.createElement('div');
  layers.id = 'layers';
  layers.append(...side.childNodes);
  side.innerHTML = '<div class="sideTabs"><button id="layersBtn">Layers</button><button id="bomBtn">BOM</button></div><div id="bomList"></div>';
  side.append(layers);
  byId('layersBtn').onclick = () => openBom(false);
  byId('bomBtn').onclick = () => openBom(true);
  const badge = document.createElement('button');
  badge.id = 'picked';
  badge.hidden = true;
  badge.title = 'Clear selection';
  badge.onclick = () => showRefs([]);
  stage.append(badge);
  for (const [ref, value] of Object.entries(descriptions)) {
    const item = bom.get(ref);
    if (!item) throw new Error('Missing part ' + ref);
    const row = document.createElement('button');
    const holes = window.perfboard?.[ref];
    const location = holes?.length > 4 ? (ref === 'U1' ? 'Pin 1 · ' + holes[0] : 'Rows A + B') : holes?.join('  ');
    row.innerHTML = '<b>' + (ref === 'core' ? 'PCB' : ref === 'adapter' ? 'DIP' : ref) + '</b><span>' + value +
      (location ? '<small>' + location + '</small>' : '') + '</span>';
    row.dataset.ref = ref;
    row.setAttribute('aria-pressed', false);
    row.onclick = () => showRefs(selected.length === 1 && selected[0] === ref ? [] : [ref]);
    item.row = row;
    byId('bomList').append(row);
  }
  openBom(diy);
  const ray = new THREE.Raycaster();
  let start;
  canvas.addEventListener('pointerdown', e => {
    start = e.isPrimary && e.button === 0 ? [e.clientX, e.clientY] : null;
  });
  canvas.addEventListener('pointerup', e => {
    if (!start || Math.hypot(e.clientX - start[0], e.clientY - start[1]) > 4) return;
    const box = canvas.getBoundingClientRect();
    ray.setFromCamera({x: 2 * (e.clientX - box.left) / box.width - 1,
      y: 1 - 2 * (e.clientY - box.top) / box.height}, camera);
    const visible = [...parts.values()].filter(p => p.group.visible).map(p => p.group);
    const hit = ray.intersectObjects(visible)[0];
    const ref = hit?.object.userData.ref;
    showRefs(ref ? [ref] : []);
  });
  document.addEventListener('keydown', e => { if (e.key === 'Escape') showRefs([]); });
}

function addPart(name, label, swatch, distance = 0) {
  const group = new Group();
  group.name = name;
  scene.add(group);
  const row = document.createElement('label');
  row.style.setProperty('--swatch', swatch);
  const input = document.createElement('input');
  input.type = 'checkbox';
  input.checked = true;
  input.id = 'show-' + name;
  input.onchange = updateVisibility;
  row.append(label, input);
  byId((diy ? distance < 0 : distance) ? 'shellRows' : 'pcbRows').append(row);
  parts.set(name, {group, input, distance});
  return group;
}

// Browsers allow local classic scripts but block fetch() for file URLs.
async function loadOfflineModels() {
  if (!window.offlineModels) {
    await new Promise((resolve, reject) => {
      const script = document.createElement('script');
      script.onload = resolve;
      script.src = diy ? prefix + 'model.js' : prefix + 'offline.js';
      script.onerror = () => reject(new Error('Missing ' + script.src));
      document.head.append(script);
    });
  }
  for (const [path, data] of Object.entries(window.offlineModels)) {
    if (!diy && path.endsWith('.glb') && path !== boardFile) continue;
    const bytes = Uint8Array.from(atob(data), c => c.charCodeAt(0));
    const stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'));
    const blob = await new Response(stream).blob();
    window.offlineModels[path] = URL.createObjectURL(blob);
  }
}

function modelURL(path) {
  return window.offlineModels?.[path] ?? path;
}

async function loadCase() {
  const res = await fetch(modelURL(casePath + 'placement.json'));
  if (!res.ok) throw new Error('Missing case placement');
  const info = await res.json();
  const loader = new STLLoader();
  const items = [['lid', 'Lid', 56], ['mode', 'MODE', 22], ['base', 'Tray', -41]].filter(([key]) => info[key]);
  const meshes = await Promise.all(items.map(([name]) => loader.loadAsync(modelURL(casePath + name + '.stl'))));
  items.forEach(([name, label, distance], i) => {
    const {offset, angle, color} = info[name];
    // Undo the CAD print transform, then convert STEP Z-up to glTF Y-up.
    const geo = meshes[i].translate(...offset).rotateX(-MathUtils.degToRad(angle) - Math.PI / 2);
    const mesh = new Mesh(geo, new MeshStandardMaterial({color, roughness: 0.62}));
    if (name === 'base') mesh.material.emissive.setHex(0x1c2632);
    mesh.castShadow = mesh.receiveShadow = true;
    addPart(name, label, color, distance).add(mesh);
  });
}

async function loadBoard() {
  const gltf = await new GLTFLoader().loadAsync(modelURL(boardFile));
  const components = addPart('components', 'Components', '#9cabbe');
  const core = addPart('core', 'PCB core', '#a8ae76');
  const copper = addPart('traces', 'Tracks & pours', '#da883e');
  const pads = addPart('pads', 'Pads', '#edc774');
  const mask = addPart('mask', 'Solder mask', '#208455');
  const silk = addPart('silk', 'Silkscreen', '#f2f5ef');

  // KiCad appends zones/tracks, pads, barrels, two silks, two masks and FR-4
  // after the component models. Identify them before merging the CAD faces.
  const layers = [copper, pads, copper, silk, silk, mask, mask, core];
  const firstLayer = gltf.parser.json.meshes.length - layers.length;
  const batches = new Map();
  const {nodes} = gltf.parser.json;
  const refs = new Map();
  for (const node of nodes) {
    if (descriptions[node.name]) {
      for (const child of node.children) refs.set(nodes[child].mesh, node.name);
    }
  }
  gltf.scene.scale.setScalar(1000);
  gltf.scene.updateMatrixWorld(true);
  gltf.scene.traverse(obj => {
    if (!obj.isMesh) return;
    const index = gltf.parser.associations.get(obj).meshes;
    const group = index < firstLayer ? components : layers[index - firstLayer];
    const mat = obj.material;
    if (!group) throw new Error('Unexpected KiCad layer layout');
    const geometry = obj.geometry.clone().applyMatrix4(obj.matrixWorld);
    if (group === components) {
      const mesh = new Mesh(geometry, mat);
      mesh.castShadow = mesh.receiveShadow = true;
      registerMesh(refs.get(index), mesh, parts.get('components'));
      components.add(mesh);
      return;
    }
    if (!batches.has(mat)) batches.set(mat, {group, geometries: []});
    batches.get(mat).geometries.push(geometry);
  });

  for (const [mat, {group, geometries}] of batches) {
    if (group === mask) {
      mat.color.set('#08603d');
      mat.opacity = 0.84;
      mat.metalness = 0.12;
      mat.depthWrite = false;
    } else if (group === silk) {
      mat.transparent = false;
      mat.depthWrite = true;
      mat.metalness = 0;
      mat.emissive.setHex(0x999999);
    } else if (group === pads || group === copper) {
      mat.color.set(group === pads ? '#ffd072' : '#e9974e');
      mat.metalness = 0.48;
    } else if (group === core) {
      mat.color.set('#373c28');
    }
    const mesh = new Mesh(mergeGeometries(geometries), mat);
    mesh.castShadow = group === components || group === core;
    mesh.receiveShadow = true;
    group.add(mesh);
  }
}

function fit() {
  const w = stage.clientWidth, h = stage.clientHeight;
  if (!w || !h) return;
  const box = new Box3();
  for (const {group, bounds} of parts.values()) {
    if (group.visible && bounds) box.union(bounds.clone().translate(group.position));
  }
  if (box.isEmpty()) return;
  box.getCenter(center);
  const delta = center.clone().sub(controls.target);
  camera.position.add(delta);
  controls.target.copy(center);
  camera.updateMatrixWorld();
  const projected = box.applyMatrix4(camera.matrixWorldInverse).getSize(new Vector3());
  const height = Math.max(projected.y * h / Math.max(h * 0.52, h - 132),
                          projected.x * h / w) * 1.09;
  if (camera.isPerspectiveCamera) {
    camera.aspect = w / h;
    const distance = height / (2 * Math.tan(MathUtils.degToRad(camera.fov / 2)));
    camera.position.sub(center).setLength(distance + projected.z * 0.1).add(center);
  } else {
    camera.top = height / 2;
    camera.bottom = -camera.top;
    camera.right = camera.top * w / h;
    camera.left = -camera.right;
  }
  camera.updateProjectionMatrix();
  requestDraw();
}

function pose(percent) {
  spread.value = percent;
  for (const {group, distance} of parts.values()) group.position.y = distance * percent / 100;
  fit();
}

function spin(on) {
  controls.autoRotate = on;
  byId('spin').setAttribute('aria-pressed', on);
  requestDraw();
}

function view(name) {
  spin(false);
  camera = name === 'home' ? orbitCamera : planCamera;
  controls.object = camera;
  camera.zoom = 1;
  camera.position.set(...views[name]).normalize().multiplyScalar(200).add(controls.target);
  controls.update();
  fit();
}

function updateVisibility() {
  for (const {group, input} of parts.values()) group.visible = input.checked;
  const shown = [...parts.values()].some(p => p.distance && p.group.visible);
  const wires = [...parts.values()].some(p => p.distance < 0 && p.group.visible);
  byId('caseToggle').textContent = diy ? (wires ? 'Hide wires' : 'Show wires') : (shown ? 'Hide case' : 'Show case');
  if (selected.some(ref => !bom.get(ref).layer.group.visible)) showRefs([]);
  spread.disabled = !shown;
  message.textContent = 'Select a part to show it.';
  message.hidden = [...parts.values()].some(p => p.group.visible);
  fit();
}

function preset(name) {
  motion = null;
  showRefs([]);
  for (const [key, part] of parts) {
    if (diy) {
      part.input.checked = name === 'full' || (name === 'board' ? part.distance >= 0 :
        part.distance <= 0);
      continue;
    }
    part.input.checked = name === 'full' || (!part.distance &&
      (name === 'board' || ['core', 'traces', 'pads'].includes(key)));
  }
  updateVisibility();
  pose(0);
  if (name === 'copper') view(diy ? 'bottom' : 'top');
  else view(name === 'board' && mcuRef === 'U2' ? 'bottom' : 'home');
}

function animate(to) {
  if (spread.disabled) preset('full');
  const elevation = Math.abs(camera.position.clone().sub(controls.target).normalize().y);
  if (to && elevation > (diy ? 0.4 : 0.9)) {
    view('home');
    if (diy) {
      camera.position.sub(controls.target).setY(35).add(controls.target);
      controls.update();
    }
  }
  camera.zoom = 1;
  motion = {from: Number(spread.value), to, start: performance.now()};
  requestDraw();
}

function requestDraw() {
  if (!pending && stage.clientWidth) pending = requestAnimationFrame(draw);
}

function draw(time) {
  pending = null;
  if (!stage.clientWidth) return;
  if (motion) {
    const {from, to, start} = motion;
    const t = matchMedia('(prefers-reduced-motion: reduce)').matches ? 1 :
      MathUtils.smoothstep(time - start, 0, 850);
    pose(from + (to - from) * t);
    if (t === 1) motion = null;
  }
  controls.update(Math.min((time - (lastTime ?? time)) / 1000, 0.05));
  lastTime = time;
  renderer.render(scene, camera);
  if (controls.autoRotate) requestDraw();
}

async function init() {
  const canvas = stage.querySelector('canvas');
  renderer = new WebGLRenderer({canvas, alpha: true, antialias: true});
  renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = PCFSoftShadowMap;
  controls = new OrbitControls(camera, canvas);
  controls.minDistance = 4;
  controls.maxDistance = 1500;
  controls.minZoom = 0.35;
  controls.maxZoom = 25;
  controls.addEventListener('change', requestDraw);
  controls.addEventListener('start', () => spin(false));
  camera.position.set(...views.home).normalize().multiplyScalar(200).add(center);
  controls.target.copy(center);
  controls.update();

  const room = new RoomEnvironment();
  const pmrem = new PMREMGenerator(renderer);
  scene.environment = pmrem.fromScene(room, 0.04).texture;
  scene.environmentIntensity = diy ? 0.7 : 0.37;
  room.dispose();
  pmrem.dispose();
  const key = new DirectionalLight(0xfff4e3, 1.45);
  key.position.set(-50, 115, 60);
  key.target.position.copy(center);
  key.castShadow = true;
  key.shadow.mapSize.set(2048, 2048);
  Object.assign(key.shadow.camera, {left:-75, right:75, top:75, bottom:-75, near:5, far:240});
  key.shadow.normalBias = 0.095;
  key.shadow.bias = -0.00024;
  key.shadow.camera.updateProjectionMatrix();
  scene.add(key, key.target, new HemisphereLight(0xe4f1ff, 0xf1f3ff, 0.48));

  if (diy || location.protocol === 'file:' || window.offlineModels) await loadOfflineModels();
  if (diy) await loadPerfboard();
  else await Promise.all([loadBoard(), loadCase()]);
  setupBom(canvas);
  for (const url of Object.values(window.offlineModels ?? {})) URL.revokeObjectURL(url);
  for (const part of parts.values()) part.bounds = new Box3().setFromObject(part.group);
  byId('home').onclick = () => view('home');
  stage.querySelectorAll('[data-view]').forEach(b => b.onclick = () => view(b.dataset.view));
  byId('spin').onclick = () => spin(!controls.autoRotate);
  byId('assemble').onclick = () => animate(0);
  byId('explode').onclick = () => animate(100);
  spread.oninput = () => { motion = null; pose(Number(spread.value)); };
  byId('caseToggle').onclick = () => {
    const items = [...parts.values()].filter(p => diy ? p.distance < 0 : p.distance);
    const show = !items.some(p => p.group.visible);
    for (const item of items) item.input.checked = show;
    updateVisibility();
  };
  for (const id of ['full', 'board', 'copper']) byId(id).onclick = () => preset(id);
  new ResizeObserver(() => {
    if (!stage.clientWidth) return;
    renderer.setSize(stage.clientWidth, stage.clientHeight, false);
    fit();
  }).observe(stage);
  let state;
  try {
    state = JSON.parse(sessionStorage.getItem(location.href));
    sessionStorage.removeItem(location.href);
  } catch {}
  if (state) {
    for (const [key, part] of parts) {
      part.input.checked = !state.hidden.includes(key) && !(key === 'mode' && state.hidden.includes('lid'));
    }
    openBom(state.bom);
    camera = state.plan ? planCamera : orbitCamera;
    controls.object = camera;
    camera.position.fromArray(state.direction).multiplyScalar(200).add(controls.target);
    camera.zoom = state.zoom;
    controls.update();
    spread.value = state.spread;
  }
  updateVisibility();
  pose(Number(spread.value));
  if (state?.selected.length) {
    showRefs(state.selected.map(ref => ref === 'U1' || ref === 'U2' ? mcuRef : ref));
  }
}

if (!diy) {
  let pendingRefs, pinned;
  window.addEventListener('message', event => {
    if (event.source === byId('ibomFrame').contentWindow && event.data?.type === 'py32vox-bom' &&
        Array.isArray(event.data.refs) && (!pinned || event.data.click)) {
      pendingRefs = event.data.refs;
      pinned = event.data.click;
    }
  });
  document.querySelector('[data-tab="view3d"]').addEventListener('click', () => {
    if (pendingRefs && byId('bomList')) {
      showRefs(pendingRefs);
      pendingRefs = null;
      pinned = false;
    }
  });
}

setupVariant();
init().catch(error => {
  console.error(error);
  message.hidden = false;
  message.textContent = 'Could not load the assembly. ' + error.message;
});
