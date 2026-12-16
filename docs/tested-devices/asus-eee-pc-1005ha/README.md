# ASUS Eee PC 1005HA

[Tested devices](../) · [Hardware test guide](../../hardware-testing.md) · [Documentation](../../index.md)

**Verdict.** Fenix86 boots and runs DOS on this single-core Atom. With
software CPU emulation, Doom was too slow for practical play. Tyrian also showed
uneven scrolling.

| Component | Test configuration |
|---|---|
| Host | ASUS Eee PC 1005HA-BLK078X · Intel Atom N270 at 1.60 GHz |
| Graphics and sound | Intel 945GSE · Realtek ALC269 |
| Boot | Legacy BIOS · IA-32 Fenix86 loaded over PXE |
| Guest | MS-DOS 6.22 on a RAM disk · software x86 emulation · 128 MiB RAM |
| Virtual devices | 8 MiB VGA · 12 MiB Voodoo2 · Sound Blaster 16 and OPL3 |
| Capture | VGA to HDMI · 1280 × 720 at 60 fps · AAC at 48 kHz |

## DOS videos

For offline playback open [the gallery](../../media/index.html) in a local checkout.

Select a preview to open the full MP4.
Each recording runs at the speed
observed on the device. The grabber captures 60 frames per second, including
repeated frames when the game renders more slowly.

| Doom 1.2 | Tyrian 2000 |
|:---:|:---:|
| [![Play doom full speed](video/01-doom-full-speed.jpg)](video/01-doom-full-speed.mp4) | [![Play tyrian full speed](video/04-tyrian-full-speed.jpg)](video/04-tyrian-full-speed.mp4) |
| [Original MP4 · Doom · 22 s](video/01-doom-full-speed.mp4) | [Original MP4 · Tyrian · 16 s](video/04-tyrian-full-speed.mp4) |

| Prince of Persia | Jill of the Jungle |
|:---:|:---:|
| [![Play prince of persia](video/05-prince-of-persia.jpg)](video/05-prince-of-persia.mp4) | [![Play jill of the jungle](video/06-jill-of-the-jungle.jpg)](video/06-jill-of-the-jungle.mp4) |
| [Original MP4 · Prince of Persia · 12 s](video/05-prince-of-persia.mp4) | [Original MP4 · Jill of the Jungle · 16 s](video/06-jill-of-the-jungle.mp4) |

| Prehistorik | Summer Challenge |
|:---:|:---:|
| [![Play prehistorik](video/07-prehistorik.jpg)](video/07-prehistorik.mp4) | [![Play summer challenge](video/08-summer-challenge.jpg)](video/08-summer-challenge.mp4) |
| [Original MP4 · Prehistorik · 16 s](video/07-prehistorik.mp4) | [Original MP4 · Summer Challenge intro · 39 s](video/08-summer-challenge.mp4) |

## Measurements

**Doom 1.2** ran at 320 × 200 with high detail. The separate sound-disabled
`demo3` timedemo reported 1,091 game ticks in 20,034 real ticks at 35 Hz,
or **1.91 FPS**. In the 22-second recording of the same demo with sound,
we counted 32 visible changes in the playfield, about **1.45 per second**.

**Tyrian 2000** shows the opening level on Normal difficulty at 320 × 200,
with FM music and digital effects. The recording shows **4.19 visible
updates per second**. We counted 67 changes of the scrolling playfield
in 16 seconds, ignoring duplicate frames and combining partial refreshes.
The top, middle and bottom of the scene gave the same count. A second
16-second run with the in-game counter enabled showed 63 updates. The
counter reported about 42 FPS, which did not match the video output.

**Prince of Persia**, **Jill of the Jungle** and **Prehistorik** show their
first levels. **Summer Challenge** shows the opening sequence. We did not
measure frame rates for these four clips.

These samples cover the scenes shown. The test image loaded a copy of the
DOS disk into RAM. The timings do not measure storage performance on the
internal disk. Game files and bootable DOS media are excluded.
