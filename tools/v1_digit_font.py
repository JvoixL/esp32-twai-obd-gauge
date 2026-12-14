"""Segment masks from the selected DSEG7 Classic MINI Bold Italic font."""

from collections import deque

from PIL import Image, ImageDraw


def segment_glyph(font, symbol):
    """Reuse DSEG's actual segment outlines for distinct V1 mode letters."""
    active = {"C": "afed", "U": "fbced", "l": "ed"}.get(symbol)
    if active is None:
        return None
    width = font.size
    source = Image.new("L", (width, width), 0)
    ImageDraw.Draw(source).text((0, 0), "8", font=font, fill=255)
    pixels = source.tobytes()
    seen = bytearray(width * width)
    result = bytearray(width * width)
    for start, value in enumerate(pixels):
        if not value or seen[start]:
            continue
        seen[start] = 1
        queue = deque((start,))
        component = []
        min_x = min_y = width
        max_x = max_y = 0
        while queue:
            index = queue.popleft()
            component.append(index)
            x, y = index % width, index // width
            min_x, max_x = min(min_x, x), max(max_x, x)
            min_y, max_y = min(min_y, y), max(max_y, y)
            for neighbor in (index - 1, index + 1, index - width, index + width):
                if not 0 <= neighbor < len(pixels):
                    continue
                if abs(neighbor % width - x) + abs(neighbor // width - y) != 1:
                    continue
                if pixels[neighbor] and not seen[neighbor]:
                    seen[neighbor] = 1
                    queue.append(neighbor)
        center_y = (min_y + max_y) / 2
        is_left = (min_x + max_x) / 2 < width / 2
        if center_y < width * 0.2:
            name = "a"
        elif center_y < width * 0.45:
            name = "f" if is_left else "b"
        elif center_y < width * 0.55:
            name = "g"
        elif center_y < width * 0.85:
            name = "e" if is_left else "c"
        else:
            name = "d"
        if name in active:
            for index in component:
                result[index] = pixels[index]
    return Image.frombytes("L", (width, width), bytes(result))
