#include "ft_ui.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "canvas.h"
#include "ft_zh_font.h"

namespace {

constexpr int kPhysW = 800;
constexpr int kPhysH = 480;

const char *const kPresetNames[kFtPresetCount] = {
    "专注",
    "休息",
    "冲煮",
    "拉伸",
    "用餐",
    "会议",
};

const char *const kPresetTags[kFtPresetCount] = {
    "FOCUS",
    "BREAK",
    "BREW",
    "STRETCH",
    "MEAL",
    "MEETING",
};

const char *const kStyleNames[kFtStyleCount] = {
    "翻页",
    "极简",
    "衬线",
};

uint32_t next_utf8_codepoint(const char *&p)
{
    const uint8_t c0 = static_cast<uint8_t>(*p);
    if (c0 == 0) return 0;
    if ((c0 & 0x80U) == 0) {
        ++p;
        return c0;
    }
    if ((c0 & 0xE0U) == 0xC0U && p[1] != '\0') {
        const uint32_t cp = ((c0 & 0x1FU) << 6) | (static_cast<uint8_t>(p[1]) & 0x3FU);
        p += 2;
        return cp;
    }
    if ((c0 & 0xF0U) == 0xE0U && p[1] != '\0' && p[2] != '\0') {
        const uint32_t cp = ((c0 & 0x0FU) << 12) |
                            ((static_cast<uint8_t>(p[1]) & 0x3FU) << 6) |
                            (static_cast<uint8_t>(p[2]) & 0x3FU);
        p += 3;
        return cp;
    }
    if ((c0 & 0xF8U) == 0xF0U && p[1] != '\0' && p[2] != '\0' && p[3] != '\0') {
        const uint32_t cp = ((c0 & 0x07U) << 18) |
                            ((static_cast<uint8_t>(p[1]) & 0x3FU) << 12) |
                            ((static_cast<uint8_t>(p[2]) & 0x3FU) << 6) |
                            (static_cast<uint8_t>(p[3]) & 0x3FU);
        p += 4;
        return cp;
    }
    ++p;
    return '?';
}

const ZhGlyph *find_glyph(const ZhFont &font, uint32_t cp)
{
    size_t lo = 0;
    size_t hi = font.count;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const uint32_t mcp = font.glyphs[mid].codepoint;
        if (mcp == cp) return &font.glyphs[mid];
        if (mcp < cp) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return nullptr;
}

struct RotatedCanvas {
    Canvas &raw;
    FtOrientation ori;
    int width;
    int height;

    RotatedCanvas(Canvas &c, FtOrientation o)
        : raw(c),
          ori(o),
          width((o == FtOrientation::Deg90 || o == FtOrientation::Deg270) ? kPhysH : kPhysW),
          height((o == FtOrientation::Deg90 || o == FtOrientation::Deg270) ? kPhysW : kPhysH)
    {
    }

    void map_point(int lx, int ly, int &px, int &py) const
    {
        switch (ori) {
        // Hardware-verified upright mapping for all 4 orientations!
        case FtOrientation::Deg90:
            px = ly;
            py = (kPhysH - 1) - lx;
            break;
        case FtOrientation::Deg180:
            px = (kPhysW - 1) - lx;
            py = (kPhysH - 1) - ly;
            break;
        case FtOrientation::Deg270:
            px = (kPhysW - 1) - ly;
            py = lx;
            break;
        case FtOrientation::Deg0:
        default:
            px = lx;
            py = ly;
            break;
        }
    }

    void pixel(int lx, int ly, GrayLevel color = GrayLevel::Black)
    {
        int px = 0;
        int py = 0;
        map_point(lx, ly, px, py);
        raw.draw_pixel(px, py, color);
    }

    void fill_rect(int x, int y, int w, int h, GrayLevel color = GrayLevel::Black)
    {
        if (w <= 0 || h <= 0) return;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        map_point(x, y, x0, y0);
        map_point(x + w - 1, y + h - 1, x1, y1);
        const int rx = std::min(x0, x1);
        const int ry = std::min(y0, y1);
        const int rw = std::abs(x1 - x0) + 1;
        const int rh = std::abs(y1 - y0) + 1;
        raw.fill_rect(rx, ry, rw, rh, color);
    }

    void draw_rect(int x, int y, int w, int h, int thickness = 2, GrayLevel color = GrayLevel::Black)
    {
        fill_rect(x, y, w, thickness, color);
        fill_rect(x, y + h - thickness, w, thickness, color);
        fill_rect(x, y, thickness, h, color);
        fill_rect(x + w - thickness, y, thickness, h, color);
    }

