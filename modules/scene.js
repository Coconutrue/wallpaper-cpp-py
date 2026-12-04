const CFG = window.SCENE_CONFIG || {};
const glCanvas = document.getElementById('glcanvas');
const gl = glCanvas.getContext('webgl');
const ptCanvas = document.getElementById('ptcanvas');
const ctx = ptCanvas.getContext('2d');

let mouseX = 0, mouseY = 0, targetX = 0, targetY = 0;

window.addEventListener('mousemove', (e) => {
  targetX = (e.clientX / window.innerWidth - 0.5) * 2;
  targetY = (e.clientY / window.innerHeight - 0.5) * 2;
});
window.onDesktopMouse = (nx, ny) => { targetX = nx; targetY = ny; };

function getNightFactor() {
  const now = new Date();
  const h = now.getHours() + now.getMinutes() / 60;
  if (h >= 18 && h < 20) return (h - 18) / 2;
  if (h >= 20 || h < 6) return 1;
  if (h >= 6 && h < 8) return 1 - (h - 6) / 2;
  return 0;
}

const VS = `
attribute vec2 a_pos;
varying vec2 v_uv;
void main() {
  v_uv = a_pos * 0.5 + 0.5;
  v_uv.y = 1.0 - v_uv.y;
  gl_Position = vec4(a_pos, 0.0, 1.0);
}`;

const FS = `
precision mediump float;
varying vec2 v_uv;
uniform sampler2D u_base, u_depth, u_mask1, u_mask2, u_shine;
uniform float u_time, u_night;
uniform vec2 u_mouse, u_res, u_texRes;

void main() {
  float screenAspect = u_res.x / u_res.y;
  float texAspect = u_texRes.x / u_texRes.y;
  vec2 uv = v_uv;
  if (screenAspect > texAspect) {
    float s = texAspect / screenAspect;
    uv.y = (uv.y - 0.5) * s + 0.5;
  } else {
    float s = screenAspect / texAspect;
    uv.x = (uv.x - 0.5) * s + 0.5;
  }

  float depth = (
    texture2D(u_depth, uv).r * 2.0 +
    texture2D(u_depth, uv + vec2(0.003, 0.0)).r +
    texture2D(u_depth, uv - vec2(0.003, 0.0)).r +
    texture2D(u_depth, uv + vec2(0.0, 0.003)).r +
    texture2D(u_depth, uv - vec2(0.0, 0.003)).r
  ) / 6.0;
  vec2 baseUv = clamp(uv + u_mouse * (depth - 0.45) * 0.0045, 0.002, 0.998);

  float m1 = texture2D(u_mask1, baseUv).r;
  float m2 = texture2D(u_mask2, baseUv).r;
  vec2 sway1 = vec2(sin(u_time * 1.45 + baseUv.y * 9.0 + baseUv.x * 5.0), cos(u_time * 1.15 + baseUv.x * 8.0) * 0.45) * 0.0055 * m1;
  vec2 sway2 = vec2(sin(u_time * 1.85 + baseUv.y * 14.0 - baseUv.x * 7.0 + 1.0), cos(u_time * 1.35 + baseUv.x * 11.0) * 0.4) * 0.0045 * m2;

  vec2 finalUv = clamp(baseUv + sway1 + sway2, 0.001, 0.999);
  vec4 col = texture2D(u_base, finalUv);

  float shineMask = texture2D(u_shine, finalUv).r;
  float pulse = 0.75 + 0.25 * sin(u_time * 0.9);
  col.rgb += vec3(1.0, 0.85, 0.95) * shineMask * pulse * mix(0.28, 0.08, u_night);

  col.rgb *= mix(vec3(1.0), vec3(0.96, 0.86, 0.82), u_night * 0.55);
  gl_FragColor = vec4(col.rgb, 1.0);
}`;

function createShader(type, src) {
  const s = gl.createShader(type);
  gl.shaderSource(s, src);
  gl.compileShader(s);
  return s;
}

const prog = gl.createProgram();
gl.attachShader(prog, createShader(gl.VERTEX_SHADER, VS));
gl.attachShader(prog, createShader(gl.FRAGMENT_SHADER, FS));
gl.linkProgram(prog);
gl.useProgram(prog);

const buf = gl.createBuffer();
gl.bindBuffer(gl.ARRAY_BUFFER, buf);
gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
const aPos = gl.getAttribLocation(prog, 'a_pos');
gl.enableVertexAttribArray(aPos);
gl.vertexAttribPointer(aPos, 2, gl.FLOAT, false, 0, 0);

function loadGlTex(unit, url, fallbackVal = 0) {
  const tex = gl.createTexture();
  gl.activeTexture(gl.TEXTURE0 + unit);
  gl.bindTexture(gl.TEXTURE_2D, tex);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([fallbackVal, fallbackVal, fallbackVal, 255]));
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  if (url) {
    const img = new Image();
    img.src = url;
    img.onload = () => {
      gl.activeTexture(gl.TEXTURE0 + unit);
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, img);
    };
  }
}

loadGlTex(0, CFG.baseTex, 0);
loadGlTex(1, CFG.depthTex, 128);
loadGlTex(2, CFG.foliage1 ? CFG.foliage1.mask : '', 0);
loadGlTex(3, CFG.foliage2 ? CFG.foliage2.mask : '', 0);
loadGlTex(4, CFG.shine ? CFG.shine.mask : '', 0);
['u_base', 'u_depth', 'u_mask1', 'u_mask2', 'u_shine'].forEach((n, i) => gl.uniform1i(gl.getUniformLocation(prog, n), i));

