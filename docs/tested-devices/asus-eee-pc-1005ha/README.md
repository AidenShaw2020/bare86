# ASUS Eee PC 1005HA

[Tested devices](../) Â· [Hardware test guide](../../hardware-testing.md) Â· [Documentation](../../index.md)

**Verdict.** Fenix86 boots and runs DOS on this single-core Atom. With
software CPU emulation, Doom was too slow for practical play. Tyrian also showed
uneven scrolling.

| Component | Test configuration |
|---|---|
| Host | ASUS Eee PC 1005HA-BLK078X Â· Intel Atom N270 at 1.60 GHz |
| Graphics and sound | Intel 945GSE Â· Realtek ALC269 |
| Boot | Legacy BIOS Â· IA-32 Fenix86 loaded over PXE |
| Guest | MS-DOS 6.22 on a RAM disk Â· software x86 emulation Â· 128 MiB RAM |
| Virtual devices | 8 MiB VGA Â· 12 MiB Voodoo2 Â· Sound Blaster 16 and OPL3 |
| Capture | VGA to HDMI Â· 1280 Ă— 720 at 60 fps Â· AAC at 48 kHz |

## DOS videos

For offline playback open [the gallery](../../media/index.html) in a local checkout.

Play the full recording here or open the updated MP4 below it.
Each recording runs at the speed
observed on the device. The grabber captures 60 frames per second, including
repeated frames when the game renders more slowly.

| Doom 1.2 | Tyrian 2000 |
|:---:|:---:|
| https://github.com/user-attachments/assets/786fdbb7-966d-46b8-ab25-0c9d1079c361 | https://github.com/user-attachments/assets/f439a860-28cd-46c4-95c3-fe54b6e60c28 |
| [Original MP4 Â· Doom Â· 22 s](video/01-doom-full-speed.mp4) | [Original MP4 Â· Tyrian Â· 16 s](video/04-tyrian-full-speed.mp4) |

| Prince of Persia | Jill of the Jungle |
|:---:|:---:|
| https://github.com/user-attachments/assets/0d476338-08e1-40bc-9cd3-2d589398db36 | https://github.com/user-attachments/assets/bf0a756f-9db6-4022-bf3d-4f0c3e12c559 |
| [Original MP4 Â· Prince of Persia Â· 12 s](video/05-prince-of-persia.mp4) | [Original MP4 Â· Jill of the Jungle Â· 16 s](video/06-jill-of-the-jungle.mp4) |

| Prehistorik | Summer Challenge |
|:---:|:---:|
| https://github.com/user-attachments/assets/ef20613e-7a47-41c4-a6e6-5326cc496dc0 | https://github.com/user-attachments/assets/e3145731-1352-4afe-a1be-ff1947472f2d |
| [Original MP4 Â· Prehistorik Â· 16 s](video/07-prehistorik.mp4) | [Original MP4 Â· Summer Challenge intro Â· 39 s](video/08-summer-challenge.mp4) |

## Measurements

**Doom 1.2** ran at 320 Ă— 200 with high detail. The separate sound-disabled
`demo3` timedemo reported 1,091 game ticks in 20,034 real ticks at 35 Hz,
or **1.91 FPS**. In the 22-second recording of the same demo with sound,
we counted 32 visible changes in the playfield, about **1.45 per second**.

**Tyrian 2000** shows the opening level on Normal difficulty at 320 Ă— 200,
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
