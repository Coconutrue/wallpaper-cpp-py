#include "scene_composer.h"
#include "tex_converter.h"
#include <windows.h>
#include <fstream>
#include <sstream>
#include <algorithm>

using namespace std;
namespace fs = std::filesystem;

static wstring PathToFileUrl(const fs::path& filePath) {
    wstring pathStr = fs::canonical(filePath).wstring();
    replace(pathStr.begin(), pathStr.end(), L'\\', L'/');
    return L"file:///" + pathStr;
}

wstring BuildCustom2DScene(const fs::path& wallpaperDir, const fs::path& jsonPath) {
    ifstream jsonFile(jsonPath);
    if (!jsonFile.is_open()) return L"";
    stringstream buffer;
    buffer << jsonFile.rdbuf();
    string sceneJson = buffer.str();

    fs::path outputHtml = wallpaperDir / L"_custom_scene.html";
    ofstream html(outputHtml);
    if (!html.is_open()) return L"";

    html << R"HTML(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<style>
  * { margin: 0; padding: 0; overflow: hidden; user-select: none; }
  canvas { display: block; width: 100vw; height: 100vh; }
</style>
</head>
<body>
<canvas id="scene"></canvas>
<script>
const SCENE_DATA = )HTML" << sceneJson << R"HTML(;

const canvas = document.getElementById('scene');
const ctx = canvas.getContext('2d');

let width = canvas.width = window.innerWidth;
let height = canvas.height = window.innerHeight;

window.addEventListener('resize', () => {
  width = canvas.width = window.innerWidth;
  height = canvas.height = window.innerHeight;
});

let targetMouseX = 0, targetMouseY = 0;
let currentMouseX = 0, currentMouseY = 0;

window.updateMouse = function(nx, ny) {
  targetMouseX = nx;
  targetMouseY = ny;
};

window.addEventListener('mousemove', (e) => {
  targetMouseX = (e.clientX / width) * 2 - 1;
  targetMouseY = (e.clientY / height) * 2 - 1;
});

const layers = (SCENE_DATA.layers || []).map(layer => {
  const img = new Image();
  img.src = layer.image;
  return { ...layer, img, loaded: false };
});
layers.forEach(l => l.img.onload = () => { l.loaded = true; });

const pCfg = SCENE_DATA.particles || { enabled: false };
const particles = [];
if (pCfg.enabled) {
  const count = pCfg.count || 50;
  for (let i = 0; i < count; i++) {
    particles.push({
      x: Math.random() * width,
      y: Math.random() * height,
      r: (Math.random() * 0.6 + 0.4) * (pCfg.size || 3),
      vx: (Math.random() - 0.5) * (pCfg.speedX || 0.5),
      vy: (Math.random() * 0.5 + 0.5) * (pCfg.speedY || 1.5),
      alpha: Math.random() * 0.6 + 0.2
    });
  }
}

let startTime = performance.now();

function render(now) {
  const time = (now - startTime) * 0.001;

  currentMouseX += (targetMouseX - currentMouseX) * 0.08;
  currentMouseY += (targetMouseY - currentMouseY) * 0.08;

  ctx.fillStyle = SCENE_DATA.backgroundColor || '#000000';
  ctx.fillRect(0, 0, width, height);

  for (const l of layers) {
    if (!l.loaded) continue;

    const scale = l.scale || 1.0;
    const parallax = l.parallax || 0;
    const swaySpeed = l.swaySpeed || 0;
    const swayAmount = l.swayAmount || 0;

    const offsetX = -currentMouseX * parallax + Math.sin(time * swaySpeed) * swayAmount;
    const offsetY = -currentMouseY * parallax + Math.cos(time * swaySpeed * 0.8) * (swayAmount * 0.5);

    const imgRatio = l.img.width / l.img.height;
    const screenRatio = width / height;
    let drawW, drawH;

    if (screenRatio > imgRatio) {
      drawW = width * scale;
      drawH = (width / imgRatio) * scale;
    } else {
      drawH = height * scale;
      drawW = (height * imgRatio) * scale;
    }

    const centerX = width * (l.x !== undefined ? l.x : 0.5);
    const centerY = height * (l.y !== undefined ? l.y : 0.5);

    ctx.drawImage(
      l.img,
      centerX - drawW * 0.5 + offsetX,
      centerY - drawH * 0.5 + offsetY,
      drawW,
      drawH
    );
  }

  if (pCfg.enabled) {
    ctx.fillStyle = pCfg.color || '#ffffff';
    for (const p of particles) {
      p.x += p.vx - currentMouseX * 0.3;
      p.y += p.vy;

      if (p.y > height) { p.y = -10; p.x = Math.random() * width; }
      if (p.x > width) p.x = 0;
      if (p.x < 0) p.x = width;

      ctx.globalAlpha = p.alpha;
      ctx.beginPath();
      ctx.arc(p.x, p.y, p.r, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.globalAlpha = 1.0;
  }

  requestAnimationFrame(render);
}

requestAnimationFrame(render);
</script>
</body>
</html>)HTML";

    html.close();
    return PathToFileUrl(outputHtml);
}

wstring BuildUnpackedWeScene(const fs::path& wallpaperDir, const fs::path& unpackedDir) {
    fs::path convertedDir = unpackedDir / L"_converted_textures";
    fs::path materialsDir = unpackedDir / L"materials";

    wstring bgUrl = L"";
    wstring maskUrl = L"";

    if (fs::exists(materialsDir)) {
        for (const auto& entry : fs::directory_iterator(materialsDir)) {
            if (entry.path().extension() == L".tex") {
                fs::path imgPath = ConvertTexToImage(entry.path(), convertedDir);
                if (!imgPath.empty()) {
                    wstring stem = imgPath.stem().wstring();
                    if (stem.find(L"pulse_mask") != wstring::npos) {
                        maskUrl = PathToFileUrl(imgPath);
                    } else {
                        bgUrl = PathToFileUrl(imgPath);
                    }
                }
            }
        }
    }

    if (bgUrl.empty()) return L"";

    wstring soundUrl = L"";
    fs::path soundsDir = unpackedDir / L"sounds";
    if (fs::exists(soundsDir)) {
        for (const auto& entry : fs::directory_iterator(soundsDir)) {
            if (entry.is_regular_file()) {
                soundUrl = PathToFileUrl(entry.path());
                break;
            }
        }
    }

    auto toUtf8 = [](const wstring& w) -> string {
        if (w.empty()) return "";
        int sz = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
        string s(sz - 1, 0);
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], sz, nullptr, nullptr);
        return s;
    };

    fs::path outputHtml = wallpaperDir / L"_we_scene.html";
    ofstream html(outputHtml);
    html << R"HTML(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<style>
  * { margin: 0; padding: 0; overflow: hidden; background: #000; user-select: none; }
  canvas { display: block; width: 100vw; height: 100vh; }
</style>
</head>
<body>
<canvas id="scene"></canvas>
)HTML";

    if (!soundUrl.empty()) {
        html << "<audio id=\"bgm\" src=\"" << toUtf8(soundUrl) << "\" autoplay loop></audio>\n";
    }

    html << R"HTML(<script>
