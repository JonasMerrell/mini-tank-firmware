# Mini Excavator: nice!nano (CircuitPython), 2S pack, 2 continuous-rotation
# drive servos (MG90D) + 4 positional arm servos (SG90), driven from the
# Bluefruit Connect app: Controller -> Control Pad.
#
# Button 4 cycles the mode:  DRIVE -> ARM A -> ARM B -> DRIVE ...
#
#   DRIVE   up/down forward/back, left/right spin, up+left etc. curve,
#           1 / 2 / 3 slow / medium / full speed
#   ARM A   up/down boom, left/right swing (turret)
#   ARM B   up/down stick, left/right bucket curl
#           (in ARM modes 1 / 2 / 3 set how fast the joints move)
#
# The arm joints move at a fixed rate while a button is held and stop where
# you let go, so every move is ramped (no current spike from a full-speed
# jump). Joint limits are below; tune them on the real arm.
#
# Wiring (all servo grounds and the nano GND to pack -):
#   left drive  P0.17   right drive P0.20   (5 V regulator 1)
#   swing       P0.22   boom        P0.24   (5 V regulator 2)
#   stick       P1.00   bucket      P0.11   (5 V regulator 2)
#   nano        USB-C pigtail from 5 V regulator 3 (nothing on B+/RAW)
#   battery     pack + -> 220k -> P0.31 -> 100k -> GND  (8.4 V reads 2.63 V)
#
# Battery: below ARM_CUTOFF the arm freezes, below DRIVE_CUTOFF everything
# stops. The voltage is sent over BLE UART every 5 s (Bluefruit: UART screen).

import time
import board
import pwmio
import analogio
from adafruit_motor import servo
from adafruit_ble import BLERadio
from adafruit_ble.advertising.standard import ProvideServicesAdvertisement
from adafruit_ble.services.nordic import UARTService
from adafruit_bluefruit_connect.packet import Packet
from adafruit_bluefruit_connect.button_packet import ButtonPacket

# --- drive trim: tune until each servo stands still at throttle 0 ----------
LEFT_TRIM, RIGHT_TRIM = 0.0, 0.0
LEFT_DIR, RIGHT_DIR = 1, -1  # servos face opposite ways, so one is reversed

# --- arm: (pin, start angle, min, max, direction) -------------------------
JOINTS = {
    "swing":  (board.P0_22, 90, 10, 170, 1),
    "boom":   (board.P0_24, 130, 60, 170, 1),
    "stick":  (board.P1_00, 60, 20, 160, 1),
    "bucket": (board.P0_11, 80, 10, 170, 1),
}
ARM_RATES = {"1": 30.0, "2": 60.0, "3": 120.0}  # degrees per second

# --- battery ----------------------------------------------------------------
DIVIDER = (220 + 100) / 100  # pack volts per ADC volt
ARM_CUTOFF = 6.4             # 3.2 V/cell
DRIVE_CUTOFF = 6.0           # 3.0 V/cell
batt_pin = analogio.AnalogIn(board.P0_31)


def battery_volts():
    return batt_pin.value / 65535 * batt_pin.reference_voltage * DIVIDER


left = servo.ContinuousServo(pwmio.PWMOut(board.P0_17, frequency=50),
                             min_pulse=1000, max_pulse=2000)
right = servo.ContinuousServo(pwmio.PWMOut(board.P0_20, frequency=50),
                              min_pulse=1000, max_pulse=2000)

arm = {}
angle = {}
for name, (pin, start, lo, hi, d) in JOINTS.items():
    arm[name] = servo.Servo(pwmio.PWMOut(pin, frequency=50),
                            min_pulse=500, max_pulse=2400)
    angle[name] = float(start)
    arm[name].angle = start


def clamp(v, lo=-1.0, hi=1.0):
    return max(lo, min(hi, v))


def drive(fwd, turn):
    """fwd, turn in -1..1 -> tank mix. Throttle exactly 0 = stop."""
    l, r = clamp(fwd + turn), clamp(fwd - turn)
    left.throttle = clamp(l * LEFT_DIR + LEFT_TRIM) if l else LEFT_TRIM
    right.throttle = clamp(r * RIGHT_DIR + RIGHT_TRIM) if r else RIGHT_TRIM


def move_joint(name, direction, dt):
    _, _, lo, hi, d = JOINTS[name]
    new = clamp(angle[name] + direction * d * arm_rate * dt, lo, hi)
    if new != angle[name]:
        angle[name] = new
        arm[name].angle = new


ble = BLERadio()
ble.name = "MiniDigger"
uart = UARTService()
adv = ProvideServicesAdvertisement(uart)

MODES = ("DRIVE", "ARM A", "ARM B")
mode = 0
speed = 0.6
arm_rate = ARM_RATES["2"]
held = set()
last_report = 0.0
volts = battery_volts()


def say(text):
    if ble.connected:
        uart.write((text + "\n").encode())


drive(0, 0)
while True:
    ble.start_advertising(adv)
    while not ble.connected:
        pass
    ble.stop_advertising()
    say("mode " + MODES[mode])
    last = time.monotonic()

    while ble.connected:
        now = time.monotonic()
        dt, last = now - last, now

        if uart.in_waiting:
            try:
                pkt = Packet.from_stream(uart)
            except ValueError:
                pkt = None
            if isinstance(pkt, ButtonPacket):
                if pkt.pressed:
                    held.add(pkt.button)
                else:
                    held.discard(pkt.button)
                if pkt.pressed and pkt.button == "4":
                    mode = (mode + 1) % len(MODES)
                    drive(0, 0)
                    say("mode " + MODES[mode])
                elif pkt.pressed and pkt.button in ("1", "2", "3"):
                    if MODES[mode] == "DRIVE":
                        speed = {"1": 0.35, "2": 0.6, "3": 1.0}[pkt.button]
                    else:
                        arm_rate = ARM_RATES[pkt.button]

        # battery, smoothed
        volts = volts * 0.9 + battery_volts() * 0.1
        if now - last_report > 5:
            last_report = now
            say("battery %.2f V" % volts)

        up_down = (ButtonPacket.UP in held) - (ButtonPacket.DOWN in held)
        left_right = (ButtonPacket.RIGHT in held) - (ButtonPacket.LEFT in held)

        if volts < DRIVE_CUTOFF:
            drive(0, 0)
        elif MODES[mode] == "DRIVE":
            if up_down:  # curve while driving: inner track slows, doesn't reverse
                drive(up_down * speed, left_right * speed * 0.5)
            else:  # spin on the spot
                drive(0, left_right * speed)
        elif volts >= ARM_CUTOFF:
            if MODES[mode] == "ARM A":
                move_joint("boom", up_down, dt)
                move_joint("swing", left_right, dt)
            else:
                move_joint("stick", up_down, dt)
                move_joint("bucket", left_right, dt)

        time.sleep(0.02)

    # connection lost: stop driving; the arm holds where it is
    held.clear()
    drive(0, 0)
