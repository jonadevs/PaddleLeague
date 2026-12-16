# SDL 3.4.22 for Windows x64

The game uses the unmodified Windows runtime from the [SDL 3.4.22 release](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22) for PlayStation controllers. The [zlib licence](LICENSE.txt) ships next to the library. Unreal Engine supplies the SDL3 headers.

- Upstream archive [SDL3-3.4.22-win32-x64.zip](https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22-win32-x64.zip)
- Archive SHA-256 `274a51d063f1e66dc4a529af80e52e5f9de382be3f045b84f0560d76b277f417`
- SDL3.dll SHA-256 `6cffcf8abea2d0368ac7685e1e9bdf02a4f8d02bc33f623801f5898de70c9aa1`

To update, verify the release archive digest, replace the DLL and licence together, then update both digests. Run `PaddleLeague.Practice.PlayStationInput` in the editor and a packaged Windows Development build. It uses in-process virtual gamepads. Verify real devices over USB and Bluetooth separately.
