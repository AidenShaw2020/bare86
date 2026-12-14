#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the graphical setup tests in an isolated VM without a destination disk."""
import argparse
import array
import shutil
import subprocess
import sys
import time
import wave
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from smoke import Monitor, wait_serial


def check_sound(recording):
    with wave.open(str(recording)) as f:
        assert f.getsampwidth() == 2
        samples = array.array('h', f.readframes(f.getnframes()))[::f.getnchannels()]
        if sys.byteorder == "big":
            samples.byteswap()
        width = f.getframerate() // 10
    # PCM sweep and noise burst, then an extended FM melody.
    windows = []
    for i in range(0, len(samples)-width, width):
        segment = samples[i:i+width]
        amplitude = max(segment)-min(segment)
        hz = sum(a < 0 <= b for a, b in zip(segment, segment[1:])) * 10
        windows.append((amplitude, hz))
    burst = [i for i, (amp, hz) in enumerate(windows) if amp > 5000 and hz > 1300]
    assert len(burst) >= 4, "missing launch noise envelope"
    ramp = windows[max(0, burst[0]-8):burst[0]]
    assert any(amp > 2500 and 350 < hz < 810 for amp, hz in ramp), "missing rising PCM"
    fm = [hz for amp, hz in windows[burst[-1]+1:] if 500 < amp < 6000 and 200 <= hz <= 600]
    assert len(fm) >= 20 and max(fm)-min(fm) >= 150, "missing changing FM melody"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", choices=("bios", "uefi32", "uefi64"))
    parser.add_argument("media", type=Path)
    parser.add_argument("work", type=Path)
    parser.add_argument("--source", choices=("ide", "ehci", "xhci"), default="ide")
    parser.add_argument("--qemu", type=Path, default=Path("C:/Program Files/qemu"))
    args = parser.parse_args()
    media = args.media.resolve(strict=True)
    if not media.is_file():
        parser.error("Use a regular image file")
    work = args.work.resolve()
    work.mkdir(parents=True, exist_ok=False)
    qemu = args.qemu.resolve()
    share = qemu / "share"
    arch = "x86_64" if args.firmware == "uefi64" else "i386"
    cpu = {"uefi32": "qemu32", "uefi64": "qemu64", "bios": "pentium"}[args.firmware]
    command = [qemu / f"qemu-system-{arch}.exe", "-L", share, "-machine", "pc,accel=tcg",
               "-cpu", cpu, "-m", "512M", "-display", "none", "-nic", "none", "-qmp", "stdio",
               "-monitor", "none", "-serial", "file:serial.log", "-no-reboot",
               "-audiodev", "wav,id=snd,path=tones.wav", "-device", "AC97,audiodev=snd",
               "-device", "e1000", "-device", "piix3-usb-uhci"]
    if args.source == "ide":
        command += ["-drive", f"if=ide,index=0,snapshot=on,format=raw,file={media}"]
    else:
        model = "qemu-xhci" if args.source == "xhci" else "usb-ehci"
        command += ["-drive", f"if=none,id=stick,snapshot=on,format=raw,file={media}",
                    "-device", f"{model},id=usb", "-device", "usb-storage,bus=usb.0,drive=stick,bootindex=1"]
        if args.source == "xhci":
            command += ["-device", "usb-kbd,bus=usb.0", "-device", "usb-mouse,bus=usb.0"]
    if args.firmware != "bios":
        shutil.copyfile(share / "edk2-i386-vars.fd", work / "vars.fd")
        command += ["-drive", f"if=pflash,format=raw,unit=0,readonly=on,file={share}/edk2-{arch}-code.fd",
                    "-drive", "if=pflash,format=raw,unit=1,file=vars.fd"]
    log = work / "serial.log"
    with (work / "qemu.log").open("w") as err:
        vm = subprocess.Popen(command, cwd=work, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=err, text=True)
        try:
            monitor = Monitor(vm)

            def wait(marker, count=1):
                wait_serial(vm, log, marker, 150, count=count)

            def send(command):
                monitor.call("human-monitor-command", **{"command-line": command})
                time.sleep(.21)

            def key(name):
                send("sendkey " + name)

            def screenshot(name):
                time.sleep(.24)
                monitor.call("screendump", filename=f"{name}.ppm")

            wait("installer: main menu")
            screenshot("menu")
            for k in ("down", "ret"):
                key(k)
            wait("host ready")
            for i in range(4):
                key("down")
                key("ret")
                wait("installer: test result", i + 1)
                screenshot(f"host-{i+1}")
                key("ret")
            wait("[  PASS  ]", 2)
            wait("8086:100E")
            wait("USB         " if args.source != "ide" else "8086:7020")
            screenshot("host")
            key("esc")
            wait("installer: main menu", 2)
            for k in ("down", "ret"):
                key(k)
            wait("host ready", 6)
            key("ret")
            wait("HARDWARE TEST")
            screenshot("suite")
            for k in ("up", "up", "ret"):
                key(k)
            for i, marker in enumerate(("VGA 2D", "3D PIPELINE", "SOUND BLASTER", "ADLIB", "KEYBOARD", "MOUSE")):
                wait(" /  " + marker)
                screenshot(f"test-{i+1}")
                if i < 4:
                    wait("B86 confirm", i+1)
                key("spc")
                wait("\nSKIP", i+1)
            wait("Voodoo2 RGB565 OK")
            for i, marker in enumerate(("CPU SPEED", "GUEST RAM", "IDE DISK", "ETHERNET")):
                wait(" /  " + marker)
                screenshot(f"test-{i+7}")
            wait("HARDWARE TEST", 2)
            for result in ("iterations/s", "30\r\nMiB verified", "IDE readback OK",
                           "Host NIC attached", "NE2000 RAM OK"):
                wait(result)
            screenshot("devices")
            for _ in range(6):
                key("down")
            assert log.read_text().count("HARDWARE TEST") == 2, "navigation repainted the whole menu"
            key("ret")
            wait("05  /  KEYBOARD", 2)
            for k in ("a", "b", "c", "ret"):
                key(k)
            wait("\nPASS", 5)
            wait("HARDWARE TEST", 3)
            key("down")
            key("ret")
            wait("06  /  MOUSE", 2)
            time.sleep(.4)
            # Compare the actual frames. Every pixel vacated by the cursor must
            # match the unoccupied panel in the following frame.
            screenshot("pointer-0")
            for i in (1, 2):
                send("mouse_move 25 10")
                screenshot(f"pointer-{i}")
            def pixels(i):
                ppm = (work / f"pointer-{i}.ppm").read_bytes()
                return ppm.split(b"\n", 3)[3]
            frames = [pixels(i) for i in range(3)]
            amber = bytes((240, 199, 111))
            positions = [{j for j in range(0, len(frame), 3) if frame[j:j+3] == amber}
                         for frame in frames]
            assert positions[0] and len(positions[0]) == len(positions[1]) == len(positions[2])
            for i in (1, 2):
                assert positions[i-1].isdisjoint(positions[i]), "pointer did not move"
                for j in positions[i-1]:
                    assert frames[i][j:j+3] == bytes((31, 39, 55)), "pointer left a trail"
            send("mouse_button 1")
            send("mouse_button 0")
            wait("\nPASS", 6)
            if args.source == "xhci":
                wait("xHCI mouse report received")
            screenshot("summary")
            wait("HARDWARE TEST", 4)
            key("esc")
            key("ret")
            wait("Restart computer")
            screenshot("restart")
            key("ret")
            wait("HARDWARE TEST", 5)
            key("ret")
            wait("Restart computer", 2)
            key("right")
            key("ret")
            vm.wait(timeout=12)
            assert "confirmed diagnostic restart" in log.read_text(), "missing restart confirmation"
        finally:
            if vm.poll() is None:
                vm.terminate()
                vm.wait(timeout=10)
    check_sound(work / "tones.wav")
    print(f"{args.firmware} hardware menu, skip, RGB565, input and WAV checks passed")


if __name__ == "__main__":
    main()
