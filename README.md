# Mini Tank firmware

Firmware for the Mini Tank base, for an ESP32-C3 Super Mini or a 30-pin ESP32 DevKit V1: two N20 gear
motors on a TB6612FNG driver, driven from a phone browser over Wi-Fi. There's no app to install.

- The tank runs its own Wi-Fi access point, or joins your home network if you set one, and
  serves a single web page with a touch stick ("Stick" = arcade mixing) or two thumb rails
  ("Tank" = one per track), and all settings.
- Control goes over a WebSocket. The page sends a command every 50 ms (more often while
  your finger moves), so typical latency is about 10–30 ms.
- Safety:
  - The motor driver is held asleep (STBY low) through power-up and on failsafe.
  - Failsafe stop if no control message arrives for 300 ms.
  - Immediate stop when the last phone disconnects or the page goes to the background.
  - **No battery monitoring.** The perfboard has no divider, so nothing warns or stops you when the pack is empty. Use a
    LiPo alarm on the balance plug. `HAS_BATT_SENSE` in `src/config.h` turns monitoring back on if you wire `PIN_BATT` (GPIO4, on the DevKit GPIO34).
  - Speed limit, expo and an acceleration ramp.
- Motor voltage is capped at 6 V average (`MOTOR_MAX_V`) on a full pack. Without battery sensing it assumes 8.4 V, so the tank slows a little as the pack drains.
- Per-motor power, starting push and direction, set from the page and stored in NVS.
- The excavator arm is scaffolded (`src/arm.cpp`, `ENABLE_ARM` in `src/config.h`) but off:
  nothing drives the servo pins.

The obsolete CircuitPython `code.py` for the nice!nano is in this repo's first commit
(`git show ff0c0dc:code.py`).

## Why Wi-Fi + web page and not BLE

| | Wi-Fi AP + WebSocket (chosen) | BLE |
|---|---|---|
| Phone side | Any browser, iPhone and Android, nothing to install | Web Bluetooth works only in Chrome on Android/desktop, **not on iPhone** (Safari has none). Otherwise you need an app such as Bluefruit Connect or nRF Toolbox, with their fixed UIs |
| UI | Our own page: stick, battery, trim, settings | The app's generic controls, or write an app |
| Latency | ~10–30 ms, fine for driving | ~15–50 ms (connection interval), similar |
| Range | ~20–40 m at the reduced TX power used | ~10–30 m |
| Power | ~80–100 mA for the C3 with Wi-Fi on | ~20–40 mA |
| Catch | While connected to the tank's AP the phone has no internet unless you join both to home Wi-Fi | Pairing/permission prompts, browser support |

The extra ~60 mA is small next to the two drive motors. Being able to drive
from any phone, including iPhones, without installing anything decides it. BLE could
be added later as a second input that calls the same `drive::arcade()`/`drive::tank()`.

## Wiring

This is the ESP32-C3 version; the DevKit differs only in the table below it.

```
2S LiPo + ── switch ──┬── buck IN+ ──> buck OUT 5 V ──┬── C3 "5V" pin
                      └── driver VM                   └── 5 V on the four servo plugs
LiPo − ── buck IN− / OUT− ── C3 GND ── driver GND ── GND on the servo plugs

TB6612FNG   VCC, PWMA, PWMB ── C3 3V3
            AIN1 ── GPIO5    AIN2 ── GPIO6      AO1, AO2 ── left motor
            BIN1 ── GPIO21   BIN2 ── GPIO20     BO1, BO2 ── right motor
            STBY ── GPIO3
C3 GPIO8 = onboard LED (no wiring)
Servo plugs (signal, 5 V, GND): GPIO0, GPIO1, GPIO10, GPIO7. Hole-by-hole layout: ../perfboard/board_top.png, board_bottom.png
```

ESP32 DevKit V1 (drawings: ../perfboard/devkit_top.png, devkit_bottom.png):

