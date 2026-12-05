/*
 * Editable handwriting synthesis for XournalAI.
 * Text shaping is delegated to Pango/HarfBuzz; the rasterized handwritten glyphs
 * are thinned to centerlines and inserted as ordinary editable Xournal++ strokes.
 * Playpen Sans Arabic is bundled separately under its SIL OFL 1.1 license.
 */
#include "DrawCommon.h"
#include "ToolUtil.h"
#include "Tools.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_set>
#include <vector>
#include <shared_mutex>

#include <cairo.h>
#include <pango/pango.h>
#include <pango/pangocairo.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef DELETE
#undef DELETE
#endif
#else
#include <unistd.h>
#include <fontconfig/fontconfig.h>
#include <pango/pangofc-fontmap.h>
#endif

#include "control/Control.h"
#include "model/BackgroundConfig.h"
#include "model/Document.h"
#include "model/XojPage.h"
#include "mcp/McpServer.h"
#include "mcp/Schema.h"

namespace xoj::mcp::tools {
namespace {
constexpr int kScale = 3;
constexpr int kMargin = 8;

std::filesystem::path executablePath() {
#ifdef _WIN32
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) return {};
    path.resize(length);
    return std::filesystem::path(path);
#else
    std::vector<char> path(4096);
    const auto length = readlink("/proc/self/exe", path.data(), path.size() - 1);
    if (length <= 0) return {};
    path[static_cast<size_t>(length)] = '\0';
    return std::filesystem::path(path.data());
#endif
}

void registerBundledArabicFont() {
    static bool registered = false;
    if (registered) return;
    const auto exe = executablePath();
    if (exe.empty()) return;
    // Installed tree: bin/xournalpp.exe -> share/xournalpp/resources/fonts/...
    const auto font = exe.parent_path().parent_path() / "share" / "xournalpp" / "resources" /
                      "fonts" / "PlaypenSansArabic-Regular.ttf";
    if (!std::filesystem::is_regular_file(font)) {
        throw ToolError("Bundled Playpen Sans Arabic font is missing from the portable runtime.");
    }
#ifdef _WIN32
    // Register privately for this process; the font is never installed system-wide.
    if (AddFontResourceExW(font.c_str(), FR_PRIVATE, nullptr) == 0) {
        throw ToolError("Could not register the bundled Playpen Sans Arabic font in the Windows process.");
    }
    pango_font_map_changed(pango_cairo_font_map_get_default());
#else
    FcConfig* config = FcConfigGetCurrent();
    const auto fontUtf8 = font.u8string();
    if (!config || !FcConfigAppFontAddFile(config, reinterpret_cast<const FcChar8*>(fontUtf8.c_str()))) {
        throw ToolError("Could not register the bundled Playpen Sans Arabic font.");
    }
    FcConfigBuildFonts(config);
    if (PangoFontMap* map = pango_cairo_font_map_get_default(); PANGO_IS_FC_FONT_MAP(map)) {
        pango_fc_font_map_config_changed(PANGO_FC_FONT_MAP(map));
    }
#endif
    registered = true;
}

using Mask = std::vector<uint8_t>;

int neighbours(const Mask& m, int w, int x, int y, std::array<int, 8>* values = nullptr) {
    const int offsets[8][2] = {{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1}};
    int count = 0;
    for (int i = 0; i < 8; ++i) {
        const int v = m[static_cast<size_t>(y + offsets[i][1]) * w + x + offsets[i][0]] ? 1 : 0;
        if (values) (*values)[i] = v;
        count += v;
    }
    return count;
}

void thin(Mask& m, int w, int h) {
    if (w < 3 || h < 3) return;
    std::vector<size_t> remove;
    bool changed = true;
    int rounds = 0;
    while (changed && rounds++ < 48) {
        changed = false;
        for (int phase = 0; phase < 2; ++phase) {
            remove.clear();
            for (int y = 1; y < h - 1; ++y) {
                for (int x = 1; x < w - 1; ++x) {
                    const size_t index = static_cast<size_t>(y) * w + x;
                    if (!m[index]) continue;
                    std::array<int, 8> p{};
                    const int b = neighbours(m, w, x, y, &p);
                    if (b < 2 || b > 6) continue;
                    int a = 0;
                    for (int i = 0; i < 8; ++i) if (!p[i] && p[(i + 1) % 8]) ++a;
                    if (a != 1) continue;
                    const bool c1 = phase == 0 ? (p[0] * p[2] * p[4] == 0) : (p[0] * p[2] * p[6] == 0);
                    const bool c2 = phase == 0 ? (p[2] * p[4] * p[6] == 0) : (p[0] * p[4] * p[6] == 0);
                    if (c1 && c2) remove.push_back(index);
                }
            }
            if (!remove.empty()) {
                changed = true;
                for (size_t i: remove) m[i] = 0;
            }
        }
    }
}

uint64_t edgeKey(size_t a, size_t b) {
    if (a > b) std::swap(a, b);
    return (static_cast<uint64_t>(a) << 32) | static_cast<uint64_t>(b);
}

std::vector<std::vector<Point>> tracePaths(const Mask& m, int w, int h, double x, double y) {
    std::vector<std::vector<Point>> paths;
    std::unordered_set<uint64_t> visited;
    auto indexAt = [w](int px, int py) { return static_cast<size_t>(py) * w + px; };
    auto adjacent = [&](size_t index) {
        std::vector<size_t> out;
        const int px = static_cast<int>(index % w), py = static_cast<int>(index / w);
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            if (!dx && !dy) continue;
            const int nx = px + dx, ny = py + dy;
            if (nx >= 0 && ny >= 0 && nx < w && ny < h && m[indexAt(nx, ny)]) out.push_back(indexAt(nx, ny));
        }
        return out;
    };
    auto toPoint = [&](size_t i) {
        return Point(x + (static_cast<double>(i % w) / kScale),
                     y + (static_cast<double>(i / w) / kScale));
    };
    auto walk = [&](size_t start, size_t next) {
        std::vector<Point> path{toPoint(start)};
        size_t previous = start, current = next;
        visited.insert(edgeKey(previous, current));
        path.push_back(toPoint(current));
        for (size_t guard = 0; guard < m.size(); ++guard) {
            const auto ns = adjacent(current);
            if (ns.size() != 2) break;
            size_t candidate = ns[0] == previous ? ns[1] : ns[0];
            if (visited.contains(edgeKey(current, candidate))) break;
            visited.insert(edgeKey(current, candidate));
            previous = current;
            current = candidate;
            path.push_back(toPoint(current));
        }
        if (path.size() >= 2) paths.push_back(std::move(path));
    };

