#!/usr/bin/env python3
"""Generate crisp 1-bit bitmap Chinese, ASCII, and big timer digit fonts for FlipTimer."""
import os
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    print("Pillow not installed. Run: pip install pillow")
    sys.exit(1)

ZH_FONT_CANDIDATES = [
    r"C:\Windows\Fonts\msyhbd.ttc",   # Microsoft YaHei Bold
    r"C:\Windows\Fonts\msyh.ttc",     # Microsoft YaHei
    r"C:\Windows\Fonts\simhei.ttf",   # SimHei
    r"C:\Windows\Fonts\Dengb.ttf",    # DengXian Bold
    r"C:\Windows\Fonts\simsun.ttc",   # SimSun
]

DIN_FONT_CANDIDATES = [
    (r"C:\Windows\Fonts\bahnschrift.ttf", "Bold"),   # DIN industrial (Win 10/11)
    (r"C:\Windows\Fonts\segoeuib.ttf", None),
    (r"C:\Windows\Fonts\arialbd.ttf", None),
    (r"C:\Windows\Fonts\msyhbd.ttc", None),
]

SERIF_FONT_CANDIDATES = [
    (r"C:\Windows\Fonts\timesbd.ttf", None),         # Lining serif digits (aligned baseline)
    (r"C:\Windows\Fonts\georgiab.ttf", None),
    (r"C:\Windows\Fonts\simsun.ttc", None),
    (r"C:\Windows\Fonts\msyhbd.ttc", None),
]

ASCII_CHARS = "".join(chr(c) for c in range(0x20, 0x7F))
DIGIT_CHARS = "0123456789"


def find_first(candidates):
    for item in candidates:
        if isinstance(item, tuple):
            path, variation = item
        else:
            path, variation = item, None
        if os.path.exists(path):
            return path, variation
    raise FileNotFoundError(f"No font found among: {candidates}")


def load_font(path, px_size, variation=None):
    font = ImageFont.truetype(path, px_size)
    if variation:
        try:
            font.set_variation_by_name(variation)
        except Exception:
            pass
    return font


def render_font(font, var_name, chars, fixed_digits=False, threshold=120):
    ascent, descent = font.getmetrics()
    line_height = ascent + descent

    unique_cps = sorted({ord(ch) for ch in chars})
    raw_items = []
    max_digit_adv = 0
    min_top = 10**6
    max_bot = -10**6

    for cp in unique_cps:
        ch = chr(cp)
        bbox = font.getbbox(ch)
        adv = max(1, int(round(font.getlength(ch))))
        if ch == " " or bbox is None:
            raw_items.append((cp, None, 0, 0, adv))
            continue
        if fixed_digits and ch in DIGIT_CHARS:
            max_digit_adv = max(max_digit_adv, adv, bbox[2] - bbox[0])
            min_top = min(min_top, bbox[1])
            max_bot = max(max_bot, bbox[3])
        raw_items.append((cp, bbox, 0, 0, adv))

    if fixed_digits and min_top < max_bot:
        # Tight vertical height for giant digits so centering is exact.
        line_height = max_bot - min_top
        y_shift = -min_top
    else:
        y_shift = 0

    bitmap = bytearray()
    glyphs = []

    for cp, bbox, _, _, adv in raw_items:
        ch = chr(cp)
        if bbox is None:
            glyphs.append((cp, 0, 0, 0, 0, adv, 0))
            continue

        x0, y0, x1, y1 = bbox
        w = max(1, x1 - x0)
        h = max(1, y1 - y0)
        img = Image.new("L", (w, h), 0)
        draw = ImageDraw.Draw(img)
        draw.text((-x0, -y0), ch, fill=255, font=font)

        stride = (w + 7) // 8
        offset = len(bitmap)
        pixels = img.load()
        for row in range(h):
            for bx in range(stride):
                byte = 0
                for bit in range(8):
                    col = bx * 8 + bit
                    if col < w and pixels[col, row] >= threshold:
                        byte |= 1 << (7 - bit)
                bitmap.append(byte)

        if fixed_digits and ch in DIGIT_CHARS:
            cell_adv = max_digit_adv
            # Center glyph horizontally inside fixed digit cell to prevent jitter.
            ox = (cell_adv - w) // 2
            oy = y0 + y_shift
        else:
            cell_adv = adv
            ox = x0
            oy = y0 + y_shift

        glyphs.append((cp, w, h, ox, oy, cell_adv, offset))

    return var_name, line_height, glyphs, bytes(bitmap)


