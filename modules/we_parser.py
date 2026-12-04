import sys
import os
import json
import struct
import shutil
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print("ERROR: Pillow is not installed. Run: pip install pillow", file=sys.stderr)
    sys.exit(1)

try:
    import lz4.block
    HAS_LZ4 = True
except ImportError:
    HAS_LZ4 = False


def unpack_pkg(pkg_path: Path, out_dir: Path):
    with open(pkg_path, "rb") as f:
        ver_len = struct.unpack("<I", f.read(4))[0]
        _version = f.read(ver_len).decode("utf-8", errors="ignore")
        file_count = struct.unpack("<I", f.read(4))[0]
        entries = []
        for _ in range(file_count):
            name_len = struct.unpack("<I", f.read(4))[0]
            name = f.read(name_len).decode("utf-8", errors="ignore")
            offset, size = struct.unpack("<II", f.read(8))
            entries.append((name, offset, size))
        data_start = f.tell()
        for name, offset, size in entries:
            f.seek(data_start + offset)
            content = f.read(size)
            target = out_dir / name
            target.parent.mkdir(parents=True, exist_ok=True)
            with open(target, "wb") as out_f:
                out_f.write(content)


def decode_tex_to_png(tex_path: Path, unpacked_dir: Path) -> str:
    """Конвертирует .tex в .png/.jpg и возвращает относительный URL от unpacked_dir."""
    if not tex_path.exists():
        return ""
    png_path = tex_path.with_suffix(".png")
    if png_path.exists():
        return png_path.relative_to(unpacked_dir).as_posix()

    data = tex_path.read_bytes()
    png_sig = b"\x89PNG\r\n\x1a\n"
    jpg_sig = b"\xff\xd8\xff"

    if png_sig in data:
        png_path.write_bytes(data[data.index(png_sig):])
        return png_path.relative_to(unpacked_dir).as_posix()
    if jpg_sig in data:
        jpg_path = tex_path.with_suffix(".jpg")
        jpg_path.write_bytes(data[data.index(jpg_sig):])
        return jpg_path.relative_to(unpacked_dir).as_posix()

    try:
        texi_idx = data.find(b"TEXI")
        if texi_idx == -1:
            return ""
        pos = texi_idx + 9
        tex_format, flags, tex_w, tex_h, img_w, img_h, unk = struct.unpack_from("<IIIIIII", data, pos)

        texb_idx = data.find(b"TEXB", pos)
        if texb_idx == -1:
            return ""
        texb_ver = data[texb_idx:texb_idx + 8].decode("ascii", errors="ignore")
        pos = texb_idx + 9

        _image_count = struct.unpack_from("<I", data, pos)[0]
        pos += 4
        if texb_ver == "TEXB0003":
            pos += 4
        elif texb_ver >= "TEXB0004":
            pos += 8

        _mipmap_count = struct.unpack_from("<I", data, pos)[0]
        pos += 4
        mip_w, mip_h = struct.unpack_from("<II", data, pos)
        pos += 8

        is_lz4 = 0
        uncompressed_size = 0
        if texb_ver >= "TEXB0002":
            is_lz4, uncompressed_size = struct.unpack_from("<II", data, pos)
            pos += 8

        byte_size = struct.unpack_from("<I", data, pos)[0]
        pos += 4
        raw_pixels = data[pos:pos + byte_size]

        if is_lz4 == 1:
            if not HAS_LZ4:
                return ""
            raw_pixels = lz4.block.decompress(raw_pixels, uncompressed_size=uncompressed_size)

        img = None
        if tex_format == 0:
            img = Image.frombytes("RGBA", (mip_w, mip_h), raw_pixels)
        elif tex_format == 4:
            img = Image.frombytes("RGBA", (mip_w, mip_h), raw_pixels, "bcn", (3,))
        elif tex_format == 6:
            img = Image.frombytes("RGBA", (mip_w, mip_h), raw_pixels, "bcn", (2,))
        elif tex_format == 7:
            img = Image.frombytes("RGBA", (mip_w, mip_h), raw_pixels, "bcn", (1,))
        elif tex_format == 8:
            img = Image.frombytes("LA", (mip_w, mip_h), raw_pixels).convert("RGBA")
        elif tex_format == 9:
            img = Image.frombytes("L", (mip_w, mip_h), raw_pixels).convert("RGBA")

        if img:
            if img_w > 0 and img_h > 0 and img_w <= mip_w and img_h <= mip_h:
                img = img.crop((0, 0, img_w, img_h))
            img.save(png_path, "PNG")
            return png_path.relative_to(unpacked_dir).as_posix()
    except Exception as e:
        print(f"Failed to decode {tex_path.name}: {e}", file=sys.stderr)
    return ""