    // Start paths at endpoints and junctions, so every branch becomes a pen stroke.
    for (size_t i = 0; i < m.size(); ++i) {
        if (!m[i]) continue;
        const auto ns = adjacent(i);
        if (ns.empty()) {
            // Preserve isolated Arabic dots and punctuation marks as tiny pen loops.
            const Point center = toPoint(i);
            std::vector<Point> dot;
            constexpr double radius = 0.72;
            for (int step = 0; step <= 8; ++step) {
                const double angle = (2.0 * 3.14159265358979323846 * step) / 8.0;
                dot.emplace_back(center.x + radius * std::cos(angle), center.y + radius * std::sin(angle));
            }
            paths.push_back(std::move(dot));
            continue;
        }
        if (ns.size() == 2) continue;
        for (size_t n: ns) if (!visited.contains(edgeKey(i, n))) walk(i, n);
    }
    // Remaining edges belong to closed loops.
    for (size_t i = 0; i < m.size(); ++i) {
        if (!m[i]) continue;
        for (size_t n: adjacent(i)) if (!visited.contains(edgeKey(i, n))) walk(i, n);
    }
    return paths;
}

bool isArabicFirstStrong(const std::string& text) {
    for (const char* p = text.c_str(); *p; p = g_utf8_next_char(p)) {
        const gunichar c = g_utf8_get_char(p);
        if ((c >= 0x0600 && c <= 0x08FF) || (c >= 0xFB50 && c <= 0xFDFF) ||
            (c >= 0xFE70 && c <= 0xFEFF) || (c >= 0x1EE00 && c <= 0x1EEFF)) return true;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return false;
    }
    return true;
}

// Sort pen movements in natural reading order. DrawApi then reveals each path
// progressively, point by point, using the application's GTK frame timer.
void orderPathsForWriting(std::vector<std::vector<Point>>& paths, const std::string& text,
                          double fontSize, double pageY) {
    const bool rtl = isArabicFirstStrong(text);
    const double lineHeight = std::max(12.0, fontSize * 1.35);
    auto metrics = [](const std::vector<Point>& path) {
        double x = 0, y = 0;
        for (const auto& p: path) { x += p.x; y += p.y; }
        const double n = static_cast<double>(std::max<size_t>(1, path.size()));
        return std::pair<double, double>{x / n, y / n};
    };
    std::stable_sort(paths.begin(), paths.end(), [&](const auto& a, const auto& b) {
        const auto [ax, ay] = metrics(a);
        const auto [bx, by] = metrics(b);
        const long al = static_cast<long>(std::floor((ay - pageY) / lineHeight));
        const long bl = static_cast<long>(std::floor((by - pageY) / lineHeight));
        if (al != bl) return al < bl;
        return rtl ? ax > bx : ax < bx;
    });
}

