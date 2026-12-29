# Installing Prism

Read `TERMS.md` (in the download: `0 - READ FIRST - TERMS.txt`) before you install.

## What you need

- A PlayStation 3 with custom firmware that includes Cobra. Prism was made and tested on **two**
  consoles, both on Evilnat 4.93. It does not check the firmware number, so it installs and
  runs on older custom firmware too, **untested**: see "Older firmware" below.
- webMAN MOD, the full edition (not Lite), installed and working. webMAN's Auto-Play must be off;
  if it is on, Prism's Settings screen offers "Turn webMAN's Auto-Play off" and does it for you.
- A USB flash drive formatted FAT32.
- To play PS2 games from the SD card slot: a CECHA, CECHB, CECHC or CECHE console (the early models that play
  PS2 discs). Limited testing on CECHA / CECHB. On every other model Prism still lists and
  starts PS1, PS3 and PSP games and copies discs.
- For PS2 games on a console that does not play PS2 discs (experimental): see "PS2 netemu" below.

## Steps

1. On a computer, unzip the download and copy `Prism_<version>.pkg` to the top level of the flash
   drive (not into a folder).
2. Plug the flash drive into the console.
3. On the XMB go to Game, then Package Manager, then Install Package Files, then Standard.
4. Choose the Prism package and press X. Wait for it to finish, then press Circle to go back.
5. Prism is now in the Game column. Start it. (On its first start Prism copies Tiny Tees, the small
   PS2 mini golf game that comes with it, into `PS2ISO` on the internal drive: under 2 MB, once.)
6. The first start shows the terms of use. Read them. After three seconds X means "I agree"; Circle
   quits.
7. Open Settings: press Up on the home screen and choose the last of the four icons at the top (the gear).
   Under THIS CONSOLE, check that webMAN MOD says "answering". If it
   says Auto-Play is on, choose "Turn webMAN's Auto-Play off" on the same screen.
8. For PS2 games from the SD card: in Settings choose "Set up PS2 play", then "Set up". Quit Prism
   (Circle on its home screen) and start it again. Settings must now say "Ready".
   This adds a few lines to `/dev_hdd0/onxmb.bat` and copies two small files to the internal drive.
   Nothing is written to the console's system memory, and Settings can take it out again.
   Starting a PS2 game from the card afterwards copies nothing to the internal drive.
9. Optional, off by default: "Prism face" in Settings shows Prism's games full screen after you sign in, instead of
   the XMB (it needs webMAN MOD). It has been tested on one console only (Evilnat 4.93 PEX, Cobra 8.5); elsewhere Prism
   warns first that it may freeze the XMB at start-up. Hold L1 while signing in to keep it off for that start.
10. Settings, Help answers the common questions.

## PS2 netemu (experimental): PS2 games on consoles without PS2 hardware

This is for PS3 models that can't play PS2 discs natively (CECHG and every later model: the ones that use the PS3's
software PS2 emulator, "netemu"). Prism patches **your console's own netemu** so that PS2 games start from Prism's
list, from the internal drive or a USB drive, with USB headsets (game sound and microphone), USB keyboards and mice in
the games that support them, through a USB hub too, and online. This needs your own scetool keys on a USB stick for
the Install. After an Install or Update that worked, Prism keeps a copy of the two key files on the console's hard
disk, so later updates need no stick: you can say no, and Remove deletes the copy (see "Keeping the keys" below).
Prism never ships a netemu and never writes your keys to a log. It has been tested on one console, a
CECH-20xx slim.

You need **Evilnat 4.93** custom firmware with Cobra, and webMAN. The netemu patch fits that firmware's netemu only:
Prism checks the netemu itself, not the firmware's name, and on anything else the Install stops with "Nothing
changed" and writes nothing. It has been tested on **Evilnat 4.93 PEX**. For online, use an **Ethernet
cable** or the PS3's own Wi-Fi. With a cable in, the cable is used. Wi-Fi was tested on one slim.

**The Install writes to the console's flash (system memory).** Prism keeps the original on the hard drive first and
checks every write, but don't turn the PS3 off while it writes. You use it at your own risk (see the terms).

### Before you start
- If you used the Prism netemu **PC kit** before, put your original netemu back first with the kit's `restore`.
  Prism only patches the netemu exactly as your firmware installed it.
