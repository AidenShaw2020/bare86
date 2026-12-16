# Dell Wyse 3040

[Tested devices](../) · [Hardware test guide](../../hardware-testing.md) · [Documentation](../../index.md)

Fenix86 booted over the network and ran DOS, Windows 98 and Windows 2000 with VT-x. Quake exceeded the
two earlier wyseDOS measurements on this machine. Performance also depends
on how a game uses VGA memory, so those results apply to Quake alone.

| Component | Test configuration |
|---|---|
| Host | Dell Wyse 3040 · Intel Atom x5-Z8350 |
| Boot | UEFI x64 · PXE · internal eMMC left unchanged |
| Guest | MS-DOS 6.22, Windows 98 and Windows 2000, each with 128 MiB guest RAM |
| Sound | Sound Blaster effects and FM synthesis · digital audio capture |
| Recording | 1280 × 720 at 60 fps · mono AAC at 48 kHz |

## DOS videos

For offline playback open [the gallery](../../media/index.html) in a local checkout.

Select a preview for the full MP4 at the original speed. The capture rate includes duplicate
frames. The game counters below measure a different quantity.

| Doom | Quake 1.06 |
|:---:|:---:|
| [![Play doom full speed](video/01-doom-full-speed.jpg)](video/01-doom-full-speed.mp4) | [![Play quake comparison](video/02-quake-comparison.jpg)](video/02-quake-comparison.mp4) |
| [Original MP4 · Doom · 22 s](video/01-doom-full-speed.mp4) | [Original MP4 · Quake 1.06 · 24 s](video/02-quake-comparison.mp4) |

| Duke Nukem 3D | Tyrian 2000 |
|:---:|:---:|
| [![Play duke3d full speed](video/03-duke3d-full-speed.jpg)](video/03-duke3d-full-speed.mp4) | [![Play tyrian full speed](video/04-tyrian-full-speed.jpg)](video/04-tyrian-full-speed.mp4) |
| [Original MP4 · Duke Nukem 3D · 25 s](video/03-duke3d-full-speed.mp4) | [Original MP4 · Tyrian 2000 · 25 s](video/04-tyrian-full-speed.mp4) |

## Measurements

| Game and scene | Fenix86 on this Dell | Earlier wyseDOS result |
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

## Tomb Raider on DOS Glide

[![Play tombraider dos glide](video/05-tombraider-dos-glide.jpg)](video/05-tombraider-dos-glide.mp4)

[Original MP4 · 11-second run through Caves](video/05-tombraider-dos-glide.mp4)

The CPU rendered the emulated Voodoo2 scene with Sound Blaster audio.
At the stationary starting position, Fenix86 completed 487 buffer swaps
in 20.005 seconds and 487 in 20.001 seconds. That gives **24.34 and
24.35 FPS**, compared with 21.95 FPS in wyseDOS. The video shows
movement through the level. It uses the same settings as the separate
stationary measurements.

## Windows 98

[![Play nfs3 windows98 dx5](video/06-nfs3-windows98-dx5.jpg)](video/06-nfs3-windows98-dx5.mp4)

[Original MP4 · 18-second race clip](video/06-nfs3-windows98-dx5.mp4)

Need for Speed III ran in Direct3D 5 at 640 × 480 with 16-bit colour
and the rear-view mirror enabled. The display driver completed 579 flips
in 20.002 seconds (**28.95 FPS**). An earlier wyseDOS run measured
28.73 FPS. Small differences between runs can reflect traffic and steering.

The HDMI recording showed about **27.2 visible changes per second**.
The capture device can repeat or omit frames, so that count differs from
the driver's flip count. The video keeps the first row of the leaderboard
and crops the rows below it.

### Need for Speed III with Glide 3

[![Play nfs3 windows98 glide3](video/08-nfs3-windows98-glide3.jpg)](video/08-nfs3-windows98-glide3.mp4)

[Original MP4 · 18-second Glide 3 race clip](video/08-nfs3-windows98-glide3.mp4)

Windows 98 loaded the Glide 3 renderer for the Corvette on Hometown at
640 x 480 with the mirror on. The driver counted 688 page flips over
30.002 seconds (**22.93 FPS**). The earlier wyseDOS run measured
**16.09 FPS** over 20.143 seconds. These runs differ in duration and traffic.

The HDMI recording showed 654 scene changes in 30 seconds
(**21.80 visible FPS**) and 654 changes on the race clock.
The video plays at original speed with digital audio. Only the first row
of the leaderboard is visible. The Windows 2000 test used Direct3D 5 only.

The updated Glide wrapper respects the requested number of color buffers.
If the game has its own `DRIVERS\GLIDE3X\GLIDE3X.DLL`, back it up and replace
it with the copy from the [driver CD](../../../drivers/windows9x/velocity9x/INSTALL.TXT).
Leave `VOODOO2A.DLL` in place.

## Windows 2000

[![Play nfs3 windows2000 dx5](video/07-nfs3-windows2000-dx5.jpg)](video/07-nfs3-windows2000-dx5.mp4)

[Original MP4 · 24-second Direct3D 5 race clip](video/07-nfs3-windows2000-dx5.mp4)

Need for Speed III ran at 640 x 480 in 16-bit colour with the mirror on.
The VGA counter recorded 877 page flips in 30.021 seconds (**29.21 FPS**).
The earlier wyseDOS run on this device recorded 832 in 30.009 seconds
(**27.73 FPS**). These are single runs with different traffic and steering.

The 60 Hz capture showed 778 scene changes in 30 seconds (**25.93 FPS**).
The race clock changed 779 times in that interval. The clip is an excerpt
from the measurement and includes digital audio at the original speed.