struct WritingGuide {
    double left = 36.0;
    double right = 560.0;
    double firstBaseline = 80.0;
    double lineSpacing = 24.0;
    double lastBaseline = 0.0;
    bool hasRuledBackground = false;
};

// These values are the same geometry used by RuledBackgroundView::draw().
// Keeping the AI writer on that source geometry prevents a second, drifting
// approximation of the visible paper lines.
WritingGuide writingGuide(Control* ctrl, size_t pageIndex, double requestedY, double fontSize) {
    WritingGuide guide;
    Document* doc = ctrl->getDocument();
    PageRef page;
    {
        std::shared_lock lock(*doc);
        if (pageIndex >= doc->getPageCount()) throw ToolError("The target notebook page no longer exists.");
        page = doc->getPage(pageIndex);
    }
    const double pageWidth = page->getWidth();
    const double pageHeight = page->getHeight();
    const PageType type = page->getBackgroundType();
    guide.right = std::max(guide.left + 80.0, pageWidth - 36.0);
    if (type.format == PageTypeFormat::Ruled || type.format == PageTypeFormat::Lined) {
        guide.hasRuledBackground = true;
        BackgroundConfig config(type.config);
        double spacing = 24.0;
        config.loadValue("r1", spacing);
        // Match the background renderer's value, but reject corrupt/non-finite
        // template data before it can create invalid stroke coordinates.
        if (!std::isfinite(spacing) || spacing < 2.0 || spacing > pageHeight) {
            spacing = 24.0;
        }
        guide.lineSpacing = spacing;
        if (type.format == PageTypeFormat::Lined) {
            double margin = 72.0;
            config.loadValue("m1", margin);
            if (!std::isfinite(margin)) margin = 72.0;
            if (margin < 0) margin += pageWidth;
            if (margin < pageWidth * 0.5) {
                guide.left = std::clamp(margin + 12.0, 24.0, pageWidth - 96.0);
            } else {
                guide.right = std::clamp(margin - 12.0, 96.0, pageWidth - 24.0);
            }
        }
    }
    if (guide.right <= guide.left + 48.0) {
        guide.left = 24.0;
        guide.right = std::max(guide.left + 80.0, pageWidth - 24.0);
    }

    // RuledBackgroundView draws its first horizontal rule at HEADER_SIZE=80pt
    // and stops at pageHeight-FOOTER_SIZE (FOOTER_SIZE=60pt).
    constexpr double kRuledHeader = 80.0;
    constexpr double kRuledFooter = 60.0;
    guide.firstBaseline = kRuledHeader;
    const double finalAllowedBaseline = pageHeight - kRuledFooter - fontSize * 0.24;
    if (finalAllowedBaseline < guide.firstBaseline) {
        throw ToolError("The handwriting is too large for the ruled area on this page.");
    }
    const double rows = std::floor((finalAllowedBaseline - guide.firstBaseline) / guide.lineSpacing);
    guide.lastBaseline = guide.firstBaseline + std::max(0.0, rows) * guide.lineSpacing;

    // Snap to the nearest real rule, not always downward/upward from a guessed
    // y coordinate. Clamp so the full glyph body remains inside the ruled area.
    const double desiredBaseline = requestedY + fontSize * 0.72;
    const double row = std::round((desiredBaseline - guide.firstBaseline) / guide.lineSpacing);
    guide.firstBaseline = std::clamp(guide.firstBaseline + row * guide.lineSpacing,
                                     kRuledHeader, guide.lastBaseline);
    return guide;
}

