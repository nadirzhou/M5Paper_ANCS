from pathlib import Path
import struct
import sys

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
FONT_PATH = Path(r"C:\Windows\Fonts\NotoSerifSC-VF.ttf")
BOOK_PATH = ROOT / "data" / "experience_book.txt"
EXTRA_BOOK_PATHS = [
    Path(r"C:\Users\yimingzhou\Downloads\挪威的森林.utf8.txt"),
    Path(r"C:\Users\yimingzhou\Downloads\三体（实体版1-3全本）.txt"),
    Path(r"C:\Users\yimingzhou\Downloads\白夜行.utf8.txt"),
]
MAP_PATH = ROOT / "data" / "reader_font_map.bin"
GLYPHS_PATH = ROOT / "data" / "reader_font_glyphs.bin"

FONT_SIZE = 28
GLYPH_WIDTH = 29
GLYPH_HEIGHT = 40
GLYPH_STRIDE = 15
DRAW_Y = -6


def collect_codepoints(full_gb2312: bool = False) -> list[int]:
    text = BOOK_PATH.read_text(encoding="utf-8-sig", errors="ignore")
    gb2312_hanzi = []
    gb2312_high_end = 0xF8 if full_gb2312 else 0xD8
    for high in range(0xB0, gb2312_high_end):
        for low in range(0xA1, 0xFF):
            try:
                ch = bytes([high, low]).decode("gb2312")
            except UnicodeDecodeError:
                continue
            if len(ch) == 1 and "\u4e00" <= ch <= "\u9fff":
                gb2312_hanzi.append(ch)

    for path in EXTRA_BOOK_PATHS:
        if path.exists():
            text += path.read_text(encoding="utf-8-sig", errors="ignore")

    extras = (
        "".join(gb2312_hanzi) +
        "《三体》"
        "书库墨水屏阅读器版本未检测到卡就绪没有目录本书找到请把放入的"
        "正在读取打开失败"
        "藏图书馆共一册还没有"
        "温度湿电量"
        "笹垣润三"
        "0123456789"
        "abcdefghijklmnopqrstuvwxyz"
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        " .,;:!?-_/()[]{}<>%#+*=\"'\\|"
        "，。！？；：（）【】《》、……—“”‘’·"
        "\r\n"
    )
    return sorted({ord(ch) for ch in text + extras if ch not in "\r\n"})


def render_glyph(font: ImageFont.FreeTypeFont, codepoint: int) -> bytes:
    ch = chr(codepoint)
    image = Image.new("L", (GLYPH_WIDTH, GLYPH_HEIGHT), 0)
    draw = ImageDraw.Draw(image)
    bbox = draw.textbbox((0, 0), ch, font=font)
    glyph_width = bbox[2] - bbox[0]
    x = (GLYPH_WIDTH - glyph_width) // 2 - bbox[0]
    draw.text((x, DRAW_Y), ch, fill=255, font=font)

    packed = bytearray()
    pixels = image.load()
    for row in range(GLYPH_HEIGHT):
        for col in range(0, GLYPH_WIDTH, 2):
            hi = round(pixels[col, row] / 17)
            lo = round(pixels[col + 1, row] / 17) if col + 1 < GLYPH_WIDTH else 0
            packed.append((hi << 4) | lo)
    assert len(packed) == GLYPH_HEIGHT * GLYPH_STRIDE
    return bytes(packed)


def main() -> None:
    if not FONT_PATH.exists():
        raise FileNotFoundError(FONT_PATH)
    full_gb2312 = "--full-gb2312" in sys.argv
    output_dir = ROOT / "data"
    if "--output-dir" in sys.argv:
      output_dir = Path(sys.argv[sys.argv.index("--output-dir") + 1])
    output_dir.mkdir(parents=True, exist_ok=True)
    map_path = output_dir / "reader_font_map.bin"
    glyphs_path = output_dir / "reader_font_glyphs.bin"

    font = ImageFont.truetype(str(FONT_PATH), FONT_SIZE)
    codepoints = collect_codepoints(full_gb2312)

    map_path.write_bytes(b"".join(struct.pack("<I", cp) for cp in codepoints))
    glyphs_path.write_bytes(b"".join(render_glyph(font, cp) for cp in codepoints))
    print(f"wrote {len(codepoints)} glyphs")
    print(f"map: {map_path} ({map_path.stat().st_size} bytes)")
    print(f"glyphs: {glyphs_path} ({glyphs_path.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
