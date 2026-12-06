# ESP32 GC9A01 Engine Gauge

A round, watch-style engine gauge with built-in cruise control, for older OBD2 cars. An ESP32
reads engine data from a Bluetooth ELM327 adapter and shows it on a 1.28" 240×240 GC9A01
display, drawn with LVGL 9. The same ESP32 drives a throttle servo for cruise control.

Built and tested for a **Hyundai Accent LC 1.5 SOHC petrol** (K-line OBD2), but any OBD2 car
that works with an ELM327 app should work.

![Dashboard layout](docs/dashboard.svg)

## Features

- **Big RPM** in the centre, turning red past the redline
- **Four edge arcs**: timing advance (top), manifold pressure, MAP (bottom; shows the cruise throttle % while cruise is on), coolant temperature (left, red)
  and intake air temperature (right)
- **Coolant optimum marks**: two white ticks on the coolant arc at 78 °C (thermostat opens) and
  95 °C. Fill ending between them = engine at its best temperature
- **Three rings**: throttle (outer, yellow), battery voltage (middle, blue) and **long-term fuel trim** (inner, green; centred on 0 at the top, fills clockwise when the engine runs lean and anticlockwise when rich)
- **Values beside the rings**: throttle, battery voltage, **fuel consumption** and fuel trim (`FT +3`%), numbers in
  a larger font with smaller units (`+3`%, `14.2`V)
- **Fuel consumption**: km/L while moving, L/h when stopped, estimated from MAP, intake air
  temperature and RPM (no fuel-rate sensor needed)
- **Check-engine light**: the "RPM" caption is replaced by the trouble code, e.g. `⚠ P0301 +1`
- **Connection status**: Bluetooth icon pulses blue while looking for the adapter, turns solid orange
  when the adapter is connected but the car is not answering (ignition off), and solid green when
  reading the car
- **Smooth on a slow bus**: RPM is polled most often, and every value glides between readings like a needle
- **Demo mode**: if the adapter isn't connected after 15 s, a realistic simulated drive plays
  (including cruise control on the highway stretches) while it keeps retrying in the background.
  Can be switched off, or set to always on, from the web page
- **Cruise control**: a servo holds the throttle, set with a rotary encoder; the brake releases
  it. While it holds the throttle, a yellow `CRUISE` pill shows right of the Bluetooth icon
- **Startup sweep**: every gauge rises to full and back, like a car's instrument cluster
- **Updates and settings over WiFi**: at startup the gauge briefly looks for your WiFi; if found,
  a web page lets you upload new firmware, rotate the screen and change the arc and ring colours
- **Self-recovery**: a watchdog restarts the ESP32 if anything freezes, with the throttle servo
  back at idle; the Serial Monitor shows why it restarted

## Hardware

| Part | Notes |
|---|---|
| ESP32 DevKit V1 (ESP32-WROOM-32) | Any classic ESP32 works. ESP32-S3/C3 have no Bluetooth Classic. |
| GC9A01 1.28" round display, 240×240, SPI | 7-pin module: VCC GND SCL SDA DC CS RST |
| ELM327 **Bluetooth Classic v1.5** adapter | BLE-only adapters are not supported. Cheap "v2.1" clones are often unreliable. |
| Jumper wires, breadboard | Keep display wires short (under ~10 cm) |
| Cruise control: servo, rotary encoder with push button, brake signal | Brake signal from the 12 V brake light through a voltage divider to 3.3 V |

## Wiring

![Wiring diagram](docs/wiring.svg)

| Display pin | ESP32 pin | Purpose |
|---|---|---|
| VCC | **3V3** | Power (3.3 V, not 5 V) |
| GND | **GND** | Ground |
| SCL | **GPIO 14** (D14) | SPI clock |
| SDA | **GPIO 13** (D13) | SPI data (MOSI) |
| DC | **GPIO 27** (D27) | Data / command select |
| CS | **GPIO 26** (D26) | Chip select |
| RST | **3V3** | Held high; the display is reset by software |

The display uses the ESP32's second SPI bus (HSPI), keeping GPIO 18, 19, 21, 22 and 23 free for
the cruise control (encoder, brake input and servo). GPIO 25, 32 and 33 are still free.


## Software setup

### 1. Arduino IDE and libraries

