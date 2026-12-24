# Mini Tank firmware

**This is the old servo version** (two MG90D servos on GPIO5 and GPIO6, printed base v2), copied
from version 1.0.0 (the commit this branch starts from). Changes since: failsafe timing fix, game controller through the phone (see
../firmware/README.md, "Game controller"), and battery sensing is off (`HAS_BATT_SENSE` in src/config.h) because the divider
isn't wired: the battery parts below don't apply, use a LiPo alarm. ../firmware is for the N20 motor versions and doesn't drive servos.

ESP32-C3 Super Mini firmware for the Mini Tank base: two MG90D continuous-rotation
servos on the tracks, driven from a phone browser over Wi-Fi. There's no app to install.

- The tank runs its own Wi-Fi access point, or joins your home network if you set one, and
  serves a single web page with a touch stick ("Stick" = arcade mixing) or two thumb rails
  ("Tank" = one per track), a battery readout and all settings.
- Control goes over a WebSocket. The page sends a command every 50 ms (more often while
  your finger moves), so typical latency is about 10–30 ms.
- Safety:
  - Stop pulses go out within milliseconds of boot.
  - Failsafe stop if no control message arrives for 300 ms.
  - Immediate stop when the last phone disconnects or the page goes to the background.
  - Low-battery warning at 6.8 V and driving cutoff at 6.4 V (both adjustable). The cutoff
    needs 2 s below the threshold and latches until the pack is charged.
  - Speed limit, expo and an acceleration ramp.
- Per-servo trim (stop point and deadband) and direction, set from the page and stored in NVS.
- The excavator arm is scaffolded (`src/arm.cpp`, `ENABLE_ARM` in `src/config.h`) but off:
  nothing drives GPIO7/10/0/1.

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

The extra ~60 mA is small next to two servos pulling 100–700 mA each. Being able to drive
from any phone, including iPhones, without installing anything decides it. BLE could
be added later as a second input that calls the same `drive::arcade()`/`drive::tank()`.

## Wiring

```
2S pack + ──(BMS)──┬── IP2326 BAT+ (charger)
                   ├── switch ── buck IN+ ──> buck OUT 5 V ──┬── C3 "5V" pin
                   │                                          ├── servo L red
                   │                                          └── servo R red
                   └── 100k ──┬── C3 GPIO4   (battery sense)
                              ├── 33k ── GND
                              └── 100 nF ── GND  (recommended, at the pin)
pack − / BMS P− ── buck IN− ── buck OUT− ── C3 GND ── servo browns ── 33k bottom

C3 GPIO5 ── servo L signal (orange)       C3 GPIO6 ── servo R signal (orange)
C3 GPIO8 = onboard LED (no wiring)
Reserved, leave unconnected for now: GPIO7 swing, GPIO10 boom, GPIO0 stick, GPIO1 bucket
```

Notes:
- Power the C3 from the buck's 5 V into its **5V** pin. Don't also feed its 3V3 pin.
- On most Super Minis the USB-C VBUS is tied straight to the 5V pin (no diode), so with
  the pack switched on and a USB cable in the C3, the buck and the PC's USB port push against
  each other. Switch the tank **off** before plugging USB into the C3 for flashing or the
  console (the servos then stay unpowered, which is what you want on the bench anyway). If
  you need both at once, check your board for a diode first, or add a Schottky diode
  between the buck output and the C3's 5V pin. The IP2326 charge port is separate and fine.
- All grounds common. Run the servo power straight from the buck, not through the C3 board.
- Put a 470–1000 µF capacitor across the buck output near the servo connectors. The two
  MG90D stall currents (~700 mA each) can brown out the C3 otherwise.
- The divider puts 8.4 V at 2.08 V on GPIO4, inside the C3 ADC's accurate range at 11 dB.
  It draws 63 µA from the pack all the time. If that's on the pack side of the switch, it
  takes about 4 years to drain a 2500 mAh pack, so that's fine. Put it after the switch if you
  want zero drain.
- GPIO8 is a strapping pin (the onboard LED). It's fine as an output, but don't add a pull-down.

## Build & flash

The toolchain is already installed in your home directory (`~/.platformio`, `pio` is on PATH via
`~/.local/bin`).

```bash
cd ~/build/mini-tank/firmware
pio run                    # build only
pio run -t upload          # build + flash over the C3's USB-C
pio device monitor         # serial console at 115200, type "help"
```

- The C3 Super Mini shows up as `/dev/ttyACM0` (native USB Serial/JTAG). Your user isn't in
  the `dialout` group yet, so the first time run `sudo usermod -aG dialout jonas` and log out
  and back in (or flash with `sudo`, not recommended).
- If the upload can't connect (blank board, or a crashed sketch holding USB): hold **BOOT**,
  tap **RESET**, release BOOT, run `pio run -t upload` again, then tap RESET.