const bgm = document.getElementById('bgm');
if (bgm) { bgm.volume = 0.5; }

const canvas = document.getElementById('scene');
const ctx = canvas.getContext('2d');
let width = canvas.width = window.innerWidth;
let height = canvas.height = window.innerHeight;

window.addEventListener('resize', () => {
  width = canvas.width = window.innerWidth;
  height = canvas.height = window.innerHeight;
});

const bgImg = new Image();
bgImg.src = ")HTML" << toUtf8(bgUrl) << R"HTML(";

const maskImg = new Image();
const hasMask = ")HTML" << toUtf8(maskUrl) << R"HTML(" !== "";
if (hasMask) maskImg.src = ")HTML" << toUtf8(maskUrl) << R"HTML(";

const embers = [];
for (let i = 0; i < 65; i++) {
  embers.push({
    x: Math.random() * width,
    y: Math.random() * height,
    r: Math.random() * 2.2 + 0.8,
    vy: -(Math.random() * 1.1 + 0.4),
    vx: (Math.random() - 0.5) * 0.5,
    phase: Math.random() * Math.PI * 2
  });
}

function drawCover(img, alpha = 1.0, composite = 'source-over') {
  if (!img.complete || img.naturalWidth === 0) return;
  const imgRatio = img.naturalWidth / img.naturalHeight;
  const screenRatio = width / height;
  let drawW, drawH;
  if (screenRatio > imgRatio) {
    drawW = width;
    drawH = width / imgRatio;
  } else {
    drawH = height;
    drawW = height * imgRatio;
  }
  ctx.save();
  ctx.globalAlpha = alpha;
  ctx.globalCompositeOperation = composite;
  ctx.drawImage(img, (width - drawW) * 0.5, (height - drawH) * 0.5, drawW, drawH);
  ctx.restore();
}

function render(now) {
  const t = now * 0.001;
  ctx.fillStyle = '#000';
  ctx.fillRect(0, 0, width, height);

  drawCover(bgImg, 1.0, 'source-over');

  if (hasMask) {
    const pulse = (Math.sin(t * 1.97) + 1) * 0.5;
    drawCover(maskImg, 0.25 + pulse * 0.65, 'lighter');
  }

  ctx.save();
  ctx.globalCompositeOperation = 'lighter';
  for (const e of embers) {
    e.y += e.vy;
    e.x += e.vx + Math.sin(t * 2 + e.phase) * 0.25;
    if (e.y < -10) { e.y = height + 10; e.x = Math.random() * width; }
    if (e.x < 0) e.x = width;
    if (e.x > width) e.x = 0;

    const flicker = 0.5 + 0.5 * Math.sin(t * 5 + e.phase);
    ctx.fillStyle = `rgba(255, 175, 50, ${0.35 + flicker * 0.55})`;
    ctx.beginPath();
    ctx.arc(e.x, e.y, e.r, 0, Math.PI * 2);
    ctx.fill();
  }
  ctx.restore();

  requestAnimationFrame(render);
}

requestAnimationFrame(render);
</script>
</body>
</html>)HTML";
    html.close();

    return PathToFileUrl(outputHtml);
}