    void fill_rounded_rect(int x, int y, int w, int h, int r, GrayLevel color = GrayLevel::Black)
    {
        if (r <= 0 || w <= 2 * r || h <= 2 * r) {
            fill_rect(x, y, w, h, color);
            return;
        }
        fill_rect(x + r, y, w - 2 * r, h, color);
        fill_rect(x, y + r, r, h - 2 * r, color);
        fill_rect(x + w - r, y + r, r, h - 2 * r, color);
        for (int dy = 0; dy < r; ++dy) {
            for (int dx = 0; dx < r; ++dx) {
                const int dist_x = r - dx - 1;
                const int dist_y = r - dy - 1;
                if (dist_x * dist_x + dist_y * dist_y <= r * r) {
                    pixel(x + dx, y + dy, color);
                    pixel(x + w - 1 - dx, y + dy, color);
                    pixel(x + dx, y + h - 1 - dy, color);
                    pixel(x + w - 1 - dx, y + h - 1 - dy, color);
                }
            }
        }
    }

    void fill_circle(int cx, int cy, int r, GrayLevel color = GrayLevel::Black)
    {
        const int r2 = r * r;
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dy * dy <= r2) {
                    pixel(cx + dx, cy + dy, color);
                }
            }
        }
    }

    int text_width(const char *utf8, const ZhFont &font, int extra_gap = 0) const
    {
        if (!utf8 || utf8[0] == '\0') return 0;
        int total = 0;
        int count = 0;
        const char *p = utf8;
        while (*p != '\0') {
            const uint32_t cp = next_utf8_codepoint(p);
            const ZhGlyph *g = find_glyph(font, cp);
            total += (g != nullptr) ? g->advance : (font.line_height / 2);
            ++count;
        }
        if (count > 1) {
            total += (count - 1) * extra_gap;
        }
        return total;
    }

    void draw_text(int x, int y, const char *utf8, const ZhFont &font,
                   GrayLevel color = GrayLevel::Black, int extra_gap = 0)
    {
        if (!utf8) return;
        int cursor_x = x;
        const char *p = utf8;
        while (*p != '\0') {
            const uint32_t cp = next_utf8_codepoint(p);
            const ZhGlyph *g = find_glyph(font, cp);
            if (g == nullptr) {
                cursor_x += font.line_height / 2 + extra_gap;
                continue;
            }
            if (g->width > 0 && g->height > 0) {
                const uint32_t stride = (g->width + 7U) / 8U;
                const uint8_t *src = font.bitmap + g->data_offset;
                const int gx = cursor_x + g->offset_x;
                const int gy = y + g->offset_y;
                for (uint8_t row = 0; row < g->height; ++row) {
                    const uint8_t *rptr = src + row * stride;
                    for (uint8_t col = 0; col < g->width; ++col) {
                        if ((rptr[col >> 3] & (1U << (7U - (col & 7U)))) != 0U) {
                            pixel(gx + col, gy + row, color);
                        }
                    }
                }
            }
            cursor_x += g->advance + extra_gap;
        }
    }

    void draw_text_centered(int cx, int y, const char *utf8, const ZhFont &font,
                            GrayLevel color = GrayLevel::Black, int extra_gap = 0)
    {
        draw_text(cx - text_width(utf8, font, extra_gap) / 2, y, utf8, font, color, extra_gap);
    }

    void draw_text_vcentered_in_box(int bx, int by, int bw, int bh, const char *utf8,
                                    const ZhFont &font, GrayLevel color, int extra_gap = 0)
    {
        const int ty = by + (bh - font.line_height) / 2;
        draw_text_centered(bx + bw / 2, ty, utf8, font, color, extra_gap);
    }
};

void unmap_phys_to_logical(FtOrientation ori, uint16_t px, uint16_t py, int &lx, int &ly)
{
    switch (ori) {
    case FtOrientation::Deg90:
        lx = (kPhysH - 1) - py;
        ly = px;
        break;
    case FtOrientation::Deg180:
        lx = (kPhysW - 1) - px;
        ly = (kPhysH - 1) - py;
        break;
    case FtOrientation::Deg270:
        lx = py;
        ly = (kPhysW - 1) - px;
        break;
    case FtOrientation::Deg0:
    default:
        lx = px;
        ly = py;
        break;
    }
}

