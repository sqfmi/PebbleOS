# ssd1681_fast

Fast partial-refresh driver for the SSD1681 200x200 e-paper controller of the
Watchy, from the Watchy v3 port of InkBoy, a fork of
https://github.com/kuslota/InkBoy, copied at its commit 823265e. MIT-licensed:
see `LICENSE`.

- `ssd1681_fast.c`, `include/ssd1681_fast.h`, `include/ssd1681_gray_waveform.h`,
  `ssd1681_vendor_tables.h`: InkBoy's `components/ssd1681_fast`.
- `drive_counters.c`, `include/drive_counters.h`: InkBoy's `main/drive_counters.*`,
  the per-pixel pulse counters of its dithered mode.

Changes from upstream:

- `ssd1681_create()` shares a GPIO ISR service that is already installed, and
  only uninstalls one it installed itself.
- SPDX headers.

## Waveshare e-Paper library notice

The two waveform arrays of `ssd1681_vendor_tables.h` are byte-identical to
`WF_Full_1IN54` and `WF_PARTIAL_1IN54_0` of Waveshare's e-Paper library,
https://github.com/waveshareteam/e-Paper (`EPD_1in54_V2.c`), whose files carry
this notice (reproduced as it appears):

> Permission is hereby granted, free of charge, to any person obtaining a copy
> of this software and associated documnetation files (the "Software"), to deal
> in the Software without restriction, including without limitation the rights
> to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
> copies of the Software, and to permit persons to  whom the Software is
> furished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in
> all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS OR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
> OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
> THE SOFTWARE.
