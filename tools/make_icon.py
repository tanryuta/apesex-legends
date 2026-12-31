"""Draw the Windows icon (a monkey in glasses) and save it as an .ico file.

    pip install pillow
    python tools/make_icon.py src/game/windows/apesex.ico
"""
import sys

from PIL import Image, ImageDraw

SIZE = 512  # drawn large, then scaled down for each icon size


def draw() -> Image.Image:
    img = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    fur = (122, 78, 46, 255)
    face = (232, 190, 150, 255)
    dark = (40, 30, 26, 255)
    frame = (30, 34, 44, 255)
    lens = (120, 200, 235, 255)
    # Ears, head, face.
    d.ellipse((20, 170, 150, 300), fill=fur)
    d.ellipse((362, 170, 492, 300), fill=fur)
    d.ellipse((50, 190, 120, 280), fill=face)
    d.ellipse((392, 190, 462, 280), fill=face)
    d.ellipse((86, 50, 426, 470), fill=fur)
    d.ellipse((130, 150, 382, 450), fill=face)
    d.ellipse((150, 290, 362, 460), fill=face)
    # Glasses.
    for x in (150, 270):
        d.rounded_rectangle((x, 190, x + 92, 270), radius=22, fill=lens, outline=frame, width=14)
    d.rectangle((236, 216, 276, 230), fill=frame)
    d.ellipse((180, 215, 210, 245), fill=dark)
    d.ellipse((300, 215, 330, 245), fill=dark)
    # Nose and grin.
    d.ellipse((226, 300, 246, 318), fill=dark)
    d.ellipse((266, 300, 286, 318), fill=dark)
    d.arc((186, 300, 326, 410), start=20, end=160, fill=dark, width=12)
    # Banana tuft.
    d.chord((200, 20, 330, 130), start=200, end=340, fill=(250, 214, 60, 255))
    return img


def main() -> None:
    out = sys.argv[1] if len(sys.argv) > 1 else "apesex.ico"
    sizes = [(s, s) for s in (16, 24, 32, 48, 64, 128, 256)]
    draw().save(out, sizes=sizes)
    print("wrote", out)


if __name__ == "__main__":
    main()