void draw_line(RotatedCanvas &rc, int x0, int y0, int x1, int y1, GrayLevel color = GrayLevel::Black)
{
    int dx = std::abs(x1 - x0);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -std::abs(y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    while (true) {
        rc.pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void draw_circle_outline(RotatedCanvas &rc, int cx, int cy, int r, int thickness, GrayLevel color)
{
    const int ro2 = r * r;
    const int ri = std::max(0, r - thickness);
    const int ri2 = ri * ri;
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            const int d2 = dx * dx + dy * dy;
            if (d2 <= ro2 && d2 >= ri2) {
                rc.pixel(cx + dx, cy + dy, color);
            }
        }
    }
}

// Minimalist crisp geometric icons for all 6 scenarios (centered around cx, cy)
void draw_mode_icon(RotatedCanvas &rc, uint8_t preset_id, int cx, int cy, GrayLevel fg, GrayLevel bg)
{
    switch (preset_id) {
    case PRESET_FOCUS:
        // Target / stopwatch focus ring
        draw_circle_outline(rc, cx, cy, 11, 2, fg);
        draw_circle_outline(rc, cx, cy, 6, 2, fg);
        rc.fill_circle(cx, cy, 2, fg);
        break;
    case PRESET_BREAK:
        // Crescent moon
        rc.fill_circle(cx, cy, 10, fg);
        rc.fill_circle(cx + 5, cy - 3, 9, bg);
        break;
    case PRESET_BREW:
        // Coffee/tea cup with steam wisps
        rc.fill_rounded_rect(cx - 8, cy - 2, 14, 11, 3, fg);
        draw_circle_outline(rc, cx + 6, cy + 3, 4, 2, fg);
        rc.fill_rect(cx - 10, cy + 10, 18, 2, fg);
        draw_line(rc, cx - 4, cy - 5, cx - 2, cy - 10, fg);
        draw_line(rc, cx + 2, cy - 5, cx + 4, cy - 10, fg);
        break;
    case PRESET_STRETCH:
        // Up/down stretch chevron arrows
        draw_line(rc, cx, cy - 10, cx, cy + 10, fg);
        draw_line(rc, cx + 1, cy - 10, cx + 1, cy + 10, fg);
        draw_line(rc, cx - 6, cy - 4, cx, cy - 10, fg);
        draw_line(rc, cx + 6, cy - 4, cx + 1, cy - 10, fg);
        draw_line(rc, cx - 6, cy + 4, cx, cy + 10, fg);
        draw_line(rc, cx + 6, cy + 4, cx + 1, cy + 10, fg);
        break;
    case PRESET_MEAL:
        // Minimalist bowl + chopsticks
        rc.fill_circle(cx, cy + 1, 10, fg);
        rc.fill_rect(cx - 11, cy - 10, 22, 11, bg);
        rc.fill_rect(cx - 10, cy, 20, 2, fg);
        draw_line(rc, cx - 7, cy - 3, cx + 8, cy - 10, fg);
        draw_line(rc, cx - 2, cy - 3, cx + 10, cy - 7, fg);
        break;
    case PRESET_MEETING:
    default:
        // Speech bubble
        rc.fill_rounded_rect(cx - 11, cy - 9, 22, 15, 4, fg);
        rc.fill_rect(cx - 6, cy + 5, 4, 4, fg);
        rc.fill_rect(cx - 4, cy + 8, 2, 2, fg);
        rc.fill_rect(cx - 7, cy - 3, 14, 2, bg);
        rc.fill_rect(cx - 7, cy + 1, 9, 2, bg);
        break;
    }
}

void draw_battery(RotatedCanvas &rc, int x, int y, bool valid, int pct)
{
    const int bw = 42;
    const int bh = 22;
    rc.draw_rect(x, y, bw, bh, 2, GrayLevel::Black);
    rc.fill_rect(x + bw, y + 6, 4, 10, GrayLevel::Black);
    if (valid) {
        const int inner_max = bw - 8;
        const int clamped_pct = std::clamp(pct, 0, 100);
        const int fill_w = (clamped_pct * inner_max) / 100;
        if (fill_w > 0) {
            rc.fill_rect(x + 4, y + 4, fill_w, bh - 8, GrayLevel::Black);
        }
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d%%", clamped_pct);
        const int tw = rc.text_width(buf, kZhFont22);
        const int tx = x - tw - 8;
        rc.draw_text(tx, y + (bh - kZhFont22.line_height) / 2, buf, kZhFont22, GrayLevel::Black);
        if (clamped_pct <= 15) {
            // Crisp low-battery warning badge '!'
            rc.fill_rounded_rect(tx - 22, y + 1, 18, 20, 4, GrayLevel::Black);
            rc.draw_text_vcentered_in_box(tx - 22, y + 1, 18, 20, "!", kZhFont22, GrayLevel::White);
        }
    }
}

const char *run_state_label(const FtUiState &s)
{
    switch (s.run_state) {
    case FtRunState::Running:
        return (s.remaining_sec <= 60U) ? "收尾中" : "计时中";
    case FtRunState::Paused: return "已暂停";
    case FtRunState::Done: return "时间到";
    case FtRunState::Idle:
    default: return "待机";
    }
}

// 1-bit stipple halftone progress bar + Swiss-watch 25/50/75% ticks
void draw_progress_bar(RotatedCanvas &rc, int x, int y, int w, int h,
                       uint32_t remaining, uint32_t total, bool final_minute)
{
    const int border = final_minute ? 4 : 3;
    rc.draw_rect(x, y, w, h, border, GrayLevel::Black);

    const int ix = x + border + 2;
    const int iy = y + border + 2;
    const int iw = w - (border + 2) * 2;
    const int ih = h - (border + 2) * 2;
    if (iw <= 0 || ih <= 0) return;

    const uint32_t elapsed = (total == 0 || remaining >= total) ? 0 : (total - remaining);
    const int fill_w = (total == 0) ? 0
                                    : static_cast<int>((static_cast<uint64_t>(elapsed) * iw) / total);

    // Solid black elapsed area
    if (fill_w > 0) {
        rc.fill_rect(ix, iy, fill_w, ih, GrayLevel::Black);
    }
    // Crisp halftone stipple dots in remaining area (magazine print pseudo-gray!)
    for (int py = iy; py < iy + ih; py += 2) {
        const int x_shift = ((py - iy) & 2) ? 2 : 0;
        for (int px = ix + fill_w + x_shift; px < ix + iw; px += 4) {
            rc.pixel(px, py, GrayLevel::Black);
        }
    }

    // Subtle 25% / 50% / 75% tick marks below the bar
    for (int q = 1; q <= 3; ++q) {
        const int tx = x + (w * q) / 4;
        rc.fill_rect(tx, y + h + 2, 2, (q == 2) ? 8 : 5, GrayLevel::Black);
    }
}

// --- 3 Switchable Hero Clock Renderers ---

void draw_flip_card(RotatedCanvas &rc, int x, int y, int w, int h, const char *num_str)
{
    rc.fill_rounded_rect(x, y, w, h, 22, GrayLevel::Black);
    // Subtle corner hinge notches & crisp center flip seam
    const int mid_y = y + h / 2;
    const int gap = (std::strlen(num_str) >= 3) ? -2 : 4;
    rc.draw_text_vcentered_in_box(x, y, w, h, num_str, kDigitDin, GrayLevel::White, gap);
    // Draw clean white horizontal flip crease over the card
    rc.fill_rect(x + 4, mid_y - 2, w - 8, 4, GrayLevel::White);
    // Side hinge pins (classic retro flip-clock detail)
    rc.fill_rect(x, mid_y - 10, 6, 20, GrayLevel::White);
    rc.fill_rect(x + w - 6, mid_y - 10, 6, 20, GrayLevel::White);
}

void draw_hero_landscape(RotatedCanvas &rc, const FtUiState &s)
{
    const uint32_t mins = s.remaining_sec / 60U;
    const uint32_t secs = s.remaining_sec % 60U;
    char min_buf[16];
    char sec_buf[16];
    std::snprintf(min_buf, sizeof(min_buf), "%02lu", static_cast<unsigned long>(mins));
    std::snprintf(sec_buf, sizeof(sec_buf), "%02lu", static_cast<unsigned long>(secs));

    if (s.clock_style == STYLE_FLIP_CARD) {
        const int card_w = (mins >= 100U) ? 332 : 306;
        const int card_h = 224;
        const int mid_gap = 44;
        const int total_w = card_w * 2 + mid_gap;
        const int left_x = 400 - total_w / 2;
        const int top_y = 108;
        draw_flip_card(rc, left_x, top_y, card_w, card_h, min_buf);
        draw_flip_card(rc, left_x + card_w + mid_gap, top_y, card_w, card_h, sec_buf);
        rc.fill_circle(400, top_y + card_h / 3, 9, GrayLevel::Black);
        rc.fill_circle(400, top_y + (card_h * 2) / 3, 9, GrayLevel::Black);
        return;
    }

    const ZhFont &font = (s.clock_style == STYLE_SERIF) ? kDigitSerif : kDigitDin;
    const int dgap = (s.clock_style == STYLE_SERIF) ? 2 : 6;
    const int colon_gap = 58;
    const int mw = rc.text_width(min_buf, font, dgap);
    const int sw = rc.text_width(sec_buf, font, dgap);
    const int total_w = mw + colon_gap + sw;
    const int start_x = 400 - total_w / 2;
    const int y = 220 - font.line_height / 2;

    rc.draw_text(start_x, y, min_buf, font, GrayLevel::Black, dgap);
    const int cx = start_x + mw + colon_gap / 2;
    const int cy_top = 220 - font.line_height / 5;
    const int cy_bot = 220 + font.line_height / 5;
    if (s.clock_style == STYLE_SERIF) {
        rc.fill_circle(cx, cy_top, 11, GrayLevel::Black);
        rc.fill_circle(cx, cy_bot, 11, GrayLevel::Black);
    } else {
        rc.fill_rect(cx - 10, cy_top - 10, 20, 20, GrayLevel::Black);
        rc.fill_rect(cx - 10, cy_bot - 10, 20, 20, GrayLevel::Black);
    }
    rc.draw_text(start_x + mw + colon_gap, y, sec_buf, font, GrayLevel::Black, dgap);
}

void draw_hero_portrait(RotatedCanvas &rc, const FtUiState &s)
{
    const uint32_t mins = s.remaining_sec / 60U;
    const uint32_t secs = s.remaining_sec % 60U;
    char min_buf[16];
    char sec_buf[16];
    std::snprintf(min_buf, sizeof(min_buf), "%02lu", static_cast<unsigned long>(mins));
    std::snprintf(sec_buf, sizeof(sec_buf), "%02lu", static_cast<unsigned long>(secs));

    if (s.clock_style == STYLE_FLIP_CARD) {
        const int card_w = 340;
        const int card_h = 220;
        const int left_x = 240 - card_w / 2;
        draw_flip_card(rc, left_x, 180, card_w, card_h, min_buf);
        draw_flip_card(rc, left_x, 428, card_w, card_h, sec_buf);
        return;
    }

    const ZhFont &font = (s.clock_style == STYLE_SERIF) ? kDigitSerif : kDigitDin;
    const int dgap = (s.clock_style == STYLE_SERIF) ? 4 : 8;
    rc.draw_text_vcentered_in_box(20, 178, 440, 210, min_buf, font, GrayLevel::Black, dgap);
    // Subtle minimalist divider between minutes and seconds
    rc.fill_rect(120, 412, 96, 4, GrayLevel::Black);
    rc.fill_circle(240, 414, 5, GrayLevel::Black);
    rc.fill_rect(264, 412, 96, 4, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(20, 434, 440, 210, sec_buf, font, GrayLevel::Black, dgap);
}

void render_landscape(RotatedCanvas &rc, const FtUiState &s)
{
    const bool final_min = (s.run_state == FtRunState::Running && s.remaining_sec <= 60U);

    // --- Top Bar (y = 0..86) ---
    const char *mode_name = ft_preset_name(s.preset_id);
    const int mode_tw = rc.text_width(mode_name, kZhFont36);
    const int pill_w = std::max(168, mode_tw + 74);
    rc.fill_rounded_rect(28, 16, pill_w, 58, 12, GrayLevel::Black);
    draw_mode_icon(rc, s.preset_id, 54, 45, GrayLevel::White, GrayLevel::Black);
    rc.draw_text(78, 16 + (58 - kZhFont36.line_height) / 2, mode_name, kZhFont36, GrayLevel::White);

    // State badge (highlights boldly during final 60 seconds!)
    const char *st_txt = run_state_label(s);
    const int st_w = std::max(90, rc.text_width(st_txt, kZhFont22) + 26);
    const int st_x = 212;
    if (s.run_state == FtRunState::Running || s.run_state == FtRunState::Done) {
        if (final_min) {
            rc.draw_rect(st_x - 3, 21, st_w + 6, 48, 2, GrayLevel::Black);
        }
        rc.fill_rounded_rect(st_x, 24, st_w, 42, 10, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(st_x, 24, st_w, 42, st_txt, kZhFont22, GrayLevel::White);
    } else {
        rc.draw_rect(st_x, 24, st_w, 42, 2, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(st_x, 24, st_w, 42, st_txt, kZhFont22, GrayLevel::Black);
    }

    // Style skin badge (tappable anytime!)
    const char *style_txt = ft_style_name(s.clock_style);
    const int sk_w = std::max(74, rc.text_width(style_txt, kZhFont22) + 22);
    const int sk_x = 322;
    rc.draw_rect(sk_x, 24, sk_w, 42, 2, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(sk_x, 24, sk_w, 42, style_txt, kZhFont22, GrayLevel::Black);

    // Mute toggle badge '音' / '静'
    const int mx = 412;
    if (s.muted) {
        rc.fill_rounded_rect(mx, 24, 42, 42, 8, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(mx, 24, 42, 42, "静", kZhFont22, GrayLevel::White);
    } else {
        rc.draw_rect(mx, 24, 42, 42, 2, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(mx, 24, 42, 42, "音", kZhFont22, GrayLevel::Black);
    }

    // Global invert toggle badge '反'
    const int ix = 466;
    if (s.inverted) {
        rc.fill_rounded_rect(ix, 24, 42, 42, 8, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(ix, 24, 42, 42, "反", kZhFont22, GrayLevel::White);
    } else {
        rc.draw_rect(ix, 24, 42, 42, 2, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(ix, 24, 42, 42, "反", kZhFont22, GrayLevel::Black);
    }

    // Help icon badge '?'
    const int hx = 520;
    rc.draw_rect(hx, 24, 42, 42, 2, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(hx, 24, 42, 42, "?", kZhFont22, GrayLevel::Black);

    draw_battery(rc, 728, 34, s.battery_valid, s.battery_pct);
    rc.fill_rect(28, 86, 744, 3, GrayLevel::Black);

    // --- Center Hero ---
    if (s.run_state == FtRunState::Done) {
        rc.fill_rounded_rect(60, 114, 680, 218, 18, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(60, 130, 680, 46, mode_name, kZhFont36, GrayLevel::White);
        rc.draw_text_vcentered_in_box(60, 180, 680, 82, "时间到!", kZhFont56, GrayLevel::White);
        char done_sub[64];
        std::snprintf(done_sub, sizeof(done_sub), "已完成第 %lu 次  轻触屏幕或按OK停止",
                      static_cast<unsigned long>(s.completed_count));
        rc.draw_text_centered(400, 280, done_sub, kZhFont22, GrayLevel::White);
    } else {
        draw_hero_landscape(rc, s);
    }

    // --- Progress Bar ---
    draw_progress_bar(rc, 28, 354, 650, 34, s.remaining_sec, s.total_sec, final_min);
    const uint32_t pct = (s.total_sec == 0) ? 0 :
                         ((s.total_sec - std::min(s.remaining_sec, s.total_sec)) * 100U) / s.total_sec;
    char pct_buf[24];
    std::snprintf(pct_buf, sizeof(pct_buf), "%lu%%", static_cast<unsigned long>(pct));
    rc.draw_text(696, 354 + (34 - kZhFont22.line_height) / 2, pct_buf, kZhFont22, GrayLevel::Black);

    // --- Footer ---
    rc.fill_rect(28, 412, 744, 2, GrayLevel::Black);
    const int fy = 420 + (48 - kZhFont22.line_height) / 2;
    char left_info[72];
    if (s.env_valid) {
        std::snprintf(left_info, sizeof(left_info), "温 %.1f°C  湿 %.0f%%  已完成%lu次",
                      static_cast<double>(s.temperature_c),
                      static_cast<double>(s.humidity_pct),
                      static_cast<unsigned long>(s.completed_count));
    } else {
        std::snprintf(left_info, sizeof(left_info), "已完成 %lu 次 (%lu分)",
                      static_cast<unsigned long>(s.completed_count),
                      static_cast<unsigned long>(s.completed_minutes));
    }
    rc.draw_text(30, fy, left_info, kZhFont22, GrayLevel::Black);

    char hint[80];
    std::snprintf(hint, sizeof(hint), "设%u分  轻触开始/暂停  长按OK切模式",
                  static_cast<unsigned>(s.preset_minutes));
    rc.draw_text(770 - rc.text_width(hint, kZhFont22), fy, hint, kZhFont22, GrayLevel::Black);
}

void render_portrait(RotatedCanvas &rc, const FtUiState &s)
{
    const bool final_min = (s.run_state == FtRunState::Running && s.remaining_sec <= 60U);

    // --- Top Bar (480 wide) ---
    const char *mode_name = ft_preset_name(s.preset_id);
    const int pill_w = std::max(162, rc.text_width(mode_name, kZhFont36) + 68);
    rc.fill_rounded_rect(22, 20, pill_w, 58, 12, GrayLevel::Black);
    draw_mode_icon(rc, s.preset_id, 46, 49, GrayLevel::White, GrayLevel::Black);
    rc.draw_text(70, 20 + (58 - kZhFont36.line_height) / 2, mode_name, kZhFont36, GrayLevel::White);

    // Style skin badge right next to mode pill
    const char *style_txt = ft_style_name(s.clock_style);
    const int sk_w = std::max(72, rc.text_width(style_txt, kZhFont22) + 20);
    const int sk_x = 22 + pill_w + 12;
    rc.draw_rect(sk_x, 28, sk_w, 42, 2, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(sk_x, 28, sk_w, 42, style_txt, kZhFont22, GrayLevel::Black);

    draw_battery(rc, 408, 38, s.battery_valid, s.battery_pct);
    rc.fill_rect(22, 92, 436, 3, GrayLevel::Black);

    // --- Sub-header: state + mute + '?' + env ---
    const char *st_txt = run_state_label(s);
    const int st_w = std::max(88, rc.text_width(st_txt, kZhFont22) + 24);
    if (s.run_state == FtRunState::Running || s.run_state == FtRunState::Done) {
        if (final_min) {
            rc.draw_rect(19, 107, st_w + 6, 46, 2, GrayLevel::Black);
        }
        rc.fill_rounded_rect(22, 110, st_w, 40, 8, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(22, 110, st_w, 40, st_txt, kZhFont22, GrayLevel::White);
    } else {
        rc.draw_rect(22, 110, st_w, 40, 2, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(22, 110, st_w, 40, st_txt, kZhFont22, GrayLevel::Black);
    }

    const int mx = 22 + st_w + 10;
    if (s.muted) {
        rc.fill_rounded_rect(mx, 110, 40, 40, 8, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(mx, 110, 40, 40, "静", kZhFont22, GrayLevel::White);
    } else {
        rc.draw_rect(mx, 110, 40, 40, 2, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(mx, 110, 40, 40, "音", kZhFont22, GrayLevel::Black);
    }

    const int ix = mx + 48;
    if (s.inverted) {
        rc.fill_rounded_rect(ix, 110, 40, 40, 8, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(ix, 110, 40, 40, "反", kZhFont22, GrayLevel::White);
    } else {
        rc.draw_rect(ix, 110, 40, 40, 2, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(ix, 110, 40, 40, "反", kZhFont22, GrayLevel::Black);
    }

    const int hx = ix + 48;
    rc.draw_rect(hx, 110, 40, 40, 2, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(hx, 110, 40, 40, "?", kZhFont22, GrayLevel::Black);

    if (s.env_valid) {
        char env[48];
        std::snprintf(env, sizeof(env), "温%.1f°C 湿%.0f%%",
                      static_cast<double>(s.temperature_c),
                      static_cast<double>(s.humidity_pct));
        rc.draw_text(456 - rc.text_width(env, kZhFont22),
                     110 + (40 - kZhFont22.line_height) / 2,
                     env, kZhFont22, GrayLevel::Black);
    }

    // --- Center Hero ---
    if (s.run_state == FtRunState::Done) {
        rc.fill_rounded_rect(26, 218, 428, 312, 18, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(26, 248, 428, 52, mode_name, kZhFont36, GrayLevel::White);
        rc.draw_text_vcentered_in_box(26, 308, 428, 92, "时间到!", kZhFont56, GrayLevel::White);
        char done_sub[64];
        std::snprintf(done_sub, sizeof(done_sub), "已完成第 %lu 次 · 轻触或按OK停止",
                      static_cast<unsigned long>(s.completed_count));
        rc.draw_text_centered(240, 430, done_sub, kZhFont22, GrayLevel::White);
    } else {
        draw_hero_portrait(rc, s);
    }

    // --- Progress Bar ---
    draw_progress_bar(rc, 22, 676, 436, 30, s.remaining_sec, s.total_sec, final_min);

    // --- Footer ---
    rc.fill_rect(22, 722, 436, 2, GrayLevel::Black);
    char foot1[64];
    std::snprintf(foot1, sizeof(foot1), "设%u分  已完成%lu次  %s",
                  static_cast<unsigned>(s.preset_minutes),
                  static_cast<unsigned long>(s.completed_count),
                  s.muted ? "[静音]" : "");
    rc.draw_text_centered(240, 732, foot1, kZhFont22, GrayLevel::Black);
    rc.draw_text_centered(240, 764, "轻触开始/暂停  长按OK切模式", kZhFont22, GrayLevel::Black);
}

}  // namespace

const char *ft_preset_name(uint8_t preset_id)
{
    if (preset_id >= kFtPresetCount) return kPresetNames[0];
    return kPresetNames[preset_id];
}

const char *ft_preset_tag(uint8_t preset_id)
{
    if (preset_id >= kFtPresetCount) return kPresetTags[0];
    return kPresetTags[preset_id];
}

const char *ft_style_name(uint8_t style_id)
{
    if (style_id >= kFtStyleCount) return kStyleNames[0];
    return kStyleNames[style_id];
}

void render_guide_landscape(RotatedCanvas &rc, const FtUiState &s)
{
    rc.fill_rounded_rect(28, 18, 280, 52, 10, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(28, 18, 280, 52, "FlipTimer 使用帮助", kZhFont22, GrayLevel::White);
    const char *ver = "纯离线 · v1.0";
    rc.draw_text(770 - rc.text_width(ver, kZhFont22), 30, ver, kZhFont22, GrayLevel::Black);
    rc.fill_rect(28, 82, 744, 3, GrayLevel::Black);

    struct HelpRow {
        const char *tag;
        const char *desc;
    };
    const HelpRow rows[] = {
        {"翻转机身", "待机旋转切面；计时中翻转仅转画面不清零"},
        {"开始暂停", "轻触屏幕中央 或 短按 OK 键（归零时可停铃）"},
        {"切换场景", "点左上模式名 或 长按 OK（含用餐、会议）"},
        {"调整时长", "短按 UP/DOWN ±1 分，长按 ±5 分（自动记忆）"},
        {"换肤反显", "「翻页/极简/衬线」换肤；「音/静」「反」切换"},
    };
    int ry = 104;
    for (const auto &row : rows) {
        rc.fill_rounded_rect(32, ry, 128, 42, 8, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(32, ry, 128, 42, row.tag, kZhFont22, GrayLevel::White);
        rc.draw_text(180, ry + (42 - kZhFont22.line_height) / 2, row.desc, kZhFont22, GrayLevel::Black);
        ry += 56;
    }

    rc.fill_rect(28, 386, 744, 2, GrayLevel::Black);
    // Two bottom action buttons
    rc.fill_rounded_rect(28, 404, 350, 56, 12, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(28, 404, 350, 56, "进入计时器 (OK)", kZhFont22, GrayLevel::White);

    const char *no_more_txt = s.show_guide_on_boot ? "不再开机显示 (DOWN)" : "重新启用开机显示";
    rc.draw_rect(422, 404, 350, 56, 3, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(422, 404, 350, 56, no_more_txt, kZhFont22, GrayLevel::Black);
}

void render_guide_portrait(RotatedCanvas &rc, const FtUiState &s)
{
    rc.fill_rounded_rect(22, 22, 276, 54, 10, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(22, 22, 276, 54, "FlipTimer 使用帮助", kZhFont22, GrayLevel::White);
    const char *ver = "纯离线 v1.0";
    rc.draw_text(456 - rc.text_width(ver, kZhFont22), 36, ver, kZhFont22, GrayLevel::Black);
    rc.fill_rect(22, 92, 436, 3, GrayLevel::Black);

    struct HelpRow {
        const char *tag;
        const char *line1;
        const char *line2;
    };
    const HelpRow rows[] = {
        {"翻转机身", "待机翻转切换模式", "计时中仅转画面不清零"},
        {"开始暂停", "轻触屏幕中央 或 短按 OK", "倒计时归零时可停止响铃"},
        {"切换场景", "点左上模式 或 长按 OK", "专注/休息/冲煮/拉伸/用餐/会议"},
        {"调整时长", "短按 UP/DOWN 键 ±1 分", "长按 ±5 分，断电自动记忆"},
        {"换肤重置", "点「翻页/极简/衬线」换肤", "长按屏幕可重置当前计时"},
    };
    int ry = 116;
    for (const auto &row : rows) {
        rc.fill_rounded_rect(22, ry, 118, 42, 8, GrayLevel::Black);
        rc.draw_text_vcentered_in_box(22, ry, 118, 42, row.tag, kZhFont22, GrayLevel::White);
        rc.draw_text(154, ry - 2, row.line1, kZhFont22, GrayLevel::Black);
        rc.draw_text(154, ry + 28, row.line2, kZhFont22, GrayLevel::Black);
        ry += 92;
    }

    rc.fill_rect(22, 594, 436, 2, GrayLevel::Black);
    rc.fill_rounded_rect(22, 622, 436, 62, 12, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(22, 622, 436, 62, "进入计时器 (OK)", kZhFont22, GrayLevel::White);

    const char *no_more_txt = s.show_guide_on_boot ? "不再开机显示 (DOWN)" : "重新启用开机显示";
    rc.draw_rect(22, 704, 436, 62, 3, GrayLevel::Black);
    rc.draw_text_vcentered_in_box(22, 704, 436, 62, no_more_txt, kZhFont22, GrayLevel::Black);
}

void ft_ui_render(Canvas &canvas, const FtUiState &state)
{
    canvas.clear(GrayLevel::White);
    RotatedCanvas rc(canvas, state.orientation);
    const bool portrait = (state.orientation == FtOrientation::Deg90 ||
                           state.orientation == FtOrientation::Deg270);
    if (state.show_guide) {
        if (portrait) {
            render_guide_portrait(rc, state);
        } else {
            render_guide_landscape(rc, state);
        }
    } else if (portrait) {
        render_portrait(rc, state);
    } else {
        render_landscape(rc, state);
    }

    // True global display invert (2bpp packed pixels: Black<->White, DarkGray<->LightGray)
    if (state.inverted) {
        uint8_t *buf = canvas.data();
        const size_t total_bytes = canvas.stride() * canvas.height();
        for (size_t i = 0; i < total_bytes; ++i) {
            buf[i] = static_cast<uint8_t>(~buf[i]);
        }
    }
}

FtHitZone ft_ui_hit_test(FtOrientation ori, bool show_guide, uint16_t phys_x, uint16_t phys_y)
{
    int lx = 0;
    int ly = 0;
    unmap_phys_to_logical(ori, phys_x, phys_y, lx, ly);
    const bool portrait = (ori == FtOrientation::Deg90 || ori == FtOrientation::Deg270);

    if (show_guide) {
        if (portrait) {
            if (ly >= 606 && ly <= 696) return FtHitZone::GuideClose;
            if (ly >= 697 && ly <= 790) return FtHitZone::GuideNoMore;
            return FtHitZone::Main;
        }
        if (ly >= 388) {
            return (lx < 400) ? FtHitZone::GuideClose : FtHitZone::GuideNoMore;
        }
        return FtHitZone::Main;
    }

    if (portrait) {
        if (ly >= 0 && ly <= 96) {
            if (lx >= 0 && lx <= 194) return FtHitZone::ModeBadge;
            if (lx >= 195 && lx <= 290) return FtHitZone::StyleBadge;
        }
        if (ly >= 97 && ly <= 165) {
            if (lx >= 114 && lx <= 166) return FtHitZone::MuteBadge;
            if (lx >= 167 && lx <= 214) return FtHitZone::InvertBadge;
            if (lx >= 215 && lx <= 270) return FtHitZone::HelpIcon;
        }
        return FtHitZone::Main;
    }

    if (ly >= 0 && ly <= 94) {
        if (lx >= 0 && lx <= 204) return FtHitZone::ModeBadge;
        if (lx >= 314 && lx <= 406) return FtHitZone::StyleBadge;
        if (lx >= 407 && lx <= 460) return FtHitZone::MuteBadge;
        if (lx >= 461 && lx <= 514) return FtHitZone::InvertBadge;
        if (lx >= 515 && lx <= 575) return FtHitZone::HelpIcon;
    }
    return FtHitZone::Main;
}