- Use a USB-C cable that carries data.
- Editing the page: change `web/index.html`. The build regenerates `src/index_html.h`
  (gzipped) automatically (`tools/embed_html.py`).
- Host unit test of the drive logic (failsafe, ramp, trim, reverse, test/trim modes):
  `g++ -std=c++17 -I test/host -I src test/host/test_drive.cpp src/drive.cpp -o /tmp/t && /tmp/t`

If you'd rather use arduino-cli: install the `esp32:esp32` core, add the AsyncTCP,
ESPAsyncWebServer (ESP32Async) and ArduinoJson libraries, put the `src/` files into a
sketch folder with `main.cpp` renamed to `mini-tank.ino`, run `python3 tools/embed_html.py`
first, and build with `--fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc`. PlatformIO is the tested path.

## Updating over Wi-Fi

Works once 1.1.0 or later has been flashed over USB. Stop the tank, open the page, Settings → Firmware update, choose
`.pio/build/c3/firmware.bin` (not a merged USB file) and enter the tank's Wi-Fi password. Or from a computer on the tank's Wi-Fi:

    curl -H "X-Pass: minitank" -F f=@.pio/build/c3/firmware.bin http://192.168.4.1/update

The new firmware goes into the spare slot, so a failed or interrupted upload leaves the old one running. Files for the motor
version, damaged files and merged files are refused. Firmware that is accepted but doesn't start needs USB. Settings are kept.
Check of the file rules: `test/host/test_ota.cpp`.

## Connecting the phone

