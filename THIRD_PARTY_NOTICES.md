# Third-party notices

The Valentine One Gen2 Bluetooth UUIDs, packet framing, alert field mapping and
signal-strength thresholds were adapted from **Valentine V1 Gen2 Remote
Display** by Kenny Garreau. The upstream project is distributed under the MIT
License; its notice is reproduced below.

Source: https://github.com/kennygarreau/v1g2-esp32 at commit
`24033e878b6af0f70c68e944df84439139433b5f`.

Copyright (c) 2024 Kenny Garreau

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Build dependencies

- [LovyanGFX](https://github.com/lovyan03/LovyanGFX), selected by PlatformIO
  at version 1.2.21. Its upstream package contains the notices for LovyanGFX
  and the font/rendering components it distributes.
- [SensorLib](https://github.com/lewisxhe/SensorLib), selected by PlatformIO
  at version 0.2.2, MIT License, copyright Lewis He.
- The bundled ISM330DHCX register driver is copyright STMicroelectronics and
  licensed under BSD-3-Clause. See `include/ISM330DHCX-LICENSE.txt`.

## Embedded fonts

The firmware includes raster glyphs generated from these fonts:

- Chakra Petch Bold, SIL Open Font License 1.1. The font file and license are
  in `fonts/ChakraPetch-Bold.ttf` and `fonts/ChakraPetch-OFL.txt`.
- DSEG7 Classic MINI Bold Italic, SIL Open Font License 1.1. The font file and
  license are in `fonts/DSEG7ClassicMini-BoldItalic.ttf` and
  `fonts/DSEG-LICENSE.txt`.
- Noto Sans SC, SIL Open Font License 1.1. The generated Chinese glyphs use the
  locally installed Noto Sans SC font; its license notice is in
  `fonts/NotoSansSC-OFL.txt`. The full variable font is not bundled because it
  is much larger than the generated firmware glyph subset.
- [Monogram](https://datagoblin.itch.io/monogram) by datagoblin, CC0. The
  bitmap data in `include/monogram_font.hpp` uses the public domain transcription
  from [luizbills/font-monogram](https://github.com/luizbills/font-monogram).

To regenerate the raster glyphs, install Pillow and run
`tools/generate_ui_fonts.py`, `tools/generate_motion_fonts.py` and
`tools/generate_v1_font.py`. Set `NOTO_SANS_SC_FONT` to the path of the
variable TTF if Noto Sans SC is not installed in a default location.

Run `python tools/trace_pixel_font.py --check` to verify the hand-authored
pixel masks against the embedded header, or use `--write` to regenerate it.