def parse_particle_config(particle_rel: str, unpacked_dir: Path) -> dict | None:
    """Читает реальные параметры частиц (текстуру, скорость, размер, цвет) из JSON."""
    p_file = unpacked_dir / particle_rel
    if not p_file.exists():
        return None
    try:
        p_data = json.loads(p_file.read_text(encoding="utf-8", errors="ignore"))
        mat_rel = p_data.get("material", "")
        tex_url = ""
        is_additive = False

        mat_file = unpacked_dir / mat_rel
        if mat_file.exists():
            mat_data = json.loads(mat_file.read_text(encoding="utf-8", errors="ignore"))
            passes = mat_data.get("passes", [])
            if passes:
                if passes[0].get("blending") == "additive":
                    is_additive = True
                if passes[0].get("textures"):
                    tex_rel = passes[0]["textures"][0]
                    tex_path = unpacked_dir / "materials" / f"{tex_rel}.tex"
                    tex_url = decode_tex_to_png(tex_path, unpacked_dir)

        # Читаем скорость и размер из инициализаторов частиц WE
        vx, vy, size, rate = 0.2, 0.8, 16.0, 15
        for init in p_data.get("initializer", []):
            iname = init.get("name", "")
            if iname == "velocityrandom":
                vmin = [float(x) for x in str(init.get("min", "0 0 0")).split()]
                vmax = [float(x) for x in str(init.get("max", "0 0 0")).split()]
                vx = (vmin[0] + vmax[0]) * 0.015
                vy = -(vmin[1] + vmax[1]) * 0.015  # В WE ось Y направлена вверх
            elif iname == "sizerandom":
                smin = float(init.get("min", 15))
                smax = float(init.get("max", 25))
                size = max(4.0, min(64.0, (smin + smax) * 0.5))

        for em in p_data.get("emitter", []):
            if "rate" in em:
                rate = max(6, min(60, int(float(em["rate"]) * 2.5)))

        return {
            "name": particle_rel.lower(),
            "tex": tex_url,
            "vx": vx,
            "vy": vy,
            "size": size,
            "count": rate,
            "additive": is_additive
        }
    except Exception:
        return None


def build_scene_html(unpacked_dir: Path) -> Path:
    scene_json_path = unpacked_dir / "scene.json"
    scene = json.loads(scene_json_path.read_text(encoding="utf-8", errors="ignore"))

    general = scene.get("general", {})
    ortho = general.get("orthogonalprojection", {})
    scene_cfg = {
        "w": ortho.get("width", 1920),
        "h": ortho.get("height", 1080),
        "baseTex": "",
        "depthTex": "",
        "foliage1": None,
        "foliage2": None,
        "shine": None,
        "particles": []
    }

    for obj in scene.get("objects", []):
        if not obj.get("visible", True):
            continue

        if "particle" in obj:
            pcfg = parse_particle_config(obj["particle"], unpacked_dir)
            if pcfg:
                scene_cfg["particles"].append(pcfg)
            continue

        if "image" not in obj:
            continue

        model_path = unpacked_dir / obj["image"]
        if not model_path.exists():
            continue
        model_data = json.loads(model_path.read_text(encoding="utf-8", errors="ignore"))
        mat_path = unpacked_dir / model_data.get("material", "")
        if not mat_path.exists():
            continue
        mat_data = json.loads(mat_path.read_text(encoding="utf-8", errors="ignore"))
        tex_name = mat_data["passes"][0]["textures"][0]
        scene_cfg["baseTex"] = decode_tex_to_png(unpacked_dir / "materials" / f"{tex_name}.tex", unpacked_dir)

        for eff in obj.get("effects", []):
            if not eff.get("visible", True):
                continue
            efile = eff.get("file", "")
            passes = eff.get("passes", [])
            if not passes:
                continue
            p0 = passes[0]
            vals = p0.get("constantshadervalues", {})
            texs = p0.get("textures", [])

            if "foliagesway" in efile and len(texs) > 1 and texs[1]:
                mask_url = decode_tex_to_png(unpacked_dir / "materials" / f"{texs[1]}.tex", unpacked_dir)
                item = {
                    "mask": mask_url,
                    "speed": float(vals.get("speeduv", 4.5)),
                    "strength": float(vals.get("strength", 0.38)),
                    "scale": float(vals.get("scale", 0.5)),
                    "phase": float(vals.get("phase", 0.0))
                }
                if scene_cfg["foliage1"] is None:
                    scene_cfg["foliage1"] = item
                else:
                    scene_cfg["foliage2"] = item
            elif "depthparallax" in efile and len(texs) > 1 and texs[1]:
                scene_cfg["depthTex"] = decode_tex_to_png(unpacked_dir / "materials" / f"{texs[1]}.tex", unpacked_dir)
            elif "shine" in efile and len(texs) > 1 and texs[1]:
                mask_url = decode_tex_to_png(unpacked_dir / "materials" / f"{texs[1]}.tex", unpacked_dir)
                scene_cfg["shine"] = {"mask": mask_url}

    # Сохраняем конфигурацию и копируем чистые шаблоны scene.html и scene.js
    cfg_js = "window.SCENE_CONFIG = " + json.dumps(scene_cfg, ensure_ascii=False, indent=2) + ";\n"
    (unpacked_dir / "scene_config.js").write_text(cfg_js, encoding="utf-8")

    modules_dir = Path(__file__).resolve().parent
    shutil.copy2(modules_dir / "scene.html", unpacked_dir / "index.html")
    shutil.copy2(modules_dir / "scene.js", unpacked_dir / "scene.js")
    return unpacked_dir / "index.html"


def main():
    if len(sys.argv) < 2:
        print("Usage: python we_parser.py <wallpaper_dir>", file=sys.stderr)
        sys.exit(1)

    wp_dir = Path(sys.argv[1]).resolve()
    pkg_file = wp_dir / "scene.pkg"
    unpacked_dir = wp_dir / "_unpacked"

    if not pkg_file.exists():
        print("ERROR: scene.pkg not found", file=sys.stderr)
        sys.exit(1)

    if unpacked_dir.exists():
        shutil.rmtree(unpacked_dir)
    unpacked_dir.mkdir(parents=True, exist_ok=True)

    unpack_pkg(pkg_file, unpacked_dir)
    html_path = build_scene_html(unpacked_dir)
    print(str(html_path))


if __name__ == "__main__":
    main()
