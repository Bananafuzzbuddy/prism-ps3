# Prism

A game launcher for a PlayStation 3 with custom firmware. One screen for your PS1, PS2, PS3 and PSP
games, and a way to copy your own game discs to storage from the couch.

**Before you download: read [TERMS.md](TERMS.md). By downloading, installing or using Prism you
agree to those terms. Prism is free, comes with no warranty, and you use it at your own risk.**

## What it does

**The full list of everything Prism does: [FEATURES.md](FEATURES.md).**

- Lists PS1, PS2, PS3 and PSP games from the internal drive, USB storage and the console's card
  slots, with search and an A to Z strip, and starts them.
- Copies a PS1, PS2 or PS3 game disc you own to storage, named by the game's title. A PS1 disc
  becomes a `.bin` and `.cue`, a PS2 disc an `.iso`, a PS3 disc a folder.
- Plays PS2 games straight from the SD card slot on the early PS3 models that play PS2
  discs (CECHA, CECHB, CECHC and CECHE; limited testing on CECHA / CECHB), with nothing copied to the internal drive.
  PS2 games over 4 GB can sit on a FAT32 card in parts.
- Copies games between storage devices, one or several at a time (mark them with R2): the internal
  drive, USB drives, and from one card slot straight to another. It can delete the original once
  the copy has been read back and found the same. A PS2 game over 4 GB goes to a
  FAT32 USB drive in parts and is shown as one game. PS2 games start from USB only with the PS2 netemu patch.
- Deletes games, one or the marked ones, after two questions, also from a card's exFAT part.
- Memory cards: views, copies and deletes saves, makes new PS2 and PS1 cards (a new 8 MB PS2 card is
  byte for byte what the console itself makes) and renames cards.
- Sends a PS2 save out as a `.psu` file to USB or a card (folder `PS2SAVES`, exFAT cards too) and
  brings one in.
- Puts card games into webMAN's PS2 list, one or the marked ones.
- Opens PSP games in the PPSSPP PS3 port when that is installed (a third launcher choice).
- Continue: the last five games you played, on Triangle from the home screen.
- Looks game covers up by serial from public cover sets (Settings, Game covers). Prism ships none.
- Menus at 60 frames a second, with Prism's own menu sounds (they can be turned off in Settings).
- Help pages on the console (Settings, Help).
- Optional, off by default: **Prism face at start-up** (Settings). Prism's games full screen right after you sign
  in and when you come back from a game, instead of the XMB, and a game started from it goes straight in. L1 + R1
  opens the real XMB. **Tested only on the one console below (Evilnat 4.93 PEX, Cobra 8.5).** Elsewhere Prism
  warns first: it may freeze the XMB at start-up. **Hold L1 while signing in to keep it off for that start.**
