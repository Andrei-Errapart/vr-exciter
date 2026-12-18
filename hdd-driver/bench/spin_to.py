#!/usr/bin/env python3
"""Ramp the spindle to a speed and leave it running there.

    python3 spin_to.py 3000          # from standstill, or from any closed-loop speed
    python3 spin_to.py 450           # change speed; the disc keeps running afterwards
    python3 spin_to.py 0             # stop (E0) and watch the coast-down

From standstill it starts in open loop, goes to 600 rpm, learns (CL10), closes the loop
(C1) and then ramps in closed loop. The ramp rates are the ones of the bench runs of
2026-11-15 and 2026-11-24 (runs/runs.md): up 20 rpm/s to 1800, 15 to 2400, 10 above;
down 20 to 600, 10 to 200, 5 below (closed loop cannot brake, the disc slows on drag).

While it ramps it polls `S` once a second and stops the motor (E0) on a firmware trip,
nFAULT low, VM out of 9.5..16 V, or B below 80 % of the ramp for 2 s; also on Ctrl-C,
SIGHUP or SIGTERM. Once the speed has settled it checks the OPR output (one pulse per
revolution on PB9): it must be running, give trk_rpm / 60 pulses per second for
OPR_WINDOW_S, skip none, and keep its index. Then it exits and the motor keeps running,
with only the firmware's own protection (overcurrent, stall guard K1). A failed OPR check
gives exit code 1 but leaves the motor running; --no-opr skips it. It only warns when
another magnet often shows the weakest swing: that depends on the speed, not on whether
the pulses are right (the labels come from the interval signature and the lock check).

Standard library only (termios), no pyserial. Close any terminal on the port first.
"""
import argparse
import fcntl
import glob
import os
import re
import select
import signal
import sys
import termios
import time
import tty

PORT_GLOB = "/dev/serial/by-id/usb-vr-exciter_hdd-driver_*-if00"
LEARN_RPM = 600                     # open-loop speed for CL / C1 (firmware minimum is 200)
OPEN_LOOP_SETUP = ["L1000", "I1.2", "J1.3", "V7", "A5", "K1", "CT0"]
OPEN_LOOP_RATE = 15
CLOSED_LOOP_SETUP = ["I1.5", "V7"]
UP_RATES = [(1800, 20), (2400, 15), (float("inf"), 10)]   # rpm/s up to this speed
DOWN_RATES = [(600, 20), (200, 10), (0, 5)]               # rpm/s while above this speed
SAFE_RANGE = (150, 3000)            # tested in closed loop; --force to go outside
VM_RANGE = (9.5, 16.0)
OPR_WINDOW_S = 5                    # count OPR pulses over this long once the speed has settled
OPR_MIN_RPM = 60                    # below this the firmware sends no OPR pulses (opr.cpp)
OPR_WARN_OTHER = 0.1                # warn above this share of lock checks with another magnet
                                    # weakest: 0.1 % at 600 rpm, 49 % at 300 rpm (2026-12-18)


class Abort(Exception):
    pass


class OprFail(Exception):
    """The OPR check failed; unlike Abort the motor keeps running."""


def bail(signum, frame):
    raise KeyboardInterrupt(f"signal {signum}")