std::vector<std::vector<Point>> synthesize(const std::string& text, double fontSize, double maxWidth,
                                            double pageX, double pageY, double lineSpacing,
                                            double targetBaseline, bool rtl) {
    registerBundledArabicFont();
    PangoFontMap* fontMap = pango_cairo_font_map_get_default();
    PangoContext* context = pango_font_map_create_context(fontMap);
    pango_cairo_context_set_resolution(context, 72.0 * kScale);
    PangoLayout* layout = pango_layout_new(context);
    PangoFontDescription* desc = pango_font_description_new();
    pango_font_description_set_family(desc, "Playpen Sans Arabic");
    pango_font_description_set_weight(desc, PANGO_WEIGHT_NORMAL);
    pango_font_description_set_size(desc, static_cast<int>(fontSize * PANGO_SCALE));
    pango_layout_set_font_description(layout, desc);
    pango_layout_set_auto_dir(layout, TRUE);
    pango_layout_set_alignment(layout, rtl ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT);
    pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
    pango_layout_set_width(layout, static_cast<int>(maxWidth * kScale * PANGO_SCALE));
    pango_layout_set_text(layout, text.c_str(), static_cast<int>(text.size()));
    PangoRectangle logical{};
    pango_layout_get_pixel_extents(layout, nullptr, &logical);
    const int width = std::clamp(logical.width + 2 * kMargin * kScale, 64, 9000);
    const int height = std::clamp(logical.height + 2 * kMargin * kScale, 64, 9000);
    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
    cairo_t* cr = cairo_create(surface);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_move_to(cr, kMargin * kScale - logical.x, kMargin * kScale - logical.y);
    pango_cairo_update_layout(cr, layout);
    pango_cairo_show_layout(cr, layout);
    struct ShapedLine {
        double baseline = 0.0;
        double top = 0.0;
        double bottom = 0.0;
    };
    std::vector<ShapedLine> shapedLines;
    PangoLayoutIter* iter = pango_layout_get_iter(layout);
    if (iter) {
        do {
            PangoRectangle inkLine{};
            PangoRectangle logicalLine{};
            pango_layout_iter_get_line_extents(iter, &inkLine, &logicalLine);
            const double originY = pageY - static_cast<double>(logical.y) / kScale;
            const PangoRectangle& bounds = inkLine.height > 0 ? inkLine : logicalLine;
            shapedLines.push_back({
                originY + static_cast<double>(pango_layout_iter_get_baseline(iter)) / (PANGO_SCALE * kScale),
                originY + static_cast<double>(bounds.y) / (PANGO_SCALE * kScale),
                originY + static_cast<double>(bounds.y + bounds.height) / (PANGO_SCALE * kScale)
            });
        } while (pango_layout_iter_next_line(iter));
        pango_layout_iter_free(iter);
    }
    cairo_surface_flush(surface);

    Mask mask(static_cast<size_t>(width) * height, 0);
    const unsigned char* data = cairo_image_surface_get_data(surface);
    const int stride = cairo_image_surface_get_stride(surface);
    for (int py = 1; py < height - 1; ++py) {
        const auto* row = reinterpret_cast<const uint32_t*>(data + py * stride);
        for (int px = 1; px < width - 1; ++px) {
            const uint32_t pixel = row[px];
            const int r = (pixel >> 16) & 255, g = (pixel >> 8) & 255, b = pixel & 255;
            if (r + g + b < 570) mask[static_cast<size_t>(py) * width + px] = 1;
        }
    }
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    pango_font_description_free(desc);
    g_object_unref(layout);
    g_object_unref(context);

    thin(mask, width, height);
    auto paths = tracePaths(mask, width, height, pageX - kMargin, pageY - kMargin);
    if (!shapedLines.empty()) {
        for (auto& path: paths) {
            double minY = std::numeric_limits<double>::max();
            double maxY = std::numeric_limits<double>::lowest();
            for (const auto& point: path) {
                minY = std::min(minY, point.y);
                maxY = std::max(maxY, point.y);
            }
            const double centerY = (minY + maxY) * 0.5;
            size_t selectedLine = 0;
            double bestOverlap = -1.0;
            double bestDistance = std::numeric_limits<double>::max();
            for (size_t i = 0; i < shapedLines.size(); ++i) {
                const double overlap = std::max(0.0, std::min(maxY, shapedLines[i].bottom) -
                                                       std::max(minY, shapedLines[i].top));
                const double distance = std::abs(centerY - shapedLines[i].baseline);
                if (overlap > bestOverlap || (overlap == bestOverlap && distance < bestDistance)) {
                    selectedLine = i;
                    bestOverlap = overlap;
                    bestDistance = distance;
                }
            }
            const double delta = targetBaseline + static_cast<double>(selectedLine) * lineSpacing -
                                 shapedLines[selectedLine].baseline;
            for (auto& point: path) point.y += delta;
        }
    }
    return paths;
}
}  // namespace