- OPL's PAD emulator (**experimental**): a PS3 controller or guitar as a PS2 pad, per game in OPL's game options.
- The PS button menu in OPL games: the PS button on a DS3 or DS4 (and a USB headset's levels) during a game started
  through Prism's OPL entry.
- PS2 network settings on a memory card, edited in Prism's Memory Cards (name, IP, DNS), for PS2 online games.
- Memory cards Prism makes show up in the XMB's Memory Card Utility after you quit Prism (8 MB cards; a 32 MB card is kept off that list).
- Bluetooth DS4 in OPL games (**experimental**, CECHA / CECHB / CECHC / CECHE): see "Bluetooth DS4" below.
- USB devices in PS2 games on consoles without PS2 hardware (**experimental**): see below.

### USB devices in PS2 games (experimental)

Prism can install a patched version of your console's own PS2 emulator (netemu), adding:
- USB headsets, with game sound and microphone
- USB keyboards and mice, in PS2 games that support them
- Using them through a USB hub
- PS2 games from the internal drive or USB storage
- The PS button on a DS4 and a DualSense, for the PS button menu
- DS4 buttons in PS2 games that read button pressure, such as Metal Gear Solid 3
- PS2 games from your PC or NAS over the network (ps3netsrv, Ethernet only; [NETWORK_GAMES.md](NETWORK_GAMES.md)), USB 2.0 speed for PS2 games
  on a USB drive (experimental, off until you turn it on), wireless DS4 and DualSense (the CONTROLLERS page, Bluetooth pad support), and disc copy (X on a PS2 disc copies
  it to the hard drive once, then starts that copy; the game does not play from the disc itself yet). A USB headset on a hub does not slow
  games down, including games that use its microphone.
- New in 0.99: your keys can stay on the console, so later updates need no stick; a real 32 MB PS2 memory card, and a card for slot 2;
  PS2 picture size up to 1080p; less input delay; your own patch and cheat files per game, from a USB drive or a site you choose; PS2 game configs for games on
  a USB drive or a network server, also from a site you choose. What each one does and where it was tried: [FEATURES.md](FEATURES.md).

**Limits:**
- Evilnat 4.93 only (tested on PEX): Prism checks the netemu itself and changes nothing on any other. How to
  install, update and remove it: [INSTALL.md](INSTALL.md), "PS2 netemu".
- PS2 online works over an ethernet cable or Wi-Fi. With a cable in, the cable is used. Wi-Fi was tested on one slim,
  in two games. If you get DNAS error -611, try again or use a cable.
- SOCOM intro and cutscene audio can lag when run from USB. A fix is being worked on.
- With a USB keyboard plugged in, game audio can lag a bit more (seen in SOCOM II with a headset). Unplug the keyboard
  if the game doesn't need it.
- Installing it writes to your console's flash memory and needs a USB stick with your keys the first time. After an Install or Update Prism
  keeps the keys on the console's hard disk for later updates, unless you say no (Triangle in the Install box). You can remove the patch, and the
  kept keys with it, from Settings.
- Network games need an Ethernet cable and one free address on your network for the streaming module; one game at a
  time per PS3. Tested on one slim.
- With USB 2.0 speed on, a USB headset can drop a few microphone packets in the first ~10 seconds of a game started
  from USB, while Prism takes the USB drive over. It works normally after that.
- USB 2.0 speed needs the drive in one of the PS3's own USB ports. Behind a hub the game plays at the old speed.
- A 32 MB card works in PS2 games started from Prism with this netemu patch. On other emulators a game sees no card in it, and it is not on
  the XMB's list: copy or delete its saves in Prism.
- Prism comes with no patch, cheat or config files to choose from and has no site for them built in. It asks only the addresses you type in, one for each kind of file.
- Not every game or device has been tested.

### Bluetooth DS4 (experimental)

On a CECHA, CECHB, CECHC or CECHE, a DS4 can be used over Bluetooth in PS2 games started through Prism's OPL entry.
1. Pair the DS4 with the PS3 first: connect it with a USB cable at the XMB, then unplug it.
2. On Prism's CONTROLLERS page (press Up on the home screen, then choose the controller icon), turn on "Bluetooth pad support"
   (called "Bluetooth DS4 in OPL" before 0.97). Prism reads the pairing from the console
   (it never leaves the console) and again at every OPL start, so a DS4 paired again later just works.
3. Open Prism, start the OPL entry in the PS2 list, pick the game, and press the DS4's PS button once the game is up.

**Limits:**
- CECHA / CECHB (new in 0.96): limited testing. On a tester's CECHA a DS4 connected on the second try and a DualSense worked, with an
  earlier test build. Please report how it goes.
- Only for games started through Prism's OPL entry: not for games Prism starts directly.
  Other PS3 models (with the netemu patch): wireless pads work in PS2 games under netemu with Bluetooth pad support on (the CONTROLLERS page), since 0.97 (tested with a DS4 v2 on one slim; DualSense expected, not yet tested with this release).
- Tested on one console with two DS4s (v2) at once in one game (WWE), with the PS button menu.
- A DS4 paired with another console (a PS4 too) has to be paired with this PS3 again.
- A DualSense Edge and a standard DualSense also worked, in our test on one console.
- Not every game or pad has been tested.

### Known issues

- The OPL build in this version (M17) has had limited testing on CECHA / CECHB consoles. If OPL games misbehave there, please
  report it (Prism's Settings, "Write logs, copy to USB").

- Do not plug in controllers while a game is launching from the OPL menu (it can freeze the console); plug them in
  before starting. On a CECHC / CECHE, USB devices also reconnect about 15 seconds late after an OPL game starts; a fix
  is being worked on.

- **Black screen when a PS2 game starts.** On our test console, a PS2 game start sometimes stayed on a black screen before the PlayStation 2 logo.
  Cause not found. The front power button did nothing there: we had to turn the console off at the back.

- **A DS4 connects at the XMB but does nothing (CECHC / CECHE, after using Bluetooth DS4 in OPL with 0.95).**
  - On 4.93: use "Repair a DS4 at the XMB" on the CONTROLLERS page, then restart the PS3.
  - On other firmware Prism cannot repair this yet. Use the DS4 with a USB cable, or pair it again: on our console that helped until the next restart.
  - Please do not delete the DS4 under Manage Bluetooth Devices to fix this: Prism can then no longer tell the false entry from a real PS3 controller.

- **Too many Bluetooth controllers in OPL (CECHC / CECHE).** Use at most four Bluetooth controllers at once. In our one test, four connected and
  worked, but when a controller was connected during the game (we are not sure which one), all of them kept reconnecting and gave wrong input.
  Extra controllers on a cable are fine. If it happens, quit to the XMB: there everything worked again.

## Status

Early. Prism has been made and tested on **two** consoles:
- a CECHE01 (it plays PS2 discs) on Evilnat 4.93 with Cobra 8.5 and webMAN MOD 1.47;
- a CECH-20xx slim (no PS2 hardware) on Evilnat 4.93 PEX, for the PS2 netemu patch: install and update, SOCOM II from
  the internal drive with a USB headset and online over Wi-Fi, and Half-Life from a USB stick with a headset, keyboard and mouse on a hub.
  What is new in 0.99 was tried on this slim only: the release notes say what, with which build.

Testers have also run it on a CECHA01 and a CECHC01 (see [THANKS.md](THANKS.md)). It does not refuse older custom firmware, but nobody has tried it there: on
anything else you are the first, and it may not work. If you use 0.95 or 0.95.1 on firmware other than 4.93, please
update to 0.96 or later: the 0.96 release notes say why. Read the terms, and "Older firmware" in
[INSTALL.md](INSTALL.md).

What has been tried so far: [COMPATIBILITY.md](COMPATIBILITY.md). Tried a game or a feature yourself?
**[Report a test](../../issues/new?template=test-report.yml)**, working or not.

## Download and install

1. Get `Prism_<version>.zip` from the [Releases](../../releases) page.
2. Follow [INSTALL.md](INSTALL.md) (it is also inside the zip).

You need custom firmware with Cobra, and webMAN MOD (the full edition). If webMAN's Auto-Play is
on, Prism's Settings screen turns it off for you with one choice.

## What Prism changes on a console

- It installs like any other package, into the Game column.
- "Set up PS2 play" (optional, in Settings) adds a few lines to `/dev_hdd0/onxmb.bat` and copies
  two small files to the internal drive. Settings takes them out again.
- On its first start it copies Tiny Tees, a small PS2 mini golf game that comes with Prism (under
  2 MB), into `PS2ISO` on the internal drive, once. Delete it from Prism's PS2 list if you do not
  want it; it is not copied again.
- Starting a PS2 game from the SD card copies nothing: the game is read from the card as it plays.
- "Prism face at start-up" (optional, off by default) copies two files to `/dev_hdd0/plugins` and adds a few
  lines to `/dev_hdd0/autoexec.bat` (webMAN MOD runs it at start-up). Turning it off takes them out again.
- "Bluetooth pad support" on a CECHA / B / C / E (optional, off by default) keeps a copy of the PS3's DS4 pairing in
  `/dev_hdd0/tmp/prism_bt.key` while it is on. Turning it off deletes that file.
- "Repair a DS4 at the XMB" removes false DS4 entries from the PS3's own controller list, only when you choose it.
- With PS2 play set up, a small XMB plugin wakes up a Bluetooth DS4 that does nothing at the XMB. It is in the same `onxmb.bat` lines.
- With the PS2 netemu patch installed, every start of Prism puts its own `/dev_hdd0/tmp/prism_ne.cht` (Prism's own online patches) back. Hand edits there are lost.
- After an Install or Update of the PS2 netemu patch, Prism keeps your two key files in `/dev_hdd0/prism_backup/keys` for later updates, unless
  you say no. "PS2 netemu: Remove" deletes them. They stay if you delete Prism from the XMB without Remove.
- With "PS2 game configs" on, Prism puts one config file beside the image it starts (`<image>.CONFIG`) and takes it away again at the next
  PS2 start. A config file that is not Prism's is never changed or removed.
- A patch or cheat file you choose is copied into Prism's own folder. A 32 MB card is one file beside the console's other PS2 cards
  (`/dev_hdd0/savedata/vmc`).
- Prism writes to flash only if you choose to install the PS2 netemu patch.

## Source

| Folder | What |
|---|---|
| `app/` | the PS3 app (PSL1GHT). `app/src` the code, `app/host` PC tests, `app/build_app.sh` the build |
| `tree/` | the PS2 helper Prism installs: Cobra's PS2 stage2 source plus Prism's card-reader code |
| `launcher/ui/` | the small PS2-side launcher image |
| `out/` | the tested build of the helper that goes into the package |
| `build.sh`, `port_tree.sh`, `apply_prism.py` | how the helper is built |
| `opl/` | OPL for Prism (the M17 build 0.95 ships): the OPL fork's diff (`opl/opl_patch/opl_prism.diff`), the script that applies it (`apply_prism.py`) and the build |
| `ne/` | the PS2 netemu patch: its source (`ne/src`), build (`ne/build_ne.sh`), the patch tools and the released `ne82fix.nepatch` (Prism's own bytes only: no Sony code) |
| `ne/cleanroom/` | the specs the clean-room network code was written from, and where every part came from |
| `selfkit/` | the clean-room library Prism uses to rebuild the console's netemu file (`app/build_app.sh` expects it at `netemu/selfkit_cr`) |
| `vshplug/` | the XMB plugins: Prism face at start-up (`build_mod39.sh`), the memory card plugin (`src/vmcreg.c`) and the two Bluetooth DS4 repair plugins (`src/btfix.c`, `src/ctlfix.c`; `build_plugins.sh`) |

Building needs the ps3dev toolchain and PSL1GHT under Linux or WSL; `app/tools` has the notes. The
build has only ever been run on the author's PC, so expect to adjust paths. The helper is
reproducible. The CECHC / CECHE helper Prism ships for OPL games (`out/lr_opl_bt15b_g5.bin`) is
`LR_OPL=1 LR_REL=1 LR_HUBFIX=1 LR_REL_PB=1 LR_BT=10 LR_BT_LEAN=1 LR_GXHOLD=1 LR_BT_UPFIX=1 LR_BT_EXITFIX=1 bash build.sh <copy of tree> 5 lr_opl_bt15b_g5`,
byte for byte (checked 2026-12-16). The CECHA / CECHB has two: `out/lr_opl_5hf_hw.bin` is `LR_OPL=1 LR_HUBFIX=1 bash build_hw.sh <copy of tree> 5 lr_opl_5hf_hw`,
and the one for Bluetooth, `out/lr_opl_bt13a_rc2_hw.bin`, adds `LR_BT=10 LR_BT_LEAN=1 LR_BT_UPFIX=1 LR_BT_EXITFIX=1` (both checked 2026-12-16).

The netemu patch rebuilds byte for byte from `ne/` with ps3dev's ppu-gcc and your own console's stock
`ps2_netemu.elf` (4.93, sha1 e92af025…): `bash ne/build_ne.sh ne/out`, then `ne/tools/ne_patch.py pack`,
`ne/tools/ne_patch.py build` and `ne/tools/mk_nepatch.py <stock.elf> ne/out/ps2_netemu_ne.elf ne82fix.nepatch --copy 2d2af8:88a1b0:20`.
`ne/src/ne_jup.c` leaves 32 bytes of Sony's Wi-Fi data out: they are taken from your own file, and on the console from its own netemu. Prism never ships Sony's file: the console's own copy is patched on the
console.

Tiny Tees, the PS2 mini golf game Prism carries (`app/setup/tinytees.iso`, version 0.13), is by the
same author. It is included as a ready-made disc image.

## Licence and credits

GPL-3.0: see [LICENSE](LICENSE). Whose work Prism stands on: [NOTICE.md](NOTICE.md).

Thank you to the testers who got Prism working on more consoles: [THANKS.md](THANKS.md).

Prism is not made, approved or supported by Sony. It contains no Sony artwork, logos or sounds.
Copy only discs you own, for your own use, where your law allows it.

## Support

Prism is free. If it saved you some time and you want to say thanks, you can send a
tip here: https://buymeacoffee.com/Bananafuzzbuddy or https://www.patreon.com/c/Bananafuzzbuddy

A tip is a gift. It buys no support, no features and no warranty: the [terms](TERMS.md) apply either way.
