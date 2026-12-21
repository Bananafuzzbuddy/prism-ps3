# Prism: the full feature list (0.97)

One launcher for PS1, PS2, PS3 and PSP games on a PS3 with custom firmware (Cobra and webMAN MOD).

**Which console is which:** "early models" means CECHA, CECHB, CECHC and CECHE (they play PS2 discs). "Other models" means CECHG and later, including slims. **Experimental** means limited testing.

## Contents
Game lists · Starting games · File and drive formats · PS2 from a card · OPL · PS2 netemu · PS2 online · Disc copying · Copying, moving, deleting · Memory cards and saves · PSP · Covers and looks · Prism face · Settings, help and logs · Safety

## Game lists
- PS1, PS2, PS3 and PSP games, each with its own list on one home screen
- Reads the hard drive, USB storage and every card slot (SD, Memory Stick, CompactFlash) at the same time
- Search by name
- A to Z strip, with **L1/R1** to jump by letter
- **SELECT** looks for games again
- Every action is on the controller, with button hints at the bottom of the screen
- On-screen keyboard for searches, card names and network settings
- Game names looked up from the disc's code
- "Clean" game names (optional): hides the code at the front of a file name
- Continue: **Triangle** on the home screen lists your last five games
- Shows how many times you started a game from Prism, and how long ago
- The disc in the drive appears as a round disc with its cover
- Says which folder to use when a list is empty

## Starting games
- PS1, PS2, PS3 and PSP games start from Prism
- **PS3 games from USB** or the hard drive, as an ISO or a folder
- PS3, PSP and PS1 games from the exFAT part of a card or from an exFAT USB drive (exFAT USB drives: not tried on a console)
- Unmounts a leftover PS3 card game at start-up
- Turns webMAN's Auto-Play off for you if it is on
- Installs without checking your firmware number, and warns when a setup is untested

## File and drive formats

| Games | Formats | Cards and USB drives |
|---|---|---|
| PS1 | `.bin` (with its `.cue`), `.iso`, `.img` | FAT32 or exFAT |
| PS2 | `.iso`, `.bin`, split `.iso.0`, `.iso.1` ...; `.zso` through OPL (not tried) | FAT32 or exFAT |
| PS3 | `.iso`, split `.iso.0`, or a game folder | FAT32 or exFAT (folders cannot go to an exFAT card) |
| PSP | `.iso`, `.cso` (`.iso` only on exFAT) | FAT32 or exFAT |

FAT32 cannot hold one file of 4 GB or more: split the game into parts or use exFAT.

## PS2 from a card (early models)
- Plays straight from the card, with nothing copied to the hard drive
- exFAT card (folder `PS2ISO`) or FAT32 card (folder `PS2PRISM`)
- Games over 4 GB on a FAT32 card, played from parts as one game
- Every card slot works, and each game starts from the slot it is in
- Uses your console's own PS2 memory cards, network, language and TV settings
- One-time setup from Settings, and it can be removed from there
- The setup updates itself when a new Prism carries a newer one
- Adds card games to webMAN's PS2 list, one or all of them
- Warns about a card adaptor that returns bad data, and leaves that slot alone

## Open PS2 Loader for Prism (early models; limited testing on CECHA / CECHB)
- One **OPL** entry listing the PS2 games on every card
- `.iso`, `.bin` CD images (data track only) and `.zso`, in `CD`, `DVD`, `PS2PRISM` or `PS2ISO`
- OPL's per-game settings and cheats
- Saves to the console's own PS2 memory cards, never to your SD card
- "Restart game" keeps every card listed
- In-game reset is off by default, which fixes hangs at some intros
- PS button menu with a DS3 or DS4
- PAD emulator: use a DS3, DS4 or Guitar Hero / Rock Band guitar as a PS2 pad, per game (**experimental**)

### Bluetooth DS4 in OPL (early models, **experimental**; limited testing on CECHA / CECHB)
- Wireless DS4 in games started through OPL
- Two DS4s at once
- Uses the pairing the console already has
- A fix for the first press of the PS button
- Leaves no false DS4 entries in the PS3's controller list
- A DualSense Edge and a standard DualSense also worked, in one test

