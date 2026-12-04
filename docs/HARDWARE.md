# Hardware notes: Waveshare ESP32-S3-ePaper-1.54 (V2)

Everything below was read from Waveshare's own demo code and schematic, not
measured on a board. A copy of both is in this repository at
[`vendor/waveshare-epaper-demo/`](../vendor/waveshare-epaper-demo/), and the
file each fact came from is given so it can be re-checked. The same numbers
are in `firmware/include/pins.h`.

- Waveshare's instructions: https://docs.waveshare.com/ESP32-S3-ePaper-1.54
- Their code: https://github.com/waveshareteam/ESP32-S3-ePaper-1.54
- The schematic in the vendor folder is for the touch version of the board.
  Waveshare does not publish a separate one for the non-touch board; the only
  difference should be the touch connector (GPIO 7 and 21).

**Still to confirm on the real board** is listed at the bottom.

## Which version

There are two hardware versions and Waveshare says code is not
interchangeable between them. The firmware here is built for **V2**.

| | V1 | V2 |
|---|---|---|
| How to tell | No mark | "V2" printed on the back or the top-left of the circuit board |
| Chip | ESP32-S3FH4R2 | ESP32-S3-PICO-1-N8R8 |
| Flash / PSRAM | 4MB / 2MB | 8MB / 8MB |

## Chip and build settings

| Setting | Value |
|---|---|
| Board | ESP32S3 Dev Module |
| Arduino core | 3.2.0 |
| USB CDC On Boot | Enabled |
| USB Mode | Hardware CDC and JTAG |
| Flash | 8MB, QIO |
| PSRAM | OPI PSRAM (8MB) |
| Partition table | `default_8MB.csv` (two app slots, so over-the-air updates work) |

The USB-C port is the ESP32-S3's built-in USB. There is no USB-to-serial chip.
USB ID `303a:1001`. See [USB_VIRTUALBOX.md](USB_VIRTUALBOX.md).

## Pins

Short names for the source files, all under
`vendor/waveshare-epaper-demo/examples/Arduino/`:
**config** = `07_BATT_PWR_Test/user_config.h`,
**audio** = `08_Audio_Test/src/codec_board/board_cfg.h`,
**sd** = `04_SD_Card/sdcard_bsp.cpp`,
**adc** = `01_ADC_Test/adc_bsp.cpp`,
**sleep** = `11_RTC_Sleep_Test/src/power/board_power_bsp.cpp`.
Every pin was also checked against the schematic.

| Function | GPIO | Source |
|---|---|---|
| **Buttons** (pressed = low) | | |
| BOOT | 0 | config |
| PWR | 18 | config |
| **Power** | | |
| Battery power hold (high = stay on) | 17 | config, schematic `BAT_Control` |
| Battery voltage (ADC, reading × 2) | 4 | adc, schematic `BAT_ADC` |
| Screen supply (low = on) | 6 | config, schematic `EPD3V3_EN` |
| Sound chip and amplifier supply (low = on) | 42 | config, schematic `PA_EN` |
| Green light (low = on) | 3 | schematic `LED_G` |
| Clock chip alarm (low = alarm) | 5 | sleep, schematic `RTC_INT` |
| **E-paper screen** 200×200, SPI | | |
| MOSI | 13 | config |
| SCK | 12 | config |
| CS | 11 | config |
| DC | 10 | config |
| RST | 9 | config |
| BUSY (high = busy) | 8 | config |
| **I2C** (sound chip, clock chip, sensor) | | |
| SDA | 47 | config |
| SCL | 48 | config |
| **I2S audio** | | |
| MCLK | 14 | audio |
| BCLK | 15 | audio |
| WS / LRCK | 38 | audio |
| DIN (from the microphone) | 16 | audio |
| DOUT (to the speaker) | 45 | audio |
| Speaker amplifier enable (high = on) | 46 | audio |
| **microSD**, SD_MMC with one data wire | | |
| CLK | 39 | sd |
| CMD | 41 | sd |
| D0 | 40 | sd |

I2C addresses: ES8311 sound chip `0x18`, PCF85063 clock chip `0x51`, SHTC3
temperature and humidity sensor `0x70`.

Not connected to the ESP32: the charger's status (so the firmware cannot tell
whether the battery is charging), and SD card data wires 1 to 3 (so the card
runs in the slower "1-bit" mode, which is plenty for 32KB of audio a second).

## The lights beside the USB socket

