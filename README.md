<div align="center">

<img src=".github/assets/banner-1280.png" alt="Kollapse: player + tracker for 39 module formats" width="100%">

<br>

<a href="#install"><img src="https://img.shields.io/badge/Windows-10%20%7C%2011-7fd4ff?style=for-the-badge&logo=windows&logoColor=7fd4ff&labelColor=142030" alt="Windows 10 | 11"></a>
<a href="#linux"><img src="https://img.shields.io/badge/Linux-terminal%20%2B%20window-7fd4ff?style=for-the-badge&logo=linux&logoColor=7fd4ff&labelColor=142030" alt="Linux"></a>
<a href="#listening"><img src="https://img.shields.io/badge/formats-39-5cff96?style=for-the-badge&labelColor=142030" alt="39 module formats"></a>
<a href="#searching-modland"><img src="https://img.shields.io/badge/Modland-176k%20modules-ffb060?style=for-the-badge&labelColor=142030" alt="Search 176k modules on Modland"></a>
<a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-7fd4ff?style=for-the-badge&labelColor=142030" alt="GPL-3.0"></a>

<h3>A tracker module player and editor for the terminal, on Windows and Linux.</h3>

<a href="#listening">Listening</a> · <a href="#searching-modland">Modland</a> · <a href="#composing">Composing</a> · <a href="#settings">Settings</a> · <a href="#install">Install</a> · <a href="#keys">Keys</a> · <a href="#build">Build</a>

</div>

<br>

![Kollapse playing a module](.github/assets/player.png)

Kollapse plays tracker modules (MOD, XM, S3M, IT and others) with a layout modelled on FastTracker 2:
per-channel oscilloscopes, panning and level meters, and the pattern data scrolling during playback.
Running `kollapse` in a folder lists the modules in it.

`kollapse` draws in the terminal, using Sixel graphics where the terminal supports them (Windows
Terminal, WezTerm, foot, xterm and others) and block and braille characters elsewhere (`--text` selects
this mode). `kollapsew` shows the same interface in a window (Win32 on Windows, X11 on Linux).

## Listening