## PS2 on other models: the netemu patch (**experimental**, Evilnat 4.93, tested on PEX)
- Patches your console's own PS2 emulator; installs, updates and removes from Settings
- Keeps a backup of the original and checks every write
- PS2 games from the hard drive or a USB drive (FAT32 tested)
- USB headsets: game sound and microphone
- Plug a headset in while the game is running (hot-plug)
- Mic, Chat and Game volume levels in the PS button menu, saved between games
- USB keyboards and mice in games that support them
- USB hubs: headset, keyboard and mouse at the same time
- Online play over Ethernet or Wi-Fi (a LAN cable is used first; Wi-Fi tested on one slim)
- **PS button with a DS4 or DualSense** in PS2 games, for the PS button menu (tested in SOCOM II and, with a DS4, Metal Gear Solid 3)
- **DS4 buttons in PS2 games that read button pressure**, such as Metal Gear Solid 3
- **Disc copy to the hard drive:** with a PS2 disc in, X copies the disc to the hard drive once (about 10 minutes for a DVD), then starts that copy; a copy already on the hard drive (found by the disc's code) starts at once; in one test it copied again anyway, so if that happens, stop the copy and start your copy from its game page. The game runs from the hard drive, not the disc: playing straight from a disc is not possible yet on these consoles (new in 0.97)
- **Network games (new in 0.97, experimental):** play PS2 games from your PC or NAS with ps3netsrv, over an Ethernet cable. They show in the PS2 list as NET and start like any other game; nothing is copied. Set up with a two-line `netgames.txt` (tested on one slim: Tiny Tees, SOCOM II)
- **PS2 USB 2.0 speed (new in 0.97, experimental, off until you turn it on):** PS2 games started from a USB drive read it at USB 2.0 speed (about 27 MB/s in our test); hard drive and network games are not changed (tested on one slim: Call of Duty 3, SOCOM)
- **Wireless DS4 and DualSense in PS2 games**: Settings, Bluetooth pad support (off until you turn it on; needs the PS2 netemu). After pairing a new pad, start Prism once (new in 0.97; tested on one slim with a DS4 v2, games started from Prism and webMAN; DualSense expected, not yet tested with this release)
- **A USB headset on a hub no longer slows down PS2 games**, including games that use its microphone (new in 0.97; network and USB games, tested on one slim)

## PS2 online network settings
- Online patches for Metal Gear Solid 3 Subsistence (disc 2) and Area 51 (USA, not yet played online by us), used by themselves on netemu consoles
- Edit a memory card's network settings from Prism: name, IP and DNS
- Presets for community game servers, or type your own DNS
- Up to 6 settings on a card, so you can keep one per service
- Add a setting by copying one, and give each its own label
- Backs up the card before writing
- "PS2 online" on/off switch (netemu consoles)
- **Per game (new in 0.97):** Square on a PS2 game opens its page; the Server row picks a DNS preset for that game only (tested: SOCOM II online through PSRewired)

## Copying your own discs
- Copies PS1, PS2 and PS3 discs, named by title
- PS1 becomes `.bin` and `.cue`, PS2 an `.iso`, PS3 a folder
- **Splits big PS2 games for you:** a game over 4 GB ripped or copied to a FAT32 card is split into parts automatically; to exFAT it stays one whole file
- PS2 discs and games over 4 GB also go to a FAT32 USB drive in parts; Prism shows, starts, copies back and deletes them as one game (a disc over 4 GB straight to USB: not tried on a console)
- Choose the destination; each device shows its free space, or why it cannot take the game
- Continues by itself when you reinsert a disc
- Circle stops a copy, and a stopped or failed copy leaves nothing behind
- Tells you if part of a disc could not be read

## Copying, moving and deleting games
- Between the hard drive, USB drives and cards, including card to card
- Several games at once: mark with **R2**, then **Square**
- Move: the copy is read back and compared before the original is deleted
- Keep PS2 games on a USB drive (they only start from USB with the netemu patch)
- Delete one game or many, including from exFAT cards and drives, after two questions

## Memory cards and saves
- View saves, with their spinning 3D icons
- Copy and delete saves
- Move a save out to a `.psu` and take it off the card, if you choose
- Switch between cards with **L1/R1**, and reread them with **SELECT**. Prism shows every card on the hard drive (0.96: up to 8)
- **START** opens the menu for new cards and renaming
- Make new PS2 cards (identical to ones the console makes) and PS1 cards
- Rename cards
- **Delete a card** (new in 0.97): asks twice, then moves the card file to a backup folder
- **A memory card per game** (new in 0.97): the game page's Memory card row picks which card a PS2 game gets in slot 1
- Export saves as `.psu` files to USB or a card (`PS2SAVES` folder), and import them
- `.psu` files work with uLaunchELF and PCSX2 tools
- Backs up a card before changing it
- New cards show up in the XMB's Memory Card Utility after you quit Prism

## PSP
- Plays straight from a card, with no copy on the hard drive
- Choose the Minis or Remaster launcher, for all games or per game
- PPSSPP support if you have the PS3 port installed: per game or as the default
- With PPSSPP build 314 or later, the game starts directly

## Covers and looks
- Game covers found by the disc's code and the game's own icon (Prism ships none)
- Remove a wrong cover and search again
- 60 fps menus, with an older drawing mode if your screen stays black (hold **L1 + R1** at start)
- Prism's own menu sounds, with an off switch
- Moving background on loading screens, so you can tell it has not frozen
- Tiny Tees, a small nine-hole PS2 mini golf game, included

## Prism face at start-up (optional, **experimental**, tested on one console)
- Prism opens full screen after you sign in and when you come back from a game
- Games start straight from it
- Choose to open by itself, or with **L1 + R1**
- Hold **L1** while signing in to skip it

## Settings, help and logs
- Help pages on the console
- Shows console type, webMAN status, storage devices and free space
- "Check the console again"
- **"Repair a DS4 at the XMB"**: removes false DS4 entries that 0.95 could cause (early models on 4.93), only when you choose it
- Wakes up a Bluetooth DS4 that does nothing at the XMB, each time the XMB starts (with PS2 play set up)
- The XMB add-ons (DS4 wake-up, cards on the XMB, DS4 repair) check the exact XMB file: on Evilnat 4.93 PEX and 4.93 CEX they load, on other system software Prism does not load them (new in 0.97; 4.93 CEX limited tested). After a firmware change, the DS4 wake-up can still load at XMB start until you start Prism once on the new firmware, and Prism's face over the XMB keeps loading until you set "Prism face" to off in Settings
- "Write logs, copy to USB" for bug reports, with no console ID, serial number or account details
- Terms of use shown on first start

## Safety
- Flash is written only if you install the netemu patch
- Everything Prism adds can be taken out from Settings
- Your games, copies and memory cards stay if you delete Prism

Tested on a small number of consoles. See the release notes for what has been tried where.
