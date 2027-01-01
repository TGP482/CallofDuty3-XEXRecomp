#include "common/menu_font.h"

#include <algorithm>

#include "gpu/xenos_format.h"
#include "kernel/kernel.h"

namespace cod3 {

namespace {

using Bytes = std::vector<uint8_t>;

// i_helvetica_bold. Single player reads it here too, its own global.cod is packed
constexpr const char* kFile = "game:\\mp\\global.cod";
constexpr uint32_t kFonts[] = {0x131AD0, 0x133810};  // USA and Europe
constexpr uint32_t kPicture = 0x1FE000;              // in both

// the font: a line's height, the first letter's code and how many follow
constexpr size_t kLineHeight = 0x1C;
constexpr size_t kFirstCode = 0x24;
constexpr size_t kLetterCount = 0x28;
constexpr size_t kLetters = 0x38;
constexpr int kLine = 40;
constexpr uint32_t kFirst = 32;
constexpr uint32_t kCount = 224;

// a letter: its box in the picture, where that goes from the pen and the line's top, then the advance
constexpr size_t kLetterBytes = 28;
constexpr size_t kLeft = 0x00;
constexpr size_t kTop = 0x04;
constexpr size_t kBoxWidth = 0x08;
constexpr size_t kBoxHeight = 0x0C;
constexpr size_t kBefore = 0x10;
constexpr size_t kDown = 0x14;
constexpr size_t kAdvance = 0x18;
constexpr uint32_t kFontBytes = uint32_t(kLetters + kCount * kLetterBytes);

// tiled DXT5, the letters in its colour and a glow around them in its alpha
constexpr int kWidth = 512;
constexpr int kHeight = 256;
constexpr int kCell = 40;

int32_t Be32(const Bytes& b, size_t at) {
    return int32_t(uint32_t(b[at]) << 24 | uint32_t(b[at + 1]) << 16 | uint32_t(b[at + 2]) << 8 | b[at + 3]);
}

Bytes ReadFont() {
    Bytes font;
    for (uint32_t at : kFonts) {
        if (!kernel::ReadGameFile(kFile, at, kFontBytes, font)) return {};
        bool found = Be32(font, kLineHeight) == kLine && Be32(font, kFirstCode) == int32_t(kFirst) &&
                     Be32(font, kLetterCount) == int32_t(kCount);
        if (found) return font;
    }
    return {};
}

// 0 to 255; the picture is grey, so green has it all
uint8_t Ink(const Bytes& picture, int x, int y) {
    size_t block = size_t(xenos::TiledOffset2D(uint32_t(x / 4), uint32_t(y / 4), kWidth / 4, 4)) * 16;
    const uint8_t* colour = picture.data() + block + 8;
    int first = (colour[0] << 8 | colour[1]) >> 5 & 63;
    int second = (colour[2] << 8 | colour[3]) >> 5 & 63;
    int row = colour[4 + (y % 4 ^ 1)];  // each two bytes are swapped
    int thirds[] = {first * 3, second * 3, first * 2 + second, first + second * 2};
    return uint8_t(thirds[row >> x % 4 * 2 & 3] * 255 / (63 * 3));
}

// each letter in a cell of its own, one under the other
void AddLetter(app::PictureFont& font, const Bytes& file, uint32_t index, const Bytes& picture) {
    size_t at = kLetters + index * kLetterBytes;
    uint32_t code = kFirst + index;
    int left = Be32(file, at + kLeft);
    int top = Be32(file, at + kTop);
    int width = Be32(file, at + kBoxWidth);
    int height = Be32(file, at + kBoxHeight);
    int down = Be32(file, at + kDown);
    bool latin = code <= 0x7E || code >= 0xA1;
    bool inside = left >= 0 && top >= 0 && height >= 0 && left + width <= kWidth && top + height <= kHeight;
    if (!latin || !inside || width <= 0 || width > kCell) return;

    size_t cell = font.alpha.size() / kCell;
    font.alpha.resize(font.alpha.size() + size_t(kCell) * kLine);
    for (int y = std::max(0, -down); y < height && down + y < kLine; y++) {
        uint8_t* row = font.alpha.data() + (cell + size_t(down + y)) * kCell;
        for (int x = 0; x < width; x++) row[x] = Ink(picture, left + x, top + y);
    }
    app::PictureFont::Letter letter{};
    letter.code = uint16_t(code);
    letter.top = uint16_t(cell);
    letter.right = uint16_t(width);
    letter.bottom = uint16_t(cell + kLine);
    letter.before = int16_t(Be32(file, at + kBefore));
    letter.advance = int16_t(Be32(file, at + kAdvance));
    font.letters.push_back(letter);
}

}  // namespace

app::PictureFont MenuFont() {
    Bytes file = ReadFont();
    Bytes picture;
    if (file.empty() || !kernel::ReadGameFile(kFile, kPicture, kWidth * kHeight, picture)) return {};
    app::PictureFont font;
    font.width = kCell;
    font.line = kLine;
    for (uint32_t i = 0; i < kCount; i++) AddLetter(font, file, i, picture);
    return font;
}

}  // namespace cod3