1. Power on. The LED blinks slowly while it waits for a phone (fast flicker for up to 12 s
   at boot means it's trying your home network).
2. Join Wi-Fi **MiniTank-XXXX** (XXXX = end of the chip's MAC), password **minitank**.
   The serial console prints the exact name at boot.
3. Open **http://192.168.4.1** (type `http://`; some phones try https first).
   - Android may say "no internet, stay connected?": say yes / keep.
   - iPhone: add the page to the Home Screen to get it full screen without the address bar.
4. The dot top left turns green when connected. The LED goes solid.

Home network instead: Settings → Wi-Fi, enter SSID + password, "Save Wi-Fi & reboot". Then
it's on http://minitank.local (or the IP the console/router shows). If the network isn't found
at boot it falls back to the access point. Serial alternative: `wifi MySSID mypassword`, `reboot`.
Change the AP password there too (please do).

## First power-up checklist

Do this with the **tracks off the table**: tank on a box, sprockets free to spin.

1. **No pack, USB only.** Flash, open `pio device monitor`. You should see
   `Mini Tank firmware 1.0.0`, the Wi-Fi line and `battery 0.xx V (nopack)`.
   The servos are unpowered (the buck has no input), so nothing moves.
2. **Check the divider before connecting it to the C3.** With the pack in, measure the
   divider midpoint: it must be ≤ 2.1 V at 8.4 V (about 0.248 × pack). If it reads near pack
   voltage, a resistor is swapped or missing. Fix it before connecting GPIO4, because more than
   3.6 V there kills the pin.
3. **Buck output.** Pack in, switch on, servos and C3 *disconnected*: buck out must read
   5.0–5.2 V. (Some 3 A bucks ship set to a higher voltage. More than 6 V will cook MG90Ds.)
4. **Connect everything, switch on.** The LED lights, then blinks slowly. The servos should
   be still or creep slowly (trim not done yet). They must **not** run at speed. If one
   spins fast, switch off and check the signal wire is on the right pin.
5. **Battery reading.** Console `status` or the page header vs. a multimeter on the pack. If
   it's off by more than ~0.05 V: Settings → Battery → enter the multimeter reading →
   Calibrate → Save.
6. **Connect the phone** (above), push the stick gently forward. Both tracks should move
   the tank *forward*. If one runs backwards: Settings → Servo trim → tick/untick
   *Reversed* for that side. If the left stick turns it right, both sides are swapped. Swap
   the two signal wires, or reverse both and swap the wires, whichever matches.
7. **Failsafe test.** Hold the stick forward and switch the phone's Wi-Fi off, or lock the
   phone. The tracks must stop within ~0.3 s.
8. Do the **servo trim** below, then **Save to tank**, power-cycle and check that the trim
   stuck (Settings shows the same centre values).
9. Put it on the floor. Start with the speed limit at ~50 %, then raise it.

## Servo trim (stop point)

MG90Ds stop on a band of pulse widths, not a single value. It's roughly 1500 µs ± a few, and
it differs per servo. Find the middle of each servo's band:

1. Tracks off the table, phone connected, **Settings → Servo trim & direction** open. While
   that section is open both servos get only their stop pulse (footer shows `TRIM MODE`).
2. For the **left** track:
   - Tap **+1** (or +10 to go faster) until the sprocket *just* starts creeping forward. Tap
     **Creeps fwd**.
   - Tap **−1/−10** past the still zone until it *just* creeps backward. Tap **Creeps back**.
   - Tap **Use midpoint**. That sets the centre to the middle of the band and the deadband to
     about half the band width, so the smallest stick movement starts the track instead of
     doing nothing.
3. Same for the **right** track.
4. **Test ◀ / ▶** runs one track at 30 % for 1 s, to check direction and that both run at
   a similar speed.
5. **Save to tank** (otherwise it's lost at power-off).

If it still creeps a little when stopped (temperature and battery voltage shift the stop point
slightly), enable **Cut servo pulses when stopped** under Driving. Then the servos get no
signal at all once stopped for 0.3 s, and an MG90D with no signal doesn't move.

Console equivalents: `trim L 1503`, `dead L 12`, `rev R 1`, `test L 0.3`, `save`.

## Settings reference

| Setting | Default | Meaning |
|---|---|---|
| Speed limit | 70 % | Full stick = this fraction of full servo speed (also the quick slider in the header) |
| Expo | 30 % | Softens the stick near centre: `(1−e)·x + e·x³` |
| Turn rate | 70 % | How hard full sideways stick turns, in Stick mode |
| Acceleration | 250 ms | Time from stop to full. Slowing down and stopping are always immediate |
| Cut pulses when stopped | off | Kills trim creep, see above |
| Warn / stop | 6.8 / 6.4 V | Filtered pack voltage, must stay below it for 2 s. Cutoff releases once the pack is above stop + 0.6 V (i.e. charged) |
| Trim | 1500 µs, deadband 0, span 500 | Per servo. Right servo reversed by default |

Settings changed on the page apply immediately, and **Save to tank** writes them to NVS.
**Revert** reloads what's saved. The Wi-Fi settings save separately (with a reboot).

## LED

| LED | Meaning |
|---|---|
| fast flicker at boot | trying to join the home network |
| slow blink (1 Hz) | no phone connected |
| solid | phone connected (the page sends 20 Hz even when idle) |
| solid with a short dip every 2 s | phone connected but not sending (page in the background): failsafe holding the stop |
| double blink | low battery (≤ 6.8 V) |
| fast blink (5 Hz) | battery cutoff: driving disabled, charge the pack |

## Protocol (for adding things later)

WebSocket `ws://<tank>/ws`, JSON text frames. The serial console accepts the same lines.

Phone → tank: `{"t":"d","x":0.2,"y":0.8}` stick · `{"t":"k","l":0.5,"r":0.5}` tank ·
`{"t":"p"}` keep-alive · `{"t":"stop"}` · `{"t":"cal"}` trim mode for 1 s ·
`{"t":"test","ch":0,"v":0.3,"ms":1000}` · `{"t":"set","cfg":{...}}` partial settings ·
`save` / `load` / `defaults` / `reboot` / `hello` · `{"t":"bcal","v":7.85}` ·
`{"t":"wifi","ssid":"","pass":"","ap_pass":""}` · `{"t":"arm","v":[swing,boom,stick,bucket]}` (arm builds only).

Tank → phone: `{"t":"st",...}` every 200 ms (volts, %, battery state, output µs, failsafe,
trim/test mode, phone count) · `{"t":"cfg",...}` settings + Wi-Fi info on connect and after
changes · `{"t":"msg","text":...}`. `GET /api/status` gives a small JSON for curl.

## Adding the excavator arm later

1. Set `#define ENABLE_ARM 1` in `src/config.h` (or build with
   `PLATFORMIO_BUILD_FLAGS=-DENABLE_ARM=1 pio run`).
2. Check the joint table in `src/arm.cpp` (start angle, limits, max rate, direction)
   against the real arm, starting with the servo horns off.
3. Add arm controls to `web/index.html` that send `{"t":"arm","v":[...]}` at 20 Hz. The
   firmware moves joints at a rate (it holds position when you let go), holds on failsafe,
   and freezes the arm already at the low-battery *warning*.
4. The SG90s need their own 5 V supply headroom: 4 × SG90 + 2 × MG90D can exceed 3 A at stall.

## Files

```
platformio.ini          build config (ESP32 Arduino core 2.0.17 via espressif32 6.x)
src/config.h            pins, PWM, timing, thresholds, Wi-Fi defaults
src/main.cpp            setup/loop, LED, serial console
src/drive.*             mixing, expo, speed limit, ramp, failsafe, trim/test modes
src/servo_out.h         50 Hz LEDC servo output in µs (shared by drive and arm)
src/battery.*           filtered pack voltage, warn/cutoff state, calibration
src/settings.*          NVS-stored settings + JSON
src/net.*               Wi-Fi AP/STA, mDNS, web server, WebSocket, command handler
src/arm.*               excavator arm scaffold (off)
web/index.html          the phone page (source of src/index_html.h)
tools/embed_html.py     pre-build: gzip the page into a header
test/host/              host-side drive logic test
```