| | ESP32-C3 | DevKit |
|---|---|---|
| Left motor | channel A: AIN1 5, AIN2 6 | channel B: BIN1 22, BIN2 23 |
| Right motor | channel B: BIN1 21, BIN2 20 | channel A: AIN1 19, AIN2 18 |
| STBY | 3 | 21 |
| Servo plugs, left to right | 0, 1, 10, 7 | 32, 33, 25, 26 |
| LED | 8 | 2 (usual for this board, not checked on ours) |
| 5 V from the buck | 5V | VIN |

The DevKit's motor and servo pins are not strapping pins and float at reset (ESP32 datasheet v5.3, table 3-1 and
IO_MUX appendix), so the driver's own 200 kΩ pull-downs keep it asleep until the firmware runs. Leave GPIO0, 2, 5, 12 and 15
unwired: they set how the chip boots.

Notes:
- **VM (battery) and VCC (3.3 V) are next to each other on the driver.** Battery voltage on VCC kills it.
- **STBY goes to its GPIO, not to 3.3 V.** On the C3, GPIO6, 20 and 21 sit high for a moment at power-up; with STBY
  tied high the tank would jump every time it's switched on.
- Solder a 0.1 µF ceramic capacitor across the two terminals of each motor.
- **Never plug in USB while the tank is switched on.** There is no diode, so USB and the buck would feed each other. Unplug any servos too.
- There is no fuse. A short on the board gets the full current of the LiPo.
- GPIO8 is a strapping pin on the C3 (the onboard LED). Don't add a pull-down.

## Build & flash

The toolchain is already installed in your home directory (`~/.platformio`, `pio` is on PATH via
`~/.local/bin`).

```bash
cd ~/build/mini-tank/firmware
pio run                    # build for the C3
pio run -t upload          # build + flash over the C3's USB-C
pio run -e devkit          # the same for the ESP32 DevKit V1
pio run -e devkit -t upload
pio device monitor         # serial console at 115200, type "help"
```

- The C3 Super Mini shows up as `/dev/ttyACM0` (native USB Serial/JTAG). Your user isn't in
  the `dialout` group yet, so the first time run `sudo usermod -aG dialout jonas` and log out
  and back in (or flash with `sudo`, not recommended).
- The DevKit shows up as `/dev/ttyUSB0` (CP2102). If its upload stops at "Connecting...", hold **BOOT** until it starts.
- C3: if the upload can't connect (blank board, or a crashed sketch holding USB): hold **BOOT**,
  tap **RESET**, release BOOT, run `pio run -t upload` again, then tap RESET.
- Use a USB-C cable that carries data.
- Editing the page: change `web/index.html`. The build regenerates `src/index_html.h`
  (gzipped) automatically (`tools/embed_html.py`).
- Host unit test of the drive logic (failsafe, ramp, 6 V cap, power, reverse, test mode, driver sleep):
  `g++ -std=c++17 -I test/host -I src test/host/test_drive.cpp src/drive.cpp -o /tmp/t && /tmp/t`
- Pins in `src/config.h` against both perfboard layouts: `python3 test/host/check_pins.py`
- Phone page test (game controller, touch takeover; needs chromium and node 22+): `node test/host/test_page.mjs`

If you'd rather use arduino-cli: install the `esp32:esp32` core, add the AsyncTCP,
ESPAsyncWebServer (ESP32Async) and ArduinoJson libraries, put the `src/` files into a
sketch folder with `main.cpp` renamed to `mini-tank.ino`, run `python3 tools/embed_html.py`
first, and build with `--fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc`. PlatformIO is the tested path.

## Connecting the phone

