# ESPHome epaper_spi — SSD1680 patch (no busy / no reset wire)

Patched copy of ESPHome's `epaper_spi` display component for **SSD1680 2.13" tri-color
e-paper panels (250x122, e.g. Waveshare 2.13 b/v4, LOLIN e-paper 2.13)** driven through a
LOLIN D1 mini (ESP8266) hat where **BUSY and RST are not wired to GPIOs**
(`EPD_BUSY = -1`, `EPD_RST = -1`, panel RST tied to the board reset line).

## What is patched (vs ESPHome 2026.11.3 `epaper_spi`)

Driver: `epaper_weact_3c.cpp` / `epaper_weact_3c.h` (model `WeAct-2.13in-3c`):

1. **No deep sleep** after updates. ESPHome deep-sleeps the panel (mode 1) after every
   update; deep sleep mode 1 can only be exited by a hardware reset, which this wiring
   cannot produce. The panel is left in normal standby, exactly like the LOLIN_EPD
   Arduino library leaves it.
2. **No power-on (`0x22 0xF8`) / power-off (`0x22 0x83`) commands.** The working LOLIN
   reference never sends these; the `0x22 0xF7` refresh sequence powers the rails itself.
3. **Fixed 18 s wait after the refresh** (replaces the busy-line wait). Without a busy
   pin ESPHome's state machine advances immediately and kills the ~15 s panel refresh
   milliseconds after starting it. This was the reason the panel never refreshed at all.
4. **LOLIN init sequence** in `models/weact_bwr.py`: software reset + 500 ms settle,
   driver output control, data entry `0x01` (X increment, Y decrement), RAM X/Y window
   and counters, border, temperature sensor, display update control — byte-identical to
   `wemos/LOLIN_EPD_Library` `LOLIN_SSD1680::begin()`.
5. **Black plane (`0x24`) sent before red plane (`0x26`)**, matching LOLIN.

## Usage

```yaml
external_components:
  - source: github://ThomasDesloovere/esphome-epaper-spi-patched

display:
  - platform: epaper_spi
    model: WeAct-2.13in-3c
    cs_pin: D0
    dc_pin: D8
    data_rate: 4MHz
    transform:
      swap_x_y: true
      mirror_x: false
      mirror_y: false
    update_interval: 60s
    lambda: |-
      auto RED = Color(255, 0, 0);
      it.filled_rectangle(0, 0, it.get_width(), 40, Color::BLACK);
      it.printf(4, 20, id(font_24), Color::WHITE, TextAlign::CENTER_LEFT, "IT WORKS");
```

No `busy_pin`, no `reset_pin`. The lambda canvas is 250x122 (landscape, same
orientation as the LOLIN Arduino examples).

Tested with ESPHome 2026.11.3 on a Wemos D1 mini (ESP8266), LOLIN D1 mini e-paper hat,
SSD1680 250x122 tri-color panel.