- **Arduino IDE 2.x** with the **esp32 by Espressif** board package (tested with 3.3.3)
- **lvgl** 9.6.0 (Library Manager)
- **TFT_eSPI** 2.5.43 (Library Manager)
- **ESP32Servo** 3.2.1 (Library Manager), for the cruise control servo

### 2. Configure TFT_eSPI (display driver)

In `Documents/Arduino/libraries/TFT_eSPI/User_Setup_Select.h`, enable only:

```cpp
#include <User_Setups/Setup200_GC9A01.h>
```

In `User_Setups/Setup200_GC9A01.h`, set the pins to match the wiring above, use the second SPI
bus, lower the SPI speed, and comment out TFT_eSPI's own fonts (`LOAD_GLCD` … `LOAD_GFXFF`,
`SMOOTH_FONT`), which LVGL doesn't use (saves ~20 KB of flash):

```cpp
#define USE_HSPI_PORT
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_CS   26
#define TFT_DC   27
#define SPI_FREQUENCY  20000000   // 27 MHz caused "glitter" noise on jumper wires
```

> These files live inside the library folder, so **updating TFT_eSPI overwrites them**. Re-check
> after every library update.

### 3. Configure LVGL (`lv_conf.h`)

Copy `libraries/lvgl/lv_conf_template.h` to `libraries/lv_conf.h` (next to the `lvgl` folder) and set:

```cpp
#if 1                                        // first line: enable the file
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB   // use the ESP32 heap instead of a fixed 64 KB pool
#define LV_USE_TFT_ESPI      1                // LVGL's TFT_eSPI display driver
#define LV_USE_LOG           0                // off: saves flash (the sketch's own Serial messages stay)
#define LV_USE_ASSERT_NULL   1
#define LV_USE_ASSERT_MALLOC 1
#define LV_ASSERT_HANDLER __builtin_trap();   // reboot with a logged reason instead of freezing
```

**Trim LVGL so the sketch fits the 1.9 MB update slot.** The gauge only uses labels, arcs, lines
and the flex layout. Set all of these to `0`:

- Widgets: `LV_USE_ANIMIMG`, `ARCLABEL`, `BAR`, `BUTTON`, `BUTTONMATRIX`, `CALENDAR`, `CANVAS`,
  `CHART`, `CHECKBOX`, `DROPDOWN`, `IMAGEBUTTON`, `KEYBOARD`, `LED`, `LIST`, `MENU`, `MSGBOX`,
  `ROLLER`, `SCALE`, `SLIDER`, `SPAN`, `SPINBOX`, `SPINNER`, `SWITCH`, `TEXTAREA`, `TABLE`,
  `TABVIEW`, `TILEVIEW`, `WIN`
- Themes and layouts: `LV_USE_THEME_SIMPLE`, `LV_USE_THEME_MONO`, `LV_USE_GRID`
- Colour formats: `LV_DRAW_SW_SUPPORT_RGB565_SWAPPED`, `RGB565A8`, `RGB888`, `XRGB8888`,
  `ARGB8888_PREMULTIPLIED`, `L8`, `AL88`, `I1`
- Other: `LV_USE_OBSERVER`, `LV_USE_TINY_TTF` (the fonts are pre-rendered bitmaps), `LV_USE_LOG`,
  `LV_USE_FONT_PLACEHOLDER`

Keep `LV_USE_ARC`, `LV_USE_LABEL`, `LV_USE_LINE`, `LV_USE_IMAGE`, `LV_USE_FLEX`,
`LV_USE_THEME_DEFAULT`, `LV_FONT_MONTSERRAT_14` and the `RGB565`, `ARGB8888` and `A8` formats on.

### 4. Board settings

| Setting (Tools menu) | Value |
|---|---|
| Board | **ESP32 Dev Module** |
| Partition Scheme | **Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)** |
| Port | The ESP32's COM port |

The default 1.3 MB app partition is too small for LVGL + Bluetooth + WiFi + the fonts. "Minimal
SPIFFS" gives two 1.9 MB app slots, which updates over WiFi need. The "DOIT ESP32 DEVKIT V1"
board profile has no partition option, so use "ESP32 Dev Module" (same chip).

> The first build compiles all of LVGL and takes several minutes. Later builds only recompile
> what changed. Changing `lv_conf.h`, the TFT_eSPI setup or any board setting triggers a full rebuild.

