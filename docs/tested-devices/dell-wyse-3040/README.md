# Dell Wyse 3040

[Tested devices](../) · [Hardware test guide](../../hardware-testing.md) · [Documentation](../../index.md)

Bare86 booted over the network and ran DOS with VT-x. Quake exceeded the
two earlier wyseDOS measurements on this machine. Performance also depends
on how a game uses VGA memory, so those results apply to Quake alone.

| Component | Test configuration |
|---|---|
| Host | Dell Wyse 3040 · Intel Atom x5-Z8350 |
| Boot | UEFI x64 · PXE · internal eMMC left unchanged |
| Guest | MS-DOS 6.22 · RAM disk · 128 MiB guest RAM |
| Sound | Sound Blaster effects and FM synthesis · digital audio capture |
| Recording | 1280 × 720 at 60 fps · mono AAC at 48 kHz |

## DOS videos

Each clip plays at the original speed. The capture rate includes duplicate
frames. The game counters below measure a different quantity.

| Doom | Quake 1.06 |
|:---:|:---:|
| [![Doom](video/01-doom-full-speed.jpg)](video/01-doom-full-speed.mp4) | [![Quake 1.06](video/02-quake-comparison.jpg)](video/02-quake-comparison.mp4) |
| [Play Doom · 22 s](video/01-doom-full-speed.mp4) | [Play Quake 1.06 · 24 s](video/02-quake-comparison.mp4) |

| Duke Nukem 3D | Tyrian 2000 |
|:---:|:---:|
| [![Duke Nukem 3D](video/03-duke3d-full-speed.jpg)](video/03-duke3d-full-speed.mp4) | [![Tyrian 2000](video/04-tyrian-full-speed.jpg)](video/04-tyrian-full-speed.mp4) |
| [Play Duke Nukem 3D · 25 s](video/03-duke3d-full-speed.mp4) | [Play Tyrian 2000 · 25 s](video/04-tyrian-full-speed.mp4) |

## Measurements

| Game and scene | Bare86 on this Dell | Earlier wyseDOS result |
|---|---:|---:|
| Quake 1.06, demo1, 320 × 200 | **232.4 FPS** | 211.6 FPS |
| Quake 1.06, demo1, 640 × 480 VESA | **21.4 FPS** | 21.1 FPS |
| Duke Nukem 3D 1.3D, E1L1 rooftop, stationary | 548–590 FPS in sampled views | 698 FPS |
| Doom, demo3, high detail 320 × 200 | **84.48 FPS** | 86.78 FPS |

Quake ran the 969-frame timedemo with sound disabled and an 8 MiB heap.
The video uses normal playback with sound in both modes. The small
difference at 640 × 480 comes from a single pair of runs.

Duke's DNRATE display depends on the view. It briefly showed 698 and 768
while turning. We kept those readings separate from the stationary samples.
Duke ran from a RAM disk here and from eMMC in the earlier test.

Tyrian 2000 shows the first level on Normal difficulty with music and
effects. The game counter is hidden in the recording.

Doom completed 1,091 game ticks in 452 real ticks at 35 Hz in both
sound-off timedemo runs. The video plays demo3 with audio at its recorded
speed. The sound-on run took longer than expected on this build.
The timedemo result measures rendering throughput with sound disabled.

## Windows 98

The NFS III menu is still under test. Race performance has yet to be
measured. The recordings above cover DOS games only.
