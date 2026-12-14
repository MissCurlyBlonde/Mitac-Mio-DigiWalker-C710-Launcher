# Mio C710 • Motion Studio playtest

This is a playable development build for Windows CE ARM. Physical C710 testing is pending.

**[Download the SD card ZIP](https://raw.githubusercontent.com/MissCurlyBlonde/Mitac-Mio-DigiWalker-C710-Launcher/main/Motion-Studio-Playtest/C710-SD.zip)** or [download the executable directly](https://raw.githubusercontent.com/MissCurlyBlonde/Mitac-Mio-DigiWalker-C710-Launcher/main/Motion-Studio-Playtest/C710_Sims.exe).

Extract the ZIP and copy only C710_Sims.exe to your card. Launch it and select **Menu → Motion Preview → Step**. Tap **Kit A** to change outfits. Tap **EXIT → Save + Exit** to leave.

The four-room household has five residents. Motion Studio separately previews six characters with two outfits each. The sixth direction mirrors the front three-quarter view.

- [Source pair for GitHub Actions](GitHub-Upload.zip)
- [Development package with offline browser demo, source, tests and executable](Motion-CE.zip)
- [Front and rear wardrobe comparisons](Cast.png)
- [SHA-256 checksums](SHA256SUMS.txt)

This folder leaves the root build unchanged. The executable was cross-compiled locally from the packaged source pair.

## Gameplay recording

[Download the Windows video builder](https://raw.githubusercontent.com/MissCurlyBlonde/Mitac-Mio-DigiWalker-C710-Launcher/main/Motion-Studio-Playtest/PC-Video-Builder.zip) · [Recording guide](Recording.txt)

Open Menu → REC 4 FPS, then Keep Playing or Motion Preview. Tap STOP REC in Menu before exiting. Copy the .c710 file from the SD card to the PC. Extract the builder and run BuildVideo.cmd with Python 3.11 or newer. First setup downloads dependencies. The silent 8 FPS MP4 is saved under Videos. Storage use is about 35 MiB per minute, with a 15 minute limit per recording.

This revision halves the spring displacement, reduces the high-quality wave and hides HHTaskBar while active. Device testing of these changes is pending. The separate Home overlay is unchanged.