One part holding two lights (schematic part `L2`):

- **Red** is wired to the charger chip (ETA6098 `STAT`). The firmware cannot
  control or read it. It shows charging.
- **Green** is on GPIO 3 and belongs to the firmware.

Red and green on together look yellow. Waveshare's factory firmware blinks
the green light a few times a second (`LED_PIN` in
`examples/ESP-IDF/V2/11_FactoryProgram/components/app/user_app.cpp`), so
with the red light on the pair appears to **flash yellow and red**. That is
what Jake's board was doing out of the box; it is normal. SoundGeezer uses
the green light as a "recording" light instead.

## The power button and battery

From the schematic's `VBAT` block:

- Pressing PWR connects the battery to the board directly, for as long as it
  is held, and pulls GPIO 18 low so the firmware can read it.
- GPIO 17 high keeps the battery connected after PWR is let go. The firmware
  sets it high first thing. Setting it low is "power off": the board dies as
  soon as PWR is released.
- On USB power the board is powered whatever GPIO 17 does, and the battery
  is disconnected from the board's supply while it charges.
- **Deep sleep:** GPIO 17 has to be frozen high through deep sleep
  (`gpio_hold_en`), or the board cuts its own power and the timed wake for
  the 12:00 / 00:00 sync never happens. Waveshare's sleep example does the
  same. The firmware also freezes the screen and sound supplies off.
- GPIO 0 and 18 can both wake the chip from deep sleep.

Battery voltage: two 200K resistors halve it, so volts = ADC millivolts × 2.
The firmware turns that into coarse steps: below 3.52V = 1%, 3.64V = 20%,
3.76V = 40%, 3.88V = 60%, 4.0V = 80%, else 100%.

## The clock chip

A PCF85063 with its own crystal. It is powered from the battery directly
(through a diode, not through the power switch), so it keeps the time while
the board is off or asleep. Unplug the battery and it stops.

The chip sets a flag when its clock has stopped. The firmware reads that flag
at start-up: flag set means the time is unknown until the next sync. The chip
is kept on UTC and corrected from the internet at every sync.

Its alarm output is on GPIO 5 and could wake the board from deep sleep more
accurately than the ESP32's own timer. Not used yet.

## The e-paper screen

A 1.54 inch, 200×200, black-and-white panel with an SSD1681 controller. The
firmware's driver (`firmware/src/epd_panel.cpp`) follows the command sequence
in Waveshare's
`07_BATT_PWR_Test/src/display/epaper_driver_bsp.cpp`, including the two
waveform tables, which were compared byte for byte.

| | Full refresh | Partial refresh |
|---|---|---|
| Looks like | Whole screen flashes black and white | Picture just changes |
| Takes (typical for this kind of panel; not measured here) | About 2 seconds | About a third of a second |
| Ghosting | Clears it | Adds a little each time |

The screen has its own supply switch (GPIO 6). With it off the picture
stays. After the supply has been off, the first update must be a full one.

## Sound

One ES8311 chip does both directions. The microphone is an ordinary analogue
one wired to the chip's input; the speaker is driven through a small
amplifier with its own enable pin (GPIO 46).

GPIO 42 switches the supply for the amplifier **and** the sound chip's
digital side. Waveshare's examples switch it on before touching I2C at all,
even for the clock chip, so the firmware does too.

The chip sends 16kHz, 16-bit stereo over I2S; the firmware keeps the left
channel. Microphone gain is the chip's built-in 30dB plus 12dB, a guess to be
tuned (`kMicGain` in `firmware/src/audio_io.cpp`).

## Still to confirm on the real board

1. **The screen works and is the right way up.** If not: `kRotation` in
   `firmware/src/screen.cpp`.
2. **Which physical button is BOOT and which is PWR.** The self-test screen
   shows each as it is pressed.
3. **Microphone level and channel.** `kMicGain` and `kMicChannel` in
   `firmware/src/audio_io.cpp`.
4. **The green light's sense** (the schematic says low = on).
5. **SD card in 1-bit mode** mounts and keeps up with a long recording.
6. **Deep sleep on battery** with GPIO 17 frozen: does the board stay on and
   wake on the timer?
7. **How long a partial refresh really takes**, and how many can be done
   before the ghosting needs a clean redraw (`kPartialsBeforeClean`).
8. **Speaker volume** that is comfortable for the beeps and the chirrup.
9. **SD card detect.** No card-detect pin is used, so "no card" is detected
   by the mount failing.