- A USB stick (FAT32).

### Step 1: the keys stick
1. Get scetool 0.2.9. Its `data` folder contains two files named `keys` and `ldr_curves`.
2. On the USB stick, make a folder named exactly `PRISM_KEYS` at the top level.
3. Copy `keys` and `ldr_curves` into it, so you have:
   ```
   PRISM_KEYS\keys
   PRISM_KEYS\ldr_curves
   ```
Prism reads these during the Install (and an Update) and never writes them to a log. After an Install or Update that
worked it keeps a copy of both files on the console's hard disk: see "Keeping the keys" below.

### Step 2: patch the netemu
1. Plug in the keys stick, in any USB port. (No stick is needed if this console has keys kept by an earlier Install
   or Update with Prism 0.99 or later: the box then says "Keys: kept on this console".)
2. Open Prism, go to **Settings** (press Up on the home screen, then choose the gear icon) > **PS2 netemu: Install**,
   and choose **Install**. The box has a line about the keys, "Keys: PRISM_KEYS stick, then kept here (Triangle: no)":
   press **Triangle** there first if you do not want them kept.
   If an older Prism installed its netemu, the row says **PS2 netemu: Update** instead (PS2 games wait until it's
   done): choose it and then **Update**. Prism puts the original back and patches it again with this version.
3. Wait for the message. It can take a while: it decrypts, patches and re-signs about 13 MB.
   **Don't turn the PS3 off during this step.**
4. If it worked, the message starts with "PS2 netemu installed" and says whether the keys are kept on this console.
   If it ends with "Nothing changed", nothing was written. Its log is `/dev_hdd0/tmp/prism_ne_install.log` (it
   contains no keys).
5. Take the keys stick out.

### Keeping the keys (new in 0.99)
- After an Install or Update that worked, Prism keeps `keys` and `ldr_curves` on the console's hard disk, in
  `/dev_hdd0/prism_backup/keys`. The next Update then needs no stick.
- A keys stick in a USB port is always used first.
- To not keep them: press **Triangle** in the Install or Update box before you choose Install or Update. If keys are
  already kept, Triangle there makes Prism use them once more and delete them afterwards.
- **PS2 netemu: Remove** deletes the kept keys too. Triangle in the Remove box deletes only the kept keys and writes
  nothing to flash.
- The kept copy can be read by anything that reads the console's hard disk (FTP, a file manager, other homebrew). It
  stays if you delete Prism from the XMB: delete the keys first, as above, if you do not want that.

