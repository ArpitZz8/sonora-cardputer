#!/usr/bin/env python3
"""
Automated 5+ minute real-device lag & freeze test for SONORA (Cardputer ADV).
- Sends ONE command at a time, waits up to 60s for DONE, then waits 2s.
- On timeout (no DONE in 60s), records FREEZE with last command & last [HB] step,
  keeps listening 60s more, then resets device via USB DTR/RTS and continues.
- Saves every raw serial line with PC timestamp to logs/run_<date>.log.
- Reconnects on USB drop, records crashes/reboots, and decodes backtraces with
  .pio/build/sonora-test/firmware.elf.
"""
import argparse
import datetime
import os
import re
import subprocess
import sys
import time
import serial
import serial.tools.list_ports

COMMANDS = [
    "playpause",
    "next",
    "next",
    "prev",
    "seek fwd",
    "seek back",
    "open skin",
    "open skin",
    "open skin",
    "open skin",
    "open skin",
    "open skin",
    "open skin",
    "open browser",
    "scroll down",
    "scroll down",
    "scroll up",
    "back",
    "open queue",
    "scroll down",
    "back",
    "open eq",
    "key right",
    "back",
    "open lyrics",
    "back",
    "open favs",
    "back",
    "open settings",
    "scroll down",
    "back",
    "open search",
    "back",
]

ADDR2LINE_CANDIDATES = [
    os.path.expanduser("~/.platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-addr2line.exe"),
    os.path.expanduser("~/.platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-addr2line"),
]

def find_addr2line():
    for p in ADDR2LINE_CANDIDATES:
        if os.path.exists(p):
            return p
    return None

def decode_addrs(addr2line, elf_path, addrs):
    if not addr2line or not os.path.exists(elf_path) or not addrs:
        return []
    try:
        out = subprocess.check_output([addr2line, "-pfiaC", "-e", elf_path] + addrs,
                                      text=True, stderr=subprocess.STDOUT)
        return out.strip().splitlines()
    except Exception as e:
        return [f"addr2line error: {e}"]

def find_port(preferred):
    if preferred:
        return preferred
    for p in serial.tools.list_ports.comports():
        if "303A" in (p.hwid or "").upper() or "USB" in (p.description or "").upper():
            return p.device
    ports = [p.device for p in serial.tools.list_ports.comports()]
    return ports[0] if ports else None

def ts():
    return datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S.%f")[:-3]

def open_serial(port, baud):
    for _ in range(30):
        try:
            s = serial.Serial(port, baud, timeout=0.1)
            return s
        except Exception:
            time.sleep(0.5)
    raise RuntimeError(f"Could not open serial port {port}")

def pulse_reset(ser):
    try:
        ser.dtr = False
        ser.rts = True
        time.sleep(0.1)
        ser.rts = False
        time.sleep(0.1)
    except Exception:
        pass

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--duration", type=int, default=310)
    ap.add_argument("--elf", default=".pio/build/sonora-test/firmware.elf")
    args = ap.parse_args()

    os.makedirs("logs", exist_ok=True)
    log_path = os.path.join("logs", f"run_{datetime.datetime.now().strftime('%Y%m%d_%H%M%S')}.log")
    port = find_port(args.port)
    if not port:
        print("ERROR: No serial port found", file=sys.stderr)
        return 2

    addr2line = find_addr2line()
    print(f"Logging to {log_path} on {port} for {args.duration}s...")
    ser = open_serial(port, args.baud)

    timings = []
    freezes = []
    crashes = []
    stalls = []
    underruns = []
    last_hb = "none"
    last_step = "unknown"
    boot_ready = False

    def log_line(lf, line):
        nonlocal last_hb, last_step, boot_ready
        lf.write(f"[{ts()}] {line}\n")
        lf.flush()
        if line.startswith("[HB]"):
            last_hb = line
            m = re.search(r"step=(\S+)", line)
            if m:
                last_step = m.group(1)
        elif line.startswith("[STALL]"):
            stalls.append(line)
        elif line.startswith("[UNDERRUN"):
            underruns.append(line)
        elif "SONORA_TEST_READY" in line:
            boot_ready = True
            if "rst=PANIC" in line or "rst=WDT" in line or "rst=INT_WDT" in line or "rst=TASK_WDT" in line:
                crashes.append(line)
        elif line.startswith("Backtrace:") or line.startswith("PANIC ") or "Guru Meditation" in line:
            crashes.append(line)
            addrs = re.findall(r"0x[0-9a-fA-F]+", line)
            decoded = decode_addrs(addr2line, args.elf, addrs)
            for d in decoded:
                lf.write(f"[{ts()}] [DECODED] {d}\n")
            lf.flush()

    def pump_serial(lf, wait_sec, stop_on_done=False):
        nonlocal ser
        deadline = time.time() + wait_sec
        done_line = None
        while time.time() < deadline:
            try:
                raw = ser.readline()
                if not raw:
                    continue
                line = raw.decode("utf-8", errors="replace").rstrip("\r\n")
                if not line:
                    continue
                log_line(lf, line)
                if stop_on_done and line.startswith("DONE "):
                    done_line = line
                    break
            except (serial.SerialException, OSError) as e:
                log_line(lf, f"[PC_USB_DROP] {e}")
                try:
                    ser.close()
                except Exception:
                    pass
                time.sleep(1.0)
                ser = open_serial(port, args.baud)
                log_line(lf, f"[PC_USB_RECONNECT] {port}")
        return done_line

    with open(log_path, "w", encoding="utf-8") as lf:
        log_line(lf, f"[PC_START] port={port} duration={args.duration}s elf={args.elf}")
        pump_serial(lf, 6.0, stop_on_done=False)

        start = time.time()
        idx = 0
        while (time.time() - start) < args.duration:
            cmd = COMMANDS[idx % len(COMMANDS)]
            idx += 1
            t0 = time.time()
            log_line(lf, f"[PC_CMD] {cmd}")
            try:
                ser.write((cmd + "\n").encode("utf-8"))
                ser.flush()
            except Exception as e:
                log_line(lf, f"[PC_WRITE_ERR] {e}")
                ser = open_serial(port, args.baud)
                continue

            done = pump_serial(lf, 60.0, stop_on_done=True)
            if done:
                m = re.search(r"ms=(\d+)", done)
                ms = int(m.group(1)) if m else int((time.time() - t0) * 1000)
                timings.append((cmd, ms, done))
                pump_serial(lf, 2.0, stop_on_done=False)
            else:
                msg = f"FREEZE cmd={cmd} last_step={last_step} last_hb={last_hb}"
                log_line(lf, f"[PC_FREEZE] {msg}")
                freezes.append(msg)
                pump_serial(lf, 60.0, stop_on_done=False)
                log_line(lf, "[PC_RESET] pulsing DTR/RTS after 60s freeze listen")
                pulse_reset(ser)
                pump_serial(lf, 6.0, stop_on_done=False)

        log_line(lf, "[PC_END] test complete")

    ser.close()

    print(f"\n=== SUMMARY ({log_path}) ===")
    print(f"Commands completed: {len(timings)} | Freezes: {len(freezes)} | Crashes/Reboots: {len(crashes)} | Stalls(>100ms): {len(stalls)} | Underruns: {len(underruns)}")
    for cmd, ms, line in sorted(timings, key=lambda x: -x[1])[:10]:
        print(f"  SLOW {cmd}: {ms} ms ({line})")
    for f in freezes:
        print(f"  {f}")
    for c in crashes:
        print(f"  CRASH: {c}")
    return 1 if (freezes or crashes) else 0

if __name__ == "__main__":
    sys.exit(main())