class Board:
    def __init__(self, path):
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
        try:
            fcntl.flock(self.fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            sys.exit(f"{path} is in use (close tio or the other script first)")
        tty.setraw(self.fd)  # also turns off echo, which would send replies back
        attrs = termios.tcgetattr(self.fd)
        attrs[4] = attrs[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        termios.tcflush(self.fd, termios.TCIFLUSH)
        self.buf = b""
        self.status = None
        self.status_t = None  # when the last status line came in
        self.events = []
        self.t0 = time.time()

    def send(self, cmd):
        os.write(self.fd, (cmd + "\n").encode())

    def pump(self, seconds):
        end = time.time() + seconds
        while (left := end - time.time()) > 0:
            if select.select([self.fd], [], [], left)[0]:
                self.buf += os.read(self.fd, 4096)
            while b"\n" in self.buf:
                raw, self.buf = self.buf.split(b"\n", 1)
                line = raw.decode(errors="replace").strip()
                if re.match(r"(OFF|RUN|ALIGN) ", line):
                    d = dict(re.findall(r"(\w+)=([^ ]+)", line))
                    d["state"] = line.split()[0]
                    self.status = d
                    self.status_t = time.time()
                elif line:
                    self.events.append(line)

    def cmd(self, cmd, wait=0.3):
        """Send a command and return (and print) the lines it answered with."""
        self.events.clear()
        self.send(cmd)
        self.pump(wait)
        replies, self.events = self.events, []
        for r in replies:
            self.say(f"{cmd} -> {r}")
        return replies

    def poll(self):
        """Ask for a status line; return it and any other lines that came in."""
        self.send("S")
        self.pump(1.0)
        events, self.events = self.events, []
        for e in events:
            self.say(f"firmware: {e}")
        return self.status, events

    def say(self, msg):
        print(f"{time.time() - self.t0:6.1f}  {msg}", flush=True)


def num(d, key):
    try:
        return float(d.get(key, "nan"))
    except ValueError:
        return float("nan")


def ramp_of(d):
    return float(d["rpm"].split("/")[0])


def show(b, d):
    b.say(f"{d['state']:5s} {d.get('mode', '?')} ramp {ramp_of(d):6.1f}  trk {num(d, 'trk_rpm'):6.1f}"
          f"  B {num(d, 'apps'):6.1f}  V {num(d, 'Vlim'):4.2f}  iq {num(d, 'iqm'):5.2f}"
          f"  ibus {num(d, 'ibus'):4.2f}  vm {num(d, 'vm'):5.2f}")


class Watch:
    """The watchdog checks of seq_watch.py, run on every poll while the motor is driven."""

    def __init__(self, b):
        self.b = b
        self.low = 0

    def poll(self):
        d, events = self.b.poll()
        if d is None:
            raise Abort("no status line from the board")
        show(self.b, d)
        if any(e.startswith("DISABLED") for e in events) or d["state"] == "OFF":
            raise Abort("the driver is off (firmware trip)")
        if d.get("nFT") == "0":
            raise Abort("nFAULT low")
        if not VM_RANGE[0] <= num(d, "vm") <= VM_RANGE[1]:
            raise Abort(f"VM {num(d, 'vm'):.2f} V out of {VM_RANGE[0]}..{VM_RANGE[1]}")
        ramp = ramp_of(d)
        if d["state"] == "RUN" and ramp > 100 and num(d, "apps") < 0.8 * ramp:
            self.low += 1
            if self.low >= 2:
                raise Abort("B below 80 % of the ramp for 2 s (lost the rotor?)")
        else:
            self.low = 0
        return d


def segments(start, target):
    """Split a ramp into (end rpm, rate) pieces by the speed bands above."""
    out, pos = [], start
    if target > pos:
        for edge, rate in UP_RATES:
            if pos < edge and target > pos:
                pos = min(target, edge)
                out.append((pos, rate))
    else:
        for edge, rate in DOWN_RATES:
            if pos > edge and target < pos:
                pos = max(target, edge)
                out.append((pos, rate))
    return out


def ramp_to(b, w, target, rate):
    b.send(f"F{rate:g}")
    b.cmd(f"R{target:g}")
    d = b.status
    # +60 s: the alignment hold, and the slower A rate the firmware uses near standstill
    deadline = time.time() + abs(target - ramp_of(d)) / rate * 1.5 + 60
    while abs(ramp_of(d) - target) > 0.01:
        if time.time() > deadline:
            raise Abort(f"the ramp did not reach {target} rpm in time")
        d = w.poll()


def settle(b, w, target, key, timeout=60):
    """Wait until the measured speed is within 2 % of the target for 3 polls."""
    good, end = 0, time.time() + timeout
    while good < 3:
        if time.time() > end:
            b.say(f"warning: {key} has not settled at {target} rpm within {timeout} s")
            return
        d = w.poll()
        good = good + 1 if abs(num(d, key) - target) <= max(0.02 * target, 3) else 0


def wait_still(b, timeout=300):
    """From 600 rpm the disc coasts for about 80 s."""
    end = time.time() + timeout
    for i in range(10**6):
        d, _ = b.poll()
        if num(d, "apps") < 1:
            return
        if time.time() > end:
            raise Abort(f"the disc is still turning at {num(d, 'apps'):.0f} rpm")
        if i % 5 == 0:
            b.say(f"waiting for the disc to stop (B {num(d, 'apps'):.0f} rpm)")


def close_loop(b, w):
    """Open loop at LEARN_RPM -> learn -> closed loop."""
    for _ in range(3):  # let open loop settle at the learn speed, as in the bench runs
        w.poll()
    if "learning" not in b.cmd("CL10"):
        raise Abort("CL10 was refused")
    # lrn: 2 while learning, 1 when done. Poll first: the last status is from before CL10.
    end = time.time() + 15
    w.poll()
    while b.status.get("lrn") != "1":
        if time.time() > end:
            raise Abort("learning did not finish in 15 s")
        w.poll()
    for _ in range(5):  # the tracker needs a few revolutions to lock on the new tables
        replies = b.cmd("C1")
        if "closed loop on" in replies:
            break
        if not any("not learned and locked" in r for r in replies):
            raise Abort("C1 was refused")
        w.poll()
    else:
        raise Abort("C1 refused: the tracker did not lock")
    for _ in range(3):
        w.poll()
    b.cmd("C")  # the learned offset and its spread, for the record


def opr_state(b):
    """Send O; its fields as a dict, or None if no OPR line came back (older firmware)."""
    for r in b.cmd("O"):
        m = re.match(r"OPR on .*?: ([^,]+), ", r)
        if not m:
            continue
        o = {"why": m.group(1)}
        for key, pat in (("index", r"index label (-?\d+)"), ("ratio", r"\(swing ([\d.]+)"),
                         ("runner", r"next weakest ([\d.]+)"),
                         ("mismatches", r"other weakest (\d+)"), ("checks", r"checks (\d+)"),
                         ("pulses", r" pulses (\d+)"), ("late", r" late (\d+)"),
                         ("skipped", r" skipped (\d+)")):
            f = re.search(pat, r)
            o[key] = float(f.group(1)) if f else float("nan")
        return o
    return None


def check_opr(b, w):
    """After the speed has settled: OPR runs, one pulse per revolution, no skips, same index."""
    end = time.time() + 5  # the gate follows the lock check, once per revolution
    while True:
        o0 = opr_state(b)
        if o0 is None:
            raise OprFail("no OPR line in the answer to O (firmware without the OPR output?)")
        if o0["why"] == "running":
            break
        if time.time() > end:
            hint = ("; stop (0) and start again to relearn" if o0["index"] < 0 else "")
            raise OprFail(f"OPR is not running: {o0['why']}{hint}")
        w.poll()
    d0 = w.poll()
    t0, rpms = b.status_t, []
    d = d0
    while b.status_t - t0 < OPR_WINDOW_S:
        d = w.poll()
        rpms.append(num(d, "trk_rpm"))
    dt = b.status_t - t0
    o1 = opr_state(b)
    if o1 is None:
        raise OprFail("no OPR line in the answer to O")
    n = num(d, "opr") - num(d0, "opr")
    expected = sum(rpms) / len(rpms) / 60 * dt
    b.say(f"OPR: {n:.0f} pulses in {dt:.2f} s, expected {expected:.1f} "
          f"(index {o1['index']:.0f}, swing {o1['ratio']:.2f}, next {o1['runner']:.2f}); "
          f"late +{o1['late'] - o0['late']:.0f}, skipped +{o1['skipped'] - o0['skipped']:.0f}, "
          f"other weakest +{o1['mismatches'] - o0['mismatches']:.0f}")
    problems = []
    if o1["why"] != "running":
        problems.append(f"OPR stopped: {o1['why']}")
    if o1["index"] != o0["index"]:
        problems.append(f"the index moved from {o0['index']:.0f} to {o1['index']:.0f}")
    if not abs(n - expected) <= max(1.5, 0.01 * expected):
        problems.append(f"{n:.0f} pulses instead of {expected:.1f}")
    if o1["skipped"] > o0["skipped"]:
        problems.append(f"{o1['skipped'] - o0['skipped']:.0f} pulses skipped (prediction too late)")
    checks, other = o1["checks"] - o0["checks"], o1["mismatches"] - o0["mismatches"]
    if other > OPR_WARN_OTHER * max(checks, 1):
        b.say(f"OPR warning: another magnet had the weakest swing in {other:.0f} of {checks:.0f} "
              "lock checks (a CL at this speed may find no index)")
    if problems:
        raise OprFail("; ".join(problems))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("rpm", type=float, help="target speed in rpm; 0 stops the motor")
    ap.add_argument("--port", help=f"serial port (default: the one matching {PORT_GLOB})")
    ap.add_argument("--force", action="store_true",
                    help=f"allow targets outside {SAFE_RANGE[0]}..{SAFE_RANGE[1]} rpm (untested)")
    ap.add_argument("--no-opr", action="store_true",
                    help="skip the OPR output check after the speed has settled")
    a = ap.parse_args()

    target = a.rpm
    if target < 0:
        sys.exit("reverse is not supported in closed loop")
    if target and not SAFE_RANGE[0] <= target <= SAFE_RANGE[1] and not a.force:
        sys.exit(f"{target:g} rpm is outside the tested {SAFE_RANGE[0]}..{SAFE_RANGE[1]} rpm; "
                 "use --force to try it")
    port = a.port
    if not port:
        ports = glob.glob(PORT_GLOB)
        if len(ports) != 1:
            sys.exit(f"found {len(ports)} ports matching {PORT_GLOB}; pass --port")
        port = ports[0]

    signal.signal(signal.SIGHUP, bail)
    signal.signal(signal.SIGTERM, bail)
    b = Board(port)
    w = Watch(b)
    driving = False  # set once this script moves the motor; an abort after that sends E0
    try:
        b.send("")  # ends any partial line left in the board's command buffer
        b.pump(0.3)
        for _ in range(3):  # the first command after opening the port can go unanswered
            d, _ = b.poll()
            if d is not None:
                break
        else:
            raise Abort("no status line from the board")
        b.say(f"board fw={d.get('fw')}, {d['state']} {d.get('mode')} at {ramp_of(d):.0f} rpm, "
              f"target {target:g} rpm")
        show(b, d)

        if target == 0:
            b.cmd("E0")
            wait_still(b)
            b.say("stopped")
            return 0

        if d["state"] == "ALIGN":
            b.pump(2.0)
            d, _ = b.poll()
        if d["state"] == "OFF":
            wait_still(b)
            for c in OPEN_LOOP_SETUP:
                b.cmd(c)
            driving = True
            if not any(r.startswith("enabled") for r in b.cmd("E1", wait=0.5)):
                raise Abort("E1 was refused")
            ramp_to(b, w, LEARN_RPM, OPEN_LOOP_RATE)
            close_loop(b, w)
        elif d.get("mode") == "OL":
            # Started by hand. Open loop hunts at 900-1800 rpm and lost step at 2400.
            if ramp_of(d) > 1200:
                raise Abort(f"open loop at {ramp_of(d):.0f} rpm; bring it below 1200 rpm or stop it (0)")
            driving = True
            b.cmd("I1.2")
            ramp_to(b, w, LEARN_RPM, OPEN_LOOP_RATE)
            close_loop(b, w)

        driving = True
        for c in CLOSED_LOOP_SETUP:
            b.cmd(c)
        for end, rate in segments(ramp_of(b.status), target):
            b.say(f"ramp to {end:g} rpm at {rate} rpm/s")
            ramp_to(b, w, end, rate)
        settle(b, w, target, "trk_rpm")
        b.say(f"at {target:g} rpm in closed loop; left running (stop: spin_to.py 0)")
        if a.no_opr:
            return 0
        if target < OPR_MIN_RPM:
            b.say(f"OPR not checked: no pulses below {OPR_MIN_RPM} rpm")
            return 0
        try:
            check_opr(b, w)
        except OprFail as e:
            b.say(f"OPR CHECK FAILED: {e}; the motor keeps running")
            return 1
        b.say("OPR: one pulse per revolution")
        return 0
    except (Abort, KeyboardInterrupt, OSError) as e:
        b.say(f"ABORT: {e}")
        if driving:
            try:
                b.send("E0")
                b.say("E0 sent: the motor is off and the disc coasts")
            except OSError as e2:
                b.say(f"could not send E0 ({e2}): stop the motor by hand")
        return 1


if __name__ == "__main__":
    sys.exit(main())