### Step 3: the game's network setting (once per memory card, for online games)
PS2 games keep their network settings in one save on the memory card, called **Your Network Configuration**.
Prism edits that save but can't create it from nothing, so make it once with the game:
1. Start the game from **Prism's game list** (not webMAN). Put its ISO in either place:
   - **A USB stick or drive** (FAT32), folder `PS2ISO` at the top level, for example `PS2ISO\Call of Duty 3 (USA).iso`.
     FAT32 can't hold a file of 4 GB or more. Put a bigger game on the internal drive, or let Prism copy it
     from there to the stick: it splits the game into parts.
   - **The internal drive:** `/dev_hdd0/PS2ISO/` (copy it with webMAN's file manager or FTP).
2. In the game's network setup, make a setting: **Ethernet**, **automatic (DHCP)**. Save it to the memory card in
   slot 1, then quit the game.

Then set its DNS in Prism:
1. In Prism, open **Memory Cards** (press Up on the home screen, then choose the memory card icon), choose the card,
   press **X** on **Your Network Configuration**, and choose **Network settings**.
2. Pick the setting, go to **DNS**, and press left/right until it shows the server for your game:
   - **SaveMGO (107.161.80.126)** for Metal Gear Online.
   - **NetworkMemories (193.70.35.100)** for Call of Duty 3 and the other games they host.
   - Or press **X** on DNS to type any server.
3. Choose **Done**, then **Write to the card**. Prism keeps a backup of the whole card before it writes.

Good to know:
- Games list the settings by their label, for example "Setting 1". A card holds up to **6** settings.
  **Add a setting** copies the chosen one, so you can keep one per online service.
- Nothing is written until you choose **Write to the card**. Circle leaves without changing the card.

### Step 4: play
1. Plug in what the game uses: a USB headset, keyboard or mouse, straight in or through a USB hub. With a USB keyboard
   plugged in, game audio can lag a bit more: unplug it if the game doesn't need it.
2. For online: on Prism's **NETWORK** page (press Up on the home screen, then choose the first icon), make sure
   **PS2 online** is **on** (the row reads "PS2 online: on"). If it's off, the game says the network adapter is not
   connected.
3. Start the game from **Prism's game list** and, online, choose your setting in its network menu.
4. **Call of Duty 3:** make an account on the NetworkMemories website first, then log in with it in the game.
5. **MGO:** use **Disc 2**, the online disc. **Join** an existing game. If hosting says "Cannot create game", that's
   your router's NAT, not Prism.
6. **Other games:** a PS2 game can only go online if fans run a replacement server for it, and each server has its own
   DNS address and usually its own account sign-up. Prism doesn't run any servers. Set that DNS in Step 3.
7. Known issues: SOCOM intro and cutscene audio can lag when run from USB (a fix is being worked on); MGO can freeze
   partway through a match.

### To undo it
- **The netemu:** Prism > **Settings** > **PS2 netemu: Remove**, then **Remove** at "Put the original netemu back?",
  puts your original netemu back from the copy Prism kept on the hard drive
  (`/dev_hdd0/prism_backup/ps2_netemu.self`: don't delete it). Remove doesn't need the keys stick. The message
  starts with "The original netemu is back". Remove also deletes the keys kept on this console, and the message
  says so.
- **A memory card:** before every write, Prism keeps the card as it was in `/dev_hdd0/tmp/prism_vmc_bak/`.
  `<card>.VM2.orig` is the card before Prism first changed it, and `<card>.VM2.last` is the card before the most
  recent change.

Thanks to the **SaveMGO** and **NetworkMemories** communities, who keep these games' servers running.

## Older firmware

We have only run Prism on firmware 4.93. On anything else you are the first to
try it, at your own risk (see the terms).

- Listing and starting PS1, PS3 and PSP games, and copying discs, do not depend on the firmware
  number. They need Cobra and webMAN MOD.
- PS2 games from the SD card need Cobra 8.3, 8.4 or 8.5 (firmware 4.84 to 4.93), because the helper
  Prism installs is built on the part of Cobra that is the same in those versions. On a firmware it
  was not tested on, Settings says "Ready, but not tested here". If a PS2 game then gives a black
  screen, hold the power button until the console turns off; nothing was written to the console's
  system memory, and "Remove the PS2 setup" in Settings takes the helper out again.
- Two small XMB add-ons run only on 4.93: the one that wakes a Bluetooth DS4 at the XMB, and the one that puts a new or
  renamed memory card on the XMB's list. On other firmware Prism does not load them, and takes the DS4 lines of 0.95.1
  out of `onxmb.bat` the first time you start it. Restart the console after that.
- On older Cobra versions Prism says "Not on this console" for PS2 games from the card and leaves
  the PS2 emulator alone.

## Where games go

| Games | Folder | On |
|---|---|---|
| PS1 | `PSXISO` (.bin with its .cue) | internal drive, USB storage, a card in a card slot |
| PS2 | `PS2ISO` | internal drive |
| PS2 | `PS2ISO` (exFAT part) or `PS2PRISM` (FAT32 part, parts under 4 GB) | the SD card |
| PS3 | `GAMES` (folders) or `PS3ISO` | internal drive, USB storage |
| PSP | `PSPISO` | internal drive, USB storage, a card in a card slot |

Prism can make these copies itself from your own discs: put a disc in, choose it in its list, press
Square.

## Removing Prism

In Settings choose "Remove the PS2 setup" if it is set up, and "PS2 netemu: Remove" if the PS2 netemu is installed
(otherwise the patched netemu stays in flash, and the kept keys stay on the hard disk). Then delete Prism in the Game column
(Triangle, Delete). Your games, copies and memory cards stay where they are.

## Support

Prism is free. If it saved you some time and you want to say thanks: https://buymeacoffee.com/Bananafuzzbuddy or https://www.patreon.com/c/Bananafuzzbuddy

A tip is a gift. It buys no support, no features and no warranty: the terms apply either way.