Playback uses [libxmp](https://github.com/libxmp/libxmp). Kollapse lists and plays 39 module formats,
including OctaMED, Oktalyzer, DigiBooster, 669, MultiTracker, UltraTracker, Imago Orpheus and the Amiga
packer formats handled by Pro-Wizard.

Song endings:

- Modules that loop fade out over the last 8 seconds before the loop point, then the next track starts.
- Silence at the end of a track is skipped after 4 seconds (not while channels are muted).
- Files with several subsongs play them in order; `[` and `]` switch between them.

Folders, zip archives and `.m3u` playlists can be browsed. Shuffle, repeat and a favorites list are
available, and media keys work while the window is in the background. Clicking a channel's scope mutes
it; right-clicking solos it.

## Searching Modland

`Ctrl+F` searches [Modland](https://ftp.modland.com/). Kollapse downloads Modland's public file index
once (about 6 MB) and searches it locally; the search itself sends nothing over the network. The index
contains about 176,000 modules in supported formats.

Pressing Enter on a result downloads the module to `Music\Kollapse\<artist>` and plays it. No account
or API key is required.

### Discover

`Ctrl+D` plays random modules from Modland until you stop it. A setup page comes first. Press Enter to
start straight away, or narrow it down: type an artist's name and pick from the suggestions (add as
many as you like), choose formats (MOD, XM, S3M and IT by default) and set a size range. The default
range skips files under 10 KB, which cuts out most jingles. Kollapse remembers these settings.

With no artist chosen, Kollapse picks a random artist first and then one of their tracks. Otherwise the
few people with thousands of files on Modland would come up most of the time.

Discover doesn't repeat itself unless you turn that off. Every track it has played is listed in
`discover.txt` in `%APPDATA%\kollapse` (`~/.config/kollapse` on Linux); delete a line and that track
can come up again.

`N` skips, `P` goes back, and `F` keeps the track you're hearing: it's copied to
`Music\Kollapse\<artist>` and added to favorites. The rest is temporary. Only the last 10 tracks stay
on disk, in a `discover` folder in the same place, and the next one downloads while the current one
plays.

## Composing

![The pattern editor](.github/assets/editor.png)

`F2` opens the pattern editor. Notes are entered with the FT2 piano layout, and notes struck together
are placed in adjacent channels. During playback, entered notes go to the row being played. `Ctrl+R`
switches to jam mode, in which keys play notes without recording them. With the cursor on an effect or
volume command, the bar at the bottom says what it does, for example `EC1: cut the note at tick 1`.

The editor also provides:

- block copy, cut, paste, transpose and interpolate, with undo for all edits
- sample editing: loop points, cut, trim, reverse, normalize, WAV import
- volume and panning envelopes, keymaps, auto-vibrato
- a song page for the order list, pattern length, channel count, BPM and speed

### Saving

`Ctrl+S` saves the song next to the original file, which is never overwritten, as `<name>-kollapse` in
the song's own format: XM, S3M, IT or MOD. Other formats are saved as XM. `Ctrl+N` starts a new XM song;
the menu also starts a new S3M, IT or 4-channel MOD song.

Each of the four formats has its own writer, and a song stays in its format through every edit, undo and
autosave. Everything you haven't changed is written back exactly as it was in the original file: sample
rates, Amiga periods, effects, instrument settings, channel setup. A song saved without edits plays the
same as the original, in Kollapse and in other trackers.

The menu's Save as XM / S3M / IT / MOD converts between them:

- Moving to a format that holds more (MOD to XM, IT or S3M; S3M to IT; XM to IT) keeps the notes,
  samples and envelopes. A few effects behave differently between formats, so the result can sound
  slightly different.
- Moving to a format that holds less loses what it can't store: S3M has no envelopes and one sample per
  instrument; MOD also has no volume column, 8-bit samples only, 31 samples and 64-row patterns. XM has
  no channel panning, note cuts or IT's NNA and filters. Any save lists what was left out in the status
  line.

`Ctrl+E` exports a WAV file. Unsaved changes are autosaved every minute.

## Settings

![The seven themes and the settings page](.github/assets/themes.png)

`C` opens the settings page. It covers the colour theme (Kollapse, Amiga, Amber, Phosphor, Midnight,
Paper, Mono), fade length, silence skip, interpolation, stereo width, autosave interval and the download
folder. Settings are stored in `%APPDATA%\kollapse.ini`.

While the Discord app is running, Kollapse shows the song you're playing as your Discord status, with
the artist for anything downloaded from Modland. It only talks to the Discord app on your own computer.
The Discord status setting turns it off.

## Install

Windows, with [Chocolatey](https://community.chocolatey.org/packages/kollapse):

```powershell
choco install kollapse
```

Or by hand: download `Kollapse-Windows.zip` from the [latest release](https://github.com/BaxterWolf/Kollapse/releases/latest)
(or build from source, see below), unzip it, and run in the folder containing the `.exe` files:

```powershell
powershell -ExecutionPolicy Bypass -File install.ps1
```

The script copies `kollapse.exe` and `kollapsew.exe` to `%LOCALAPPDATA%\Programs\kollapse` and adds
that folder to the user PATH.

The release isn't code-signed, so Windows may say it protected your PC the first time you start it.
Click **More info**, then **Run anyway**.

### Verifying a download

Releases are built by GitHub Actions from the tagged source, not on anyone's PC. Each release lists
the SHA-256 hash of each download, and GitHub records where it was built. To check that a download
came from this repository's workflow, use the [GitHub CLI](https://cli.github.com):

```powershell
gh attestation verify Kollapse-Windows.zip --repo BaxterWolf/Kollapse
```

```bash
gh attestation verify Kollapse-Linux-x86_64.tar.gz --repo BaxterWolf/Kollapse
```

### Usage

| Command | |
|---|---|
| `kollapse` | the tracks in this folder |
| `kollapse <folder>` | the tracks in that folder |
| `kollapse song.xm` | play one track |
| `kollapse pack.zip` | open a zip of modules |
| `kollapse -l` | go back to the last folder |
| `kollapse --text` | text characters instead of pixel graphics |
| `kollapse --render <track or folder>` | save each module as a WAV beside it |
| `kollapse --version` | which version this is |

### Linux

On Debian, Ubuntu and Mint, add Kollapse's apt repository once. After that `sudo apt upgrade` brings
new versions along with everything else:

```bash
sudo wget -qO /usr/share/keyrings/kollapse.gpg https://baxterwolf.github.io/Kollapse/kollapse.gpg
echo "deb [arch=amd64 signed-by=/usr/share/keyrings/kollapse.gpg] https://baxterwolf.github.io/Kollapse ./" | sudo tee /etc/apt/sources.list.d/kollapse.list
sudo apt update && sudo apt install kollapse
```

Or install one version by hand: download the `.deb` from the [latest release](https://github.com/BaxterWolf/Kollapse/releases/latest)
and run `sudo apt install ./kollapse_*_amd64.deb`.

On other distributions, download `Kollapse-Linux-x86_64.tar.gz`, unpack it, and copy the two programs to
`~/.local/bin`:

```bash
tar -xzf Kollapse-Linux-x86_64.tar.gz
install -Dm755 -t ~/.local/bin Kollapse/kollapse Kollapse/kollapsew
```

It runs on 64-bit x86 distributions with glibc 2.34 or newer (Ubuntu 22.04, Debian 12, Fedora 35 and
later, Arch). Most distributions put `~/.local/bin` on the PATH once it exists; open a new terminal
after installing.

`kollapse` is the terminal player and `kollapsew` the window version (X11, so it also runs under
XWayland). Media keys work over MPRIS, so desktop media keys, panel players and `playerctl` control
Kollapse. Audio goes through PulseAudio, PipeWire or ALSA, whichever is running. Modland downloads use
the `curl` program.

To build from source instead, the window version needs `libx11-dev` and media keys need
`libdbus-1-dev` (package names on Debian and Ubuntu). Without them `make` builds the terminal player
alone, without media keys.

```bash
sudo apt install libx11-dev libdbus-1-dev
make
make install    # copies kollapse and kollapsew to ~/.local/bin
```

Settings, favorites and the Modland index live in `~/.config/kollapse/`.

## Keys

The function keys follow Schism Tracker. `F1` lists all keys; the most common are:

| Key | |
|---|---|
| `Enter` | play the selected track, open a folder |
| `F5` / `F6` or `Space` / `F8` | play, pause, stop |
| `N` / `P` | next, previous track |
| `S` / `R` | shuffle, repeat (off, track, all) |
| `F` / `Shift+F` | star a track, open favorites |
| `[` / `]` | previous, next subsong |
| `Ctrl+F` | search Modland |
| `Ctrl+D` | Discover: random Modland tracks |
| `C` | settings |
| `F2` / `F3` / `F4` | pattern editor, samples, instruments |
| `F9` / `F10` | song message, song page |
| `Esc` | menu |
| `Ctrl+Q` | quit |

## Build

Windows: MinGW GCC and `mingw32-make` (tested with 32-bit MinGW GCC 6.3). Linux: GCC and `make` (tested
with GCC 15 on Ubuntu 26.04), plus the optional X11 and D-Bus headers above. libxmp, miniz and miniaudio
are included in `third_party/`.

Windows, builds `kollapse.exe` and `kollapsew.exe`:

```powershell
mingw32-make
```

Linux, builds `kollapse` and `kollapsew`:

```bash
make
```

## Credits

- [libxmp](https://github.com/libxmp/libxmp) 4.7.4 by Claudio Matsuoka, Hipolito Carraro Jr and
  contributors (MIT), including Pro-Wizard by Sylvain "Asle" Chipaux
- [miniz](https://github.com/richgel999/miniz) 3.1.2 (MIT)
- [miniaudio](https://github.com/mackron/miniaudio) 0.11.21 by David Reid (public domain or MIT-0), Linux audio
- font8x8 by Daniel Hepper (public domain)
- layout reference: 8bitbubsy's [ft2-clone](https://github.com/8bitbubsy/ft2-clone)
- module search: Modland's public file index; all music remains the work of its authors

## License

[GPL-3.0](LICENSE). Use it, change it, share it. If you distribute a modified version, its source has to
stay open under the same license. The libraries in `third_party/` keep their own licenses (MIT for libxmp
and miniz, public domain or MIT-0 for miniaudio, public domain for font8x8).
