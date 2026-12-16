# Preparing Bare86 releases

For releases after alpha.2, publish **only compressed images**. Keep the
original IMG and ISO files in the local test directory. Older downloads
remain available so existing links continue to work.

1. Complete [image testing](testing.md). Collect the tested
   `bare86-installer-universal.img`, `bare86-live-usb.img`,
   `bare86-drivers.iso` and `bare86-notices.zip` in one input directory.
2. Run the packager from the repository root with Python 3.11 or later.
   Give it a new output directory for each attempt.

   ```sh
   python native/package_release.py work/tested work/upload
   ```

3. Wait for a successful exit. The packager reads each image back through
   the ZIP decoder, compares its SHA-256 with the input and copies the
   notices archive. It writes the download checksums last. Never publish
   a partial directory from a failed run.
4. Upload exactly the following files from the output directory. Set the
   pre-release flag for experimental builds and verify the tag, flag,
   asset sizes and SHA-256 digests on GitHub after publication.

   - `bare86-installer-universal.img.zip`
   - `bare86-live-usb.img.zip`
   - `bare86-drivers.iso.zip`
   - `bare86-notices.zip`
   - `SHA256SUMS.txt`

5. Update the README download links, sizes and release notes. Tell users
   to verify each ZIP against the manifest **before extracting it**.
   Write the extracted IMG to USB or mount the extracted ISO in the guest.

The firmware workflow builds and runs hosted tests. It has read-only access
and never publishes or uploads images.