const uTimeLoc = gl.getUniformLocation(prog, 'u_time');
const uMouseLoc = gl.getUniformLocation(prog, 'u_mouse');
const uNightLoc = gl.getUniformLocation(prog, 'u_night');
const uResLoc = gl.getUniformLocation(prog, 'u_res');
const uTexResLoc = gl.getUniformLocation(prog, 'u_texRes');

const spriteCache = {};
function getCleanSprite(url) {
  if (!url) return null;
  if (spriteCache[url]) return spriteCache[url];

  const entry = { canvas: null, ready: false };
  spriteCache[url] = entry;

  const img = new Image();
  img.src = url;
  img.onload = () => {
    const c = document.createElement('canvas');
    c.width = img.naturalWidth;
    c.height = img.naturalHeight;
    const cctx = c.getContext('2d');
    cctx.drawImage(img, 0, 0);

    try {
      const imgData = cctx.getImageData(0, 0, c.width, c.height);
      const d = imgData.data;
      const isOpaqueRect = d[3] > 240 && d[(c.width - 1) * 4 + 3] > 240;

      if (isOpaqueRect) {
        const cornerLum = (d[0] + d[1] + d[2]) / 3;
        for (let i = 0; i < d.length; i += 4) {
          const lum = (d[i] + d[i + 1] + d[i + 2]) / 3;
          d[i + 3] = cornerLum > 200 ? (255 - lum) : lum;
        }
        cctx.putImageData(imgData, 0, 0);
      }
    } catch (e) {}

    entry.canvas = c;
    entry.ready = true;
  };
  return entry;
}

const particles = [];
(CFG.particles || []).forEach(p => {
  const pname = (p.name || '').toLowerCase();
  if (pname.includes('fog') || (p.size || 0) > 60) return;

  const isRain = pname.includes('rain');
  const sp = getCleanSprite(p.tex);
  const count = isRain ? 45 : Math.min(26, p.count || 18);

  for (let i = 0; i < count; i++) {
    particles.push({
      sp,
      isRain,
      additive: !!p.additive,
      x: Math.random() * innerWidth,
      y: Math.random() * innerHeight,
      vx: isRain ? -1.4 : ((p.vx || 0.25) * (0.7 + Math.random() * 0.6)),
      vy: isRain ? (11 + Math.random() * 6) : ((p.vy || 0.75) * (0.7 + Math.random() * 0.6)),
      size: isRain ? (14 + Math.random() * 12) : (Math.min(24, Math.max(8, p.size || 14)) * (0.75 + Math.random() * 0.5)),
      rot: Math.random() * 6.28,
      vrot: (Math.random() - 0.5) * 0.03,
      phase: Math.random() * 6.28
    });
  }
});

function render(now) {
  const t = now * 0.001;
  if (glCanvas.width !== innerWidth || glCanvas.height !== innerHeight) {
    glCanvas.width = ptCanvas.width = innerWidth;
    glCanvas.height = ptCanvas.height = innerHeight;
    gl.viewport(0, 0, glCanvas.width, glCanvas.height);
  }

  mouseX += (targetX - mouseX) * 0.07;
  mouseY += (targetY - mouseY) * 0.07;
  const night = getNightFactor();

  gl.uniform1f(uTimeLoc, t);
  gl.uniform2f(uMouseLoc, mouseX, mouseY);
  gl.uniform1f(uNightLoc, night);
  gl.uniform2f(uResLoc, glCanvas.width, glCanvas.height);
  gl.uniform2f(uTexResLoc, CFG.w || 1920, CFG.h || 1080);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

  ctx.clearRect(0, 0, ptCanvas.width, ptCanvas.height);
  const isNight = night > 0.5;

  for (const p of particles) {
    if (p.isRain) {
      p.x += p.vx;
      p.y += p.vy;
      if (p.y > ptCanvas.height + 30) { p.y = -30; p.x = Math.random() * ptCanvas.width; }
      if (p.x < -30) p.x = ptCanvas.width + 30;

      ctx.strokeStyle = 'rgba(205, 225, 255, 0.14)';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(p.x, p.y);
      ctx.lineTo(p.x + p.vx * 1.3, p.y + p.size);
      ctx.stroke();
      continue;
    }

    p.x += p.vx + Math.sin(t * 1.4 + p.phase) * 0.32;
    p.y += p.vy;
    p.rot += p.vrot;

    if (p.y > ptCanvas.height + 40) { p.y = -40; p.x = Math.random() * ptCanvas.width; }
    if (p.y < -40) { p.y = ptCanvas.height + 40; p.x = Math.random() * ptCanvas.width; }
    if (p.x > ptCanvas.width + 40) p.x = -40;
    if (p.x < -40) p.x = ptCanvas.width + 40;

    ctx.save();
    if (p.additive) ctx.globalCompositeOperation = 'lighter';
    ctx.globalAlpha = 0.75;
    ctx.translate(p.x, p.y);
    ctx.rotate(p.rot);

    if (p.sp && p.sp.ready && p.sp.canvas) {
      ctx.drawImage(p.sp.canvas, -p.size / 2, -p.size / 2, p.size, p.size);
    } else if (p.additive) {
      ctx.fillStyle = 'rgba(255, 180, 70, 0.6)';
      ctx.beginPath();
      ctx.arc(0, 0, Math.max(1.5, p.size * 0.14), 0, Math.PI * 2);
      ctx.fill();
    } else {
      ctx.fillStyle = isNight ? 'rgba(225, 95, 45, 0.78)' : 'rgba(248, 195, 238, 0.82)';
      ctx.beginPath();
      ctx.ellipse(0, 0, p.size * 0.28, p.size * 0.15, 0, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.restore();
  }

  requestAnimationFrame(render);
}
requestAnimationFrame(render);