void registerHandwritingTools(McpServer& server) {
    Control* ctrl = server.getControl();
    McpServer* srv = &server;
    std::vector<schema::Property> props = {
        {"text", schema::string("Text to write. Arabic and English are shaped automatically; mixed-direction text is supported.")},
        {"x", schema::number("Left position on the page in points")},
        {"y", schema::number("Top position on the page in points")},
        {"font_size", schema::number("Handwriting size in points (default 18)")},
        {"max_width", schema::number("Maximum line width in points (default 420)")},
    };
    addStyleSchema(props);
    addTargetSchema(props);
    ToolSpec tool;
    tool.name = "write_handwriting";
    tool.title = "Write handwritten text";
    tool.description =
        "Writes editable pen paths directly on the active page's ruled baselines. Reads the page's actual line spacing "
        "and margin from its Xournal++ background template, snaps the first baseline and every following line to those "
        "rules, and constrains text to the writing area. Always animates paths progressively in reading order, Arabic "
        "right-to-left and Latin left-to-right. Uses Pango/HarfBuzz for contextual Arabic shaping.";
    tool.inputSchema = schema::object(std::move(props), {"text", "x", "y"});
    tool.tier = Tier::Draw;
    tool.asyncHandler = [ctrl, srv](const json& j, Responder respond) {
        requireDocument(ctrl);
        json liveArgs = j;
        // Handwriting is always progressive, regardless of generic drawing preferences or Gemini arguments.
        if (!liveArgs.contains("animate")) liveArgs["animate"] = true;
        if (!liveArgs.contains("speed")) liveArgs["speed"] = 0.45;
        if (!liveArgs.contains("animation_seconds")) liveArgs["animation_seconds"] = 24.0;
        Args args(liveArgs);
        args.rejectUnknown({"text", "x", "y", "font_size", "max_width", "color", "width", "tool", "line_style",
                            "fill_opacity", "profile", "profile_options", "tremor", "spacing", "page", "new_page",
                            "layer", "animate", "speed", "animation_seconds"});
        const std::string text = args.str("text");
        if (text.empty()) throw ToolError("'text' must not be empty");
        if (text.size() > 6000) throw ToolError("Handwriting text is limited to 6000 UTF-8 bytes per call; split longer writing into sections.");
        const double requestedX = args.number("x", 0.0, -100000.0, 100000.0);
        const double requestedY = args.number("y", 0.0, -100000.0, 100000.0);
        const double requestedFontSize = args.number("font_size", 18.0, 8.0, 72.0);
        const double requestedWidth = args.number("max_width", 420.0, 40.0, 3000.0);
        const size_t pageIndex = resolvePageIndex(ctrl, args);
        const WritingGuide guide = writingGuide(ctrl, pageIndex, requestedY, requestedFontSize);
        const double fontSize = std::min(requestedFontSize, guide.lineSpacing * 0.72);
        const double maxWidth = std::min(requestedWidth, guide.right - guide.left);
        const bool rtl = isArabicFirstStrong(text);
        const double x = rtl ? guide.right - maxWidth : std::clamp(requestedX, guide.left, guide.right - maxWidth);
        const double y = guide.firstBaseline - fontSize * 0.72;
        auto paths = synthesize(text, fontSize, maxWidth, x, y, guide.lineSpacing, guide.firstBaseline, rtl);
        // Reject output that would cross the page's last available ruled line.
        // This is safer than silently letting descenders or wrapped lines drift
        // into the footer or the next page.
        for (const auto& path: paths) {
            for (const auto& point: path) {
                if (point.y > guide.lastBaseline + fontSize * 0.30) {
                    throw ToolError("The requested text does not fit in the remaining ruled lines. Split it into a new page or a shorter section.");
                }
            }
        }
        orderPathsForWriting(paths, text, guide.lineSpacing, guide.firstBaseline - fontSize);
        if (paths.empty()) throw ToolError("The handwriting renderer produced no usable pen paths; check that the bundled font and Pango shaping runtime are available.");
        StrokeStyleSpec style = readStyle(j, defaultStyle(ctrl, true), "");
        if (!j.contains("width")) style.width = std::clamp(fontSize / 15.0, 0.9, 2.2);
        if (!j.contains("profile")) style.profile = api::PressureProfile{};
        if (!j.contains("tremor")) style.tremor = 0.12;
        style.spacing = 0;
        const auto pressure = api::DrawApi(ctrl).pressureSettings();
        std::vector<ElementPtr> elements;
        elements.reserve(paths.size());
        for (auto& path: paths) {
            if (path.size() >= 2) elements.push_back(buildStroke(std::move(path), style, pressure));
        }
        const size_t strokeCount = elements.size();
        insertAndRespond(*srv, args, std::move(elements), respond,
                         {{"handwriting_engine", "pango-harfbuzz-centerline"},
                          {"font", "Playpen Sans Arabic"},
                          {"editable_pen_strokes", true},
                          {"stroke_count", strokeCount}});
    };
    server.getRegistry().addTool(std::move(tool));
}

}  // namespace xoj::mcp::tools
