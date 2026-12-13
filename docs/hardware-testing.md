# First boot on physical hardware

The first hardware pass starts from Live USB. Keep personal disks, existing
installations and guest images backed up. Use a disposable test disk for an
installation and remove unrelated writable drives where practical.

1. Record the machine model, CPU, RAM, firmware mode and version, storage
   controller, GPU PCI vendor and device IDs, and the image SHA-256.
2. Start Live USB. Check display output, keyboard input, the boot log and the
   reported host devices. Confirm the selected graphics path and any fallback.
3. Start a guest from a test disk. Check video modes, mouse, audio playback,
   network connectivity and disk reads before testing writes.
4. Test desktop drawing and a repeatable 3D scene. Record the renderer, output
   resolution and visible artifacts. A working desktop alone does not establish
   that the GPU rendered the scene.
5. Where supported, suspend and resume. Repeat the input, audio and graphics
   checks and record any changes.
6. For installation, verify the target by model, size and logical sector size
   before confirming. Remove the installer and boot the target by itself.

Keep raw logs and machine-specific findings outside Git. For a reproducible
issue, share the commit, boot mode, relevant hardware IDs, steps, expected
result and observed result after removing private identifiers.
