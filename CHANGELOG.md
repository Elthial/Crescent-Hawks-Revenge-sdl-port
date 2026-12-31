# Changelog

All notable preservation releases are documented here. This project uses
semantic release numbers for its own reconstructed source and host layer; they
do not identify an original DOS release.

## 1.1.0 - 2026-12-31

- Fixed campaign progression, pilot assignments, late lance exchanges and
  the Pacifica unlock. Scripted comparisons cover a full 26-battle victory
  and alternate routes against DOSBox-X.
- Matched DOS targeting, weapon recovery and tactical effects more closely.
- Corrected the training screen's grid coordinates and company label to
  keep all roster and layout reads within their original tables.
- Restored keyboard and mouse handling, configuration parsing and resource
  error dialogs.
- Improved PC speaker, digital effects, PSG and Roland timing. AdLib
  playback now uses the statically linked ymfm YM3812 emulator.
  Run `RevengeSDL.exe --licenses` to read its licence.
- Renamed the packaged launcher to `RevengeSDL.exe` so extracting it into
  the game folder preserves the required DOS `REVENGE.EXE`.

This release supports Windows x64 and requires the original game files.

## 1.0.0 - 2026-10-02

- Established the first standalone preservation snapshot.
- Added the C17 reconstruction, self-contained evidence and verification tests.
- Added the SDL3 replacement for DOS, BIOS and hardware boundaries.
- Added a statically linked Windows runtime package that requires user-supplied
  original game data.
- Declared Windows x64 as the only validated v1.0 host platform.