### 5. Secrets

Copy `secrets.example.h` to `secrets.h` (git-ignored) and set the WiFi used for firmware
updates.

## Updating without a cable

At every start the gauge looks for the WiFi in `secrets.h` (home WiFi or a phone hotspot) for
5 seconds, with the WiFi icon pulsing next to "RPM":

- **Found:** the screen switches to **UPDATE MODE** and shows an address such as
  `http://192.168.1.50`. Bluetooth is not started.
- **Not found:** WiFi is switched off, the icon changes to Bluetooth and the gauge starts normally.

To update:

1. In Arduino IDE: **Sketch → Export Compiled Binary**.
2. Open the address on a phone or laptop on the same WiFi. There is no login: anyone on that
   WiFi can update the gauge, so only use a network you trust (your home WiFi or your own hotspot).
3. Choose `esp32-GC9A01-gauge.ino.bin` from the sketch's `build` folder (not the
   `.bootloader`, `.partitions` or `.merged` files) and press **Upload**.
4. The progress shows on the page and on the gauge; it restarts with the new firmware when done.

The new firmware goes into the second app slot, so a failed or interrupted upload leaves the old
version running. The **first** upload after switching to the OTA partition scheme must be done
by cable. To leave update mode without updating, use **Save & show gauge** (below), or turn the
WiFi off and restart the gauge.

### Changing rotation, colours and the OBD adapter

The same page (in update mode) has:

- **Rotation**: 0°, 90°, 180° or 270°, to match how the display is mounted. It turns the screen
  as soon as you save.
- **Demo values**: Off, When the car isn't connected (the default) or Always (no OBD at all).
  Saved in flash; takes effect after "Save & show gauge" or a restart.
- **A colour picker for each arc and ring**: timing advance, MAP, coolant, intake air,
  throttle, battery voltage and fuel trim. The ENG/AIR captions and the ring bullets follow their arc
  or ring.

Buttons:

- **Save & show gauge**: saves, switches WiFi off and returns to the dashboard with the new
  settings, so you can check them straight away.
- **Save only**: saves and stays in update mode.
- **Reset to defaults**: rotation 180° and the original colours (purple, green, red, cyan arcs;
  orange, yellow, blue rings).

Settings are stored in the ESP32's flash, so they survive power-off and firmware updates.
Cruise control is locked to idle while the gauge is in update mode.

**OBD adapter**: shows the Bluetooth adapter address the gauge remembered (from auto-detect),
or that none is remembered, and the saved car protocol (e.g. KWP2000 fast init). **Forget adapter** clears it, together with the remembered car
protocol: on the next start the gauge tries the address in `config.h` first, then scans for an
adapter and remembers the one that answers. Useful after switching to a different adapter or car.

## Cruise control

A servo pulls the throttle; a rotary encoder with a push button sets it. Wiring (fixed, from the
original cruise control build):

| Part | ESP32 pin |
|---|---|
| Encoder CLK | GPIO 18 |
| Encoder DT | GPIO 19 |
| Encoder button | GPIO 21 (to GND when pressed) |
| Brake signal | GPIO 22 (12 V brake light → voltage divider → 3.3 V; LOW = brake pressed) |
| Servo signal | GPIO 23 |

Controls:

| Action | What happens | Gauge shows |
|---|---|---|
| Rotate the encoder | Throttle moves 2° per click | yellow `CRUISE` pill, and the bottom arc turns yellow with a grey `CC 40%` pill instead of MAP |
| **Press** (under 4 s) while cruise holds the throttle | Remembers the position and releases to idle | pill disappears |
| **Press** again (brake released) | Resumes the remembered position; ignored while the brake is pressed | `CRUISE` pill |
| **Hold 4 s** | Saves the current position as the new idle | blue `✓ IDLE SAVED` pill for 2 s |
| **Brake** (held 250 ms) | Remembers the position and releases to idle; a press resumes after the pedal is released | pill disappears |

While a trouble code is shown in place of "RPM", the cruise pill is hidden to keep the row short;
cruise itself keeps working.

Safety measures in the code:

- The servo goes to idle first thing at every power-on and every restart.
- Brake, encoder and button are checked every 1 ms in their own task, running above the screen's
  priority, so drawing never delays the brake. While the brake is held, the encoder can only
  move the throttle back toward idle.