def format_bytes(data, per_line=16):
    lines = []
    for i in range(0, len(data), per_line):
        chunk = ", ".join(f"0x{b:02X}" for b in data[i : i + per_line])
        lines.append(f"    {chunk},")
    return "\n".join(lines)


def main():
    zh_path, zh_var = find_first(ZH_FONT_CANDIDATES)
    din_path, din_var = find_first(DIN_FONT_CANDIDATES)
    serif_path, serif_var = find_first(SERIF_FONT_CANDIDATES)

    print(f"ZH font   : {zh_path}")
    print(f"DIN font  : {din_path} ({din_var or 'default'})")
    print(f"SERIF font: {serif_path} ({serif_var or 'default'})")

    specs = [
        ("kZhFont36", load_font(zh_path, 36, zh_var), "专注休息冲煮拉伸用餐会议", False),
        ("kZhFont56", load_font(zh_path, 56, zh_var), "时间到!", False),
        (
            "kZhFont22",
            load_font(zh_path, 22, zh_var),
            ASCII_CHARS
            + "°·±！：；，。、「」（）"
            + "专注休息冲煮拉伸用餐会议"
            + "待机计时中已暂停时间到静音"
            + "轻触屏幕或按停止设分开始长切模式上下键调翻转身换默认温湿"
            + "页极简衬线"
            + "使用帮助纯离线自动个面中央短键归零可响铃场景点左上名含调整记忆皮肤置顶部进入不再启用关闭"
            + "旋转方向对应的倒断电当前器显示新重"
            + "音收尾完成次第累一反仅清画",
            False,
        ),
        ("kDigitDin", load_font(din_path, 196, din_var), DIGIT_CHARS, True),
        ("kDigitSerif", load_font(serif_path, 200, serif_var), DIGIT_CHARS, True),
    ]

    out_path = os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
        "main",
        "ft_zh_font.h",
    )
    parts = [
        "#pragma once",
        "// Auto-generated by tools/gen_zh_font.py",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "struct ZhGlyph {",
        "    uint32_t codepoint;",
        "    uint8_t width;",
        "    uint8_t height;",
        "    int16_t offset_x;",
        "    int16_t offset_y;",
        "    uint8_t advance;",
        "    uint32_t data_offset;",
        "};",
        "",
        "struct ZhFont {",
        "    uint8_t line_height;",
        "    const ZhGlyph *glyphs;",
        "    size_t count;",
        "    const uint8_t *bitmap;",
        "};",
        "",
    ]

    total_bytes = 0
    for var_name, font_obj, chars, fixed in specs:
        name, line_h, glyphs, bmp = render_font(font_obj, var_name, chars, fixed_digits=fixed)
        total_bytes += len(bmp)
        parts.append(f"inline const uint8_t {name}_bitmap[] = {{")
        parts.append(format_bytes(bmp) if bmp else "    0x00,")
        parts.append("};")
        parts.append(f"inline const ZhGlyph {name}_glyphs[] = {{")
        for cp, w, h, ox, oy, adv, off in glyphs:
            parts.append(f"    {{0x{cp:04X}, {w}, {h}, {ox}, {oy}, {adv}, {off}}},")
        parts.append("};")
        parts.append(
            f"inline const ZhFont {name} = {{{line_h}, {name}_glyphs, {len(glyphs)}, {name}_bitmap}};"
        )
        parts.append("")
        print(f"  {name}: {len(glyphs)} glyphs, {len(bmp)} bytes bitmap, line_h={line_h}")

    with open(out_path, "w", encoding="utf-8") as f:
        f.write("\n".join(parts))

    print(f"Generated: {out_path} (total bitmap: {total_bytes} bytes)")


if __name__ == "__main__":
    main()
