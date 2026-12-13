// SLC Engine - the smooth GUI fonts, baked by tools/bake_fonts.py (atlas PNG + glyph table)
#pragma once

namespace fonts {

struct Glyph {
    int cp;              // Unicode code point
    int x, y, w, h;      // in the atlas (pixels, top-down)
    int xoff, yoff;      // from the pen position / the top of the line
    float advance;       // how far the pen moves
};

struct Font {
    const char* name;
    int px;              // baked size: pixels per em
    int ascent, descent;
    int atlasW, atlasH;
    const Glyph* glyphs;
    int glyphCount;
    const unsigned char* png;
    int pngSize;
};

// 1 Sans, 2 Bold, 3 Mono, 4 Title (0 = the pixel font, not here)
const Font* get(int index);

} // namespace fonts