- If the screen loop or the cruise task ever stops for 3 s, the watchdog restarts the ESP32,
  which puts the servo back to idle.
- Cruise is locked to idle while the gauge is in update mode.

The idle position is stored in flash under the same name as the standalone cruise control
sketch, so an idle position saved there carries over. Pins, travel limits and timings are in
`config.h`.

> This code is not a replacement for a mechanical or electrical fail-safe. A brake switch that
> cuts the servo's power directly (for example through a relay) protects you even if the ESP32
> itself fails.

## Configuration (`config.h`)

| Setting | Default | Meaning |
|---|---|---|
| `kDemoMode` | `false` | Default demo setting until one is saved on the web page: `true` = always demo, no car needed |
| `kDemoFallbackMs` | `15000` | Switch to demo after this long without a connection (`0` = never) |
| `OBD_USE_BLUETOOTH` | `1` | `1` = Bluetooth ELM327, `0` = WiFi ELM327 |
| `kObdBluetoothName` / `kObdBluetoothPin` | `"OBDII"` / `"1234"` | Name shown when pairing on a phone, and its PIN (sometimes `0000`) |
| `kObdBluetoothAddress` | `"00:1D:A5:08:26:F5"` | Adapter address tried first (after any remembered one): fast, and works when the adapter does not send its name |
| `kObdAutoDetect` / `kObdAddressPrefix` | `true` / `"00:1D:A5"` | If the address fails 3 times, scan and pick a device named `kObdBluetoothName` or with this address prefix; the working address is remembered in flash |
| `kObdBluetoothSecure` | `false` | `false` = plain link. Many ELM327 clones hang up on a secure (encrypted) connection request |
| `kObdWifiSsid`, `kObdHost`, `kObdPort` | `WiFi_OBDII`, `192.168.0.10`, `35000` | For WiFi adapters |
| `kObdExpectSingleReply` | `true` | Faster replies; set `false` if all values stay at 0 |
| `kRpmRedline` | `6500` | RPM turns red at or above this |
| `kRpmSmoothingMs`, `kOtherSmoothingMs` | `120`, `400` | How quickly values glide to new readings |
| Gauge ranges (`kCoolantMin/Max`, `kMapMax`, …) | see file | Value at an empty and a full arc (coolant: 20–120 °C) |
| `kCoolantOptimumLow` / `kCoolantOptimumHigh` | `78` / `95` | Where the two white ticks sit on the coolant arc |
| `kEngineDisplacementL` | `1.495` | Engine size, for the fuel estimate |
| `kVolumetricEfficiency` | `0.80` | Fuel estimate calibration (see below) |
| `kShowKmPerLAboveKmh` | `5` | Below this speed the fuel line shows L/h instead of km/L |
| `kStartupSweepMs` | `2000` | Length of the startup sweep (`0` = no sweep) |
| `kWatchdogTimeoutMs` | `3000` | Restart if the screen loop or the cruise task stops this long |
| `kUpdateWifiTimeoutMs` | `5000` | How long to look for the update WiFi at startup (`0` = never) |
| `kCruiseEnabled` | `true` | `false` = servo, encoder and brake input are not used at all |
| `kPinEncoderClk` … `kPinServo` | 18, 19, 21, 22, 23 | Cruise control pins |
| `kServoMin` / `kServoMax` / `kServoIdleDefault` | `50` / `178` / `86` | Servo travel limits and the idle position until one is saved |
| `kServoStepDegrees` | `2` | Throttle change per encoder click |
| `kBrakeDebounceMs`, `kBrakeCooldownMs` | `250`, `800` | Brake must read pressed this long; repeat triggers ignored within the cooldown |
| `kShortPressMinMs`, `kSaveIdleHoldMs` | `50`, `4000` | Presses between these times release/resume; holding the full time saves idle |

WiFi details for updates live in `secrets.h`; rotation and colours are set on the web page.

## How it works

### Startup sequence

1. **Watchdog on, throttle servo to idle**, before anything else.
2. Saved settings (rotation, colours) are loaded and the display starts.
3. **Startup sweep** (2 s), while the gauge **looks for the update WiFi** for 5 s (pulsing WiFi icon).
4. WiFi found: **update mode** (web page). Not found: WiFi is switched off to free its RAM, the
   icon changes to Bluetooth and the **OBD connection** starts in the background.