1. Power on. The LED blinks slowly while it waits for a phone (fast flicker for up to 12 s
   at boot means it's trying your home network).
2. Join Wi-Fi **MiniTank-XXXX** (XXXX = end of the chip's MAC), password **minitank**.
   To name a tank, use the serial command `name minitank-Jensen` then `reboot`.
   It's stored on the board, so reflashing `firmware.bin` keeps it (a merged USB file erases it).
   The serial console prints the exact name at boot.
3. Open **http://192.168.4.1** (type `http://`; some phones try https first).
   - Android may say "no internet, stay connected?": say yes / keep.
   - iPhone: add the page to the Home Screen to get it full screen without the address bar.
4. The dot top left turns green when connected. The LED goes solid.

Home network instead: Settings → Wi-Fi, enter SSID + password, "Save Wi-Fi & reboot". Then
it's on http://minitank.local (or the IP the console/router shows). If the network isn't found
at boot it falls back to the access point. Serial alternative: `wifi MySSID mypassword`, `reboot`.
Change the AP password there too (please do).

## Game controller

The controller pairs with the **phone**, not the tank, and the page reads it. The C3 only has Bluetooth
Low Energy (the DevKit also has Classic, but this firmware doesn't use it), and most controllers (including the 8BitDo Ultimate 2 Bluetooth, 80ND) use Bluetooth Classic.

1. Slide the switch on the back of the 8BitDo to Bluetooth and pair it in the phone's Bluetooth settings. It shows up as "Pro Controller".
2. Join the tank's Wi-Fi and open the page in **Chrome or Safari**. Firefox blocks controllers on `http://` pages.
3. Press any button. The bottom of the page says *controller ready* once the sticks are centred.

Left stick drives; **Minus / Select** switches to one stick per track and back. Touching the screen controls
takes over. After a touch, a mode switch, settings or a disconnect, let go of the sticks once before driving on.
Settings → Game controller shows live values.

- Keep the page open and set the phone's screen timeout long: if the screen locks, the tank stops.
- If the controller's battery dies or it goes out of range of the phone, the page keeps the last stick position
  **until the phone notices**. The 300 ms failsafe doesn't cover that, because the page is still sending. Test it
  with the tank lifted: hold the stick forward, switch the controller off, and time the stop.

## First power-up checklist

Do this with the **tracks off the table**: tank on a box, sprockets free to spin.

1. **No pack, USB only.** Flash, open `pio device monitor`. You should see
   `Mini Tank firmware 2.1.0`, the Wi-Fi line and `battery 0.00 V (…nosense…)`.
   The motors are unpowered (no pack), so nothing moves.
2. **Check for shorts before the first battery.** Multimeter on beep, switch on, pack out: battery + to −, 5 V to GND and
   3.3 V to GND must not beep. There is no fuse to save the board.
3. **Buck output.** Pack in, switch on, C3 *disconnected*: buck out must read 5.0–5.2 V.
4. **Connect everything, switch on.** The LED lights, then blinks slowly. The motors must stay
   still. If one jumps at switch-on, check the STBY wire (GPIO3, DevKit GPIO21).
5. **Unplug USB before switching on**, every time.
6. **Connect the phone** (above), push the stick gently forward. Both tracks should move
   the tank *forward*. If one runs backwards: Settings → Motors → tick/untick *Reversed* for
   that side. If the left stick turns it right, swap the left and right motor wires.
7. **Failsafe test.** Hold the stick forward and switch the phone's Wi-Fi off, or lock the
   phone. The tracks must stop within ~0.3 s.
8. **Save to tank**, power-cycle and check that the settings stuck.
9. Put it on the floor. Start with the speed limit at ~50 %, then raise it.

## Motor settings

Settings → Motors, tank lifted:

- **Power** (50–100 %): if the tank pulls to one side, turn the faster side down.
- **Starting push** (0–50 %, default 15): the smallest output. Raise it until the track starts
  turning with a very small stick movement.
- **Reversed**, and **Test ◀ / ▶** (one track, 30 %, 1 s).

Then **Save to tank**. Console equivalents: `power L 95`, `start L 15`, `rev R 1`, `test L 0.3`, `save`.
Settings saved by firmware 1.x (servos) are ignored; defaults load instead.

## Settings reference

| Setting | Default | Meaning |
|---|---|---|
| Speed limit | 70 % | Full stick = this fraction of full motor speed (6 V) (also the quick slider in the header) |
| Expo | 30 % | Softens the stick near centre: `(1−e)·x + e·x³` |
| Turn rate | 70 % | How hard full sideways stick turns, in Stick mode |
| Acceleration | 250 ms | Time from stop to full. Slowing down and stopping are always immediate |
| Warn / stop | 6.8 / 6.4 V | Only with `HAS_BATT_SENSE 1`. Filtered pack voltage, must stay below it for 2 s. Cutoff releases once the pack is above stop + 0.6 V (i.e. charged) |
| Motors | power 100 %, starting push 15 % | Per motor. Right motor reversed by default |

Settings changed on the page apply immediately, and **Save to tank** writes them to NVS.
**Revert** reloads what's saved. The Wi-Fi settings save separately (with a reboot).

## LED

| LED | Meaning |
|---|---|
| fast flicker at boot | trying to join the home network |
| slow blink (1 Hz) | no phone connected |
| solid | phone connected (the page sends 20 Hz even when idle) |
| solid with a short dip every 2 s | phone connected but not sending (page in the background): failsafe holding the stop |
| double blink | low battery (≤ 6.8 V), only with battery sensing |
| fast blink (5 Hz) | battery cutoff, only with battery sensing |

## Protocol (for adding things later)

WebSocket `ws://<tank>/ws`, JSON text frames. The serial console accepts the same lines.

Phone → tank: `{"t":"d","x":0.2,"y":0.8}` stick · `{"t":"k","l":0.5,"r":0.5}` tank ·
`{"t":"p"}` keep-alive · `{"t":"stop"}` ·
`{"t":"test","ch":0,"v":0.3,"ms":1000}` · `{"t":"set","cfg":{...}}` partial settings ·
`save` / `load` / `defaults` / `reboot` / `hello` · `{"t":"bcal","v":7.85}` ·
`{"t":"wifi","ssid":"","pass":"","ap_pass":""}` · `{"t":"arm","v":[swing,boom,stick,bucket]}` (arm builds only).

Tank → phone: `{"t":"st",...}` every 200 ms (volts, %, battery state, output %, failsafe,
test mode, phone count) · `{"t":"cfg",...}` settings + Wi-Fi info on connect and after
changes · `{"t":"msg","text":...}`. `GET /api/status` gives a small JSON for curl.

## Adding the excavator arm later

1. Set `#define ENABLE_ARM 1` in `src/config.h` (or build with
   `PLATFORMIO_BUILD_FLAGS=-DENABLE_ARM=1 pio run`).
2. Check the joint table in `src/arm.cpp` (start angle, limits, max rate, direction)
   against the real arm, starting with the servo horns off.
3. Add arm controls to `web/index.html` that send `{"t":"arm","v":[...]}` at 20 Hz. The
   firmware moves joints at a rate (it holds position when you let go), holds on failsafe,
   and freezes the arm already at the low-battery *warning*.
4. The SG90s need their own 5 V supply headroom: 4 × SG90 can pull about 3 A at stall.

## Files

```
platformio.ini          build config (ESP32 Arduino core 2.0.17 via espressif32 6.x)
src/config.h            pins, PWM, timing, thresholds, Wi-Fi defaults
src/main.cpp            setup/loop, LED, serial console
src/drive.*             mixing, expo, speed limit, ramp, failsafe, 6 V cap, test mode
src/motor_out.h         one motor on the TB6612FNG (20 kHz PWM)
src/servo_out.h         50 Hz LEDC servo output in µs (arm only)
src/battery.*           filtered pack voltage, warn/cutoff state, calibration
src/settings.*          NVS-stored settings + JSON
src/net.*               Wi-Fi AP/STA, mDNS, web server, WebSocket, command handler
src/arm.*               excavator arm scaffold (off)
web/index.html          the phone page (source of src/index_html.h)
tools/embed_html.py     pre-build: gzip the page into a header
test/host/              host-side tests: drive logic, phone page, pins
```