5. Adapter connected (orange icon): the gauge keeps the link open and asks the car every few
   seconds; when it answers, the icon turns green and live data starts.
6. No car data for 15 s: **demo mode** until the car answers.

At every start the Serial Monitor prints why the ESP32 last restarted (`power on`, `WATCHDOG`,
`crash`, `BROWNOUT`…) and then reports free RAM every 5 s.

### Connecting to the car

There is no setup screen. The ESP32 connects on its own using the settings in `config.h`:

1. On power-up it connects to the Bluetooth adapter by address: the last one that worked (remembered in flash), else the one in `config.h`. If that fails 3 times it scans for an adapter (by name, or an `00:1D:A5…` address), and remembers the one that answers. A replacement adapter is found by itself.
2. It sets up the ELM327 (`ATE0 ATL0 ATS0 ATH0 ATAT1`) and auto-detects the protocol (`ATSP0`). If the car doesn't answer, it tries each K-line protocol in turn (KWP2000 fast, KWP2000 slow, ISO 9141-2); the serial log shows each raw `0100` reply. The protocol that works is saved in flash and tried first on the next start; if it fails, every other attempt uses it and the attempts in between try the others.
3. The first request (`0100`) triggers the K-line "bus init", which can take a few seconds.
4. If anything fails it retries every few seconds, forever, so the order in which you plug in the
   adapter, turn on the ignition and power the ESP32 doesn't matter.

The adapter accepts only one connection: **close the OBD app on your phone** (or turn off the
phone's Bluetooth) first.

### Getting smooth RPM from a slow K-line bus

Older cars use K-line (ISO 9141 / KWP2000), which manages only about 8–12 requests per second
in total. Three tricks keep the gauge responsive:

1. **Priority polling** (in a background FreeRTOS task, so the screen never freezes):

   | Value | How often |
   |---|---|
   | RPM | every other request (~5 per second) |
   | Throttle, MAP, speed | ~1 per second each |
   | Coolant, intake air, timing, fuel trim | every 1–2 seconds |
   | Battery voltage (`ATRV`) | once per second, measured by the adapter, so no K-line time |
   | Trouble codes | every 10 seconds |

2. **Faster requests**: a trailing `1` (e.g. `010C1`) tells the ELM327 to reply as soon as the
   answer arrives instead of waiting out a timeout. Adaptive timing (`ATAT1`) shortens it further.
3. **Smoothing**: the screen redraws ~30 times a second and each value glides toward its latest
   reading. RPM is rounded to the nearest 50 so the last digits don't flicker.

PIDs the car doesn't support are detected (`NO DATA`) and skipped after three tries.

### OBD2 values used

| Gauge | PID | Formula |
|---|---|---|
| RPM | `010C` | (A×256 + B) / 4 |
| Long-term fuel trim | `0107` | A × 100 / 128 − 100 % (+ = adding fuel / lean, − = rich) |
| Timing advance | `010E` | A / 2 − 64 ° |
| Coolant temperature | `0105` | A − 40 °C |
| Intake air temperature | `010F` | A − 40 °C |
| MAP | `010B` | A kPa |
| Throttle | `0111` | A × 100 / 255 % |
| Vehicle speed (for km/L) | `010D` | A km/h |
| Battery voltage | `ATRV` | read by the ELM327 at OBD pin 16 |
| Trouble codes | `0101`, `03` | count + first stored code |
| Fuel consumption | — | calculated, see below |

### Fuel consumption estimate

Older ECUs have no fuel-rate PID, so the gauge calculates it from the air the engine breathes
("speed-density"), using values it already reads:

```
air (g/s)  = MAP / (0.287 × (IAT + 273)) × 1.495 L × RPM / 120 × VE
fuel (L/h) = air ÷ 14.7 ÷ 740 g/L × 3600
km/L       = speed ÷ fuel
```

- Shows **km/L** while moving and **L/h** when stopped (below 5 km/h).
- Throttle closed above ~1300 rpm (coasting) = fuel cut-off, shown as `99.9` km/L.
- Smoothed over ~1.5 s, since it jumps with every pedal movement.
- Sanity check for the Accent 1.5: about 0.9 L/h at idle, about 15 km/L at a steady 60 km/h.

**Calibration:** fill the tank, drive normally, and compare the gauge with the real km ÷ litres at
the next fill-up. If the gauge shows *better* economy than reality, raise `kVolumetricEfficiency`
a little (e.g. 0.80 → 0.85); if it shows *worse*, lower it.

## Project structure

```
esp32-GC9A01-gauge.ino   Setup, display driver, main loop (picks real or demo data, smooths it)
config.h                 All user settings
src/
  dashboard.h/.cpp       The whole UI: arcs, rings, labels, colours, layout
  vehicle_data.h         One snapshot of all values shown
  smoothing.h            Makes values glide between readings
  fuel.h                 Fuel consumption estimate (speed-density)
  theme.h/.cpp           Arc and ring colours + screen rotation: defaults, saving to flash
  update_mode.h/.cpp     Startup WiFi check, web page (rotation, colours, firmware upload)
  cruise.h/.cpp          Cruise control: servo, encoder, button, brake (own 1 ms task)
  demo_data.h/.cpp       Simulated drive (5-speed manual, 1.5 L petrol)
  obd/elm327.h/.cpp      ELM327 commands and reply parsing
  obd/obd_reader.h/.cpp  Background task: connection, priority polling
  fonts/                 Montserrat Bold bitmap fonts, stored in flash (no RAM used)
tools/make_fonts.ps1     Regenerates src/fonts/ from tools/Montserrat-Bold.ttf
docs/                    Images used in this README
```

## Troubleshooting

| Symptom | Fix |
|---|---|
| Screen freezes | Check the Serial Monitor: the `RAM:` lines show free memory, and an LVGL error now reboots with a reason instead of freezing |
| Screen shows sparkles / "glitter" | Lower `SPI_FREQUENCY` in `Setup200_GC9A01.h` (20 MHz, or 10 MHz), shorten wires, tie RST to 3V3 |
| `Sketch too big` / `text section exceeds available space` | Board **ESP32 Dev Module** + Partition Scheme **Minimal SPIFFS (1.9MB APP with OTA)** |
| Update page says "No OTA partition" | The board was flashed with a partition scheme without OTA: select Minimal SPIFFS and upload once by cable |
| Bluetooth icon keeps pulsing blue | The adapter isn't connecting: adapter powered? Phone Bluetooth off (it may grab the adapter)? Update WiFi out of range (otherwise it stays in update mode)? Read the `OBD:` lines in the Serial Monitor (115200 baud) |
| Bluetooth icon solid orange | The adapter is connected but the car isn't answering: switch the ignition on. Expected on the bench with no car; the battery voltage still shows |
| Serial Monitor shows `close_by_remote:1` right after connecting | The adapter refuses the link: phone still connected, or it needs `kObdBluetoothSecure = false` (the default) |
| `OBD: no adapter found in the scan` | Adapter powered and not connected to a phone? The scan lists every device it saw (`OBD:   found …`): if your adapter's address starts differently, set `kObdAddressPrefix` or put its address in `kObdBluetoothAddress` |
| Connected (green) but values stay at 0 | Set `kObdExpectSingleReply = false` |
| Values move but the Bluetooth icon is blue or orange | Demo mode: no car data for 15 s. Real data takes over as soon as the car answers |
| Colours look blue in photos | Usually the phone camera on a dark screen; check in person |
| Screen black after a TFT_eSPI library update | The update reset `Setup200_GC9A01.h`: set the pins, `USE_HSPI_PORT` and 20 MHz again (see setup step 2) |
| Serial Monitor says `Last reset: BROWNOUT` | The supply voltage dipped, e.g. while cranking the engine: use a better 5 V supply |
| Serial Monitor says `Last reset: WATCHDOG` | Something froze for 3 s and the gauge restarted itself; send the log lines before the restart |
| Encoder turns the throttle the wrong way | Swap the encoder's CLK and DT wires (or the pin numbers in `config.h`) |
| Servo hits its end stop or doesn't close fully | Adjust `kServoMin` / `kServoMax`, then save a new idle with a 4 s hold |

## Credits

- [LVGL](https://lvgl.io) graphics library
- [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) display driver
- [ESP32Servo](https://github.com/madhephaestus/ESP32Servo) servo library
- Montserrat font by Julieta Ulanovsky, SIL Open Font License 1.1
