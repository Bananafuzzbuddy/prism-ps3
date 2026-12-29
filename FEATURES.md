# Prism: the full feature list (0.99)

One launcher for PS1, PS2, PS3 and PSP games on a PS3 with custom firmware (Cobra and webMAN MOD).

**Which console is which:** "early models" means CECHA, CECHB, CECHC and CECHE (they play PS2 discs). "Other models" means CECHG and later, including slims. **Experimental** means limited testing.

**The [TESTED] notes** say where a change since 0.97 was tried. 0.98 was never published, so its changes are marked "new in 0.99" here too. The released build shows "0.99 (2026-12-29)" in Settings. It is the build called "0.99 test 9" with the version text changed and nothing else. Test 9 is test 8 plus the addresses for patch and cheat files; its netemu patch is test 8's, unchanged. 0.99 test 8 ran on the slim on 2026-12-28, 0.99 test 5 on 2026-12-26 and 0.99 test 7 on 2026-12-27 and 28. Each of the three carried its own version of the netemu patch; the released one is test 8's. The 0.98 builds of 2026-12-22, 12-23 and 12-24 ran there from 2026-12-22 to 12-25. A note names the build its result is from. The released build itself ran on the slim on 2026-12-29: the install, addresses typed for patch and cheat files, files fetched from them, and five PS2 starts (four from the hard disk, one from a USB drive). Among them were a start with a fetched patch, one with a fetched cheat, and one with a 32 MB card in both slots. On our CECHE01, an earlier 0.99 build of 2026-12-28, without the address fetch for patches and cheats, was installed, and one PS2 game was started, played for about a minute and quit, by the tester's word. The released build was installed there on 2026-12-29: Settings showed its version, the row for game file addresses said that such files are for PS3 models without PS2 hardware, and one PS2 game (Crazy Taxi) started, ran and quit normally, by the tester's word. No 0.98 or 0.99 build has run on a HEN console. No PSP game has been started on a console with a 0.98 or 0.99 build, and no PS1, PS3 or network game with a 0.99 build.

## Contents
Game lists · Starting games · File and drive formats · PS2 from a card · OPL · PS2 netemu · PS2 picture, delay, patches and configs · PS2 online · Disc copying · Copying, moving, deleting · Memory cards and saves · PSP · Covers and looks · Prism face · Settings, help and logs · Safety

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
- **Four icons at the top of the home screen** (new in 0.99): Network, Controllers, Memory Cards and Settings. Press **Up** on the home screen. Memory Card and Settings were tiles before: the home screen now has the four game tiles only [TESTED: slim, 0.99 test 5, 7 and 8; early models pending]

## Starting games
- PS1, PS2, PS3 and PSP games start from Prism
- **PS3 games from USB** or the hard drive, as an ISO or a folder
- PS3, PSP and PS1 games from the exFAT part of a card or from an exFAT USB drive (exFAT USB drives: not tried on a console)
- Unmounts a leftover PS3 card game at start-up
- Turns webMAN's Auto-Play off for you if it is on
- Installs without checking your firmware number, and warns when a setup is untested
- **Circle cancels a PS2 or PS1 start that Prism makes itself** (new in 0.99): while the screen says "STARTING ... Circle: cancel" (from the moment "Circle: cancel" appears until about 2.5 seconds after the game is mounted), Circle stops the start, unmounts the game and returns to the list; the play count does not go up. PSP and PS3 starts, and PS2 or PS1 starts that Prism hands straight to the XMB, are not offered it: the screen does not say "Circle: cancel" there [TESTED: slim, the 0.98 build of 12-24, a PS2 game from a USB drive: Circle pressed while the game was being mounted cancelled the start, twice, and the list came back; a third start with no Circle ran after the 2.5 second wait, and the play count went up once, for that start. A PS1 game from a USB drive started after the same 2.5 second wait. Cancelling a PS1 start is not confirmed on a console: in two tries on the slim Circle was pressed after choosing the game and the game did not start, but Prism's log of starts has no entry for either try, and the screen was reported to say that the disc drive changed. Why is not known yet. A PS3 game from a USB drive: the screen offered no cancel, Circle pressed while the game was being mounted did nothing, and the game started. Not seen on that build: a cancel in the 2.5 seconds after the mount (the 0.98 build of 12-23 cancelled there once). Not tried on a console: a PSP start, and a PS2 or PS1 start that Prism hands straight to the XMB; that those show no "Circle: cancel" is from reading the code and from tests on a PC. The 0.99 test sittings had no cancel step. E01 pending]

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
- **Your keys can stay on the console** (new in 0.99): after an Install or Update Prism keeps the two key files on the hard disk (`/dev_hdd0/prism_backup/keys`), and the next Update needs no stick. A stick in a USB port is used first. Triangle in the Install box says no. Remove deletes the kept keys too, and Triangle in the Remove box deletes only them. The kept copy can be read by anything that reads the console's hard disk, and it stays if Prism is deleted from the XMB: use Remove first [TESTED: slim. 0.99 test 5: an Update from the stick kept the keys. 0.99 test 7: the next Update ran from the kept keys. 0.99 test 8: with the stick plugged in, the stick was read. Not tried on a console: saying no, and deleting the kept keys]
- On PS3HEN the Install row is hidden and reads "PS2 netemu: needs a CFW": PS2 disc images do not start on HEN (new in 0.99) [TESTED: pending]
- Keeps a backup of the original and checks every write
- PS2 games from the hard drive or a USB drive (FAT32 tested)
- USB headsets: game sound and microphone
- A USB microphone without a speaker is taken as the game's headset (new in 0.99; USB audio class 1, 16-bit, with 48,000 Hz among its rates) [TESTED: on a PC only]
- Plug a headset in while the game is running (hot-plug)
- Mic, Chat and Game volume levels in the PS button menu, saved between games
- USB keyboards and mice in games that support them
- USB hubs: headset, keyboard and mouse at the same time
- Online play over Ethernet or Wi-Fi (a LAN cable is used first; Wi-Fi tested on one slim)
- **PS button with a DS4 or DualSense** in PS2 games, for the PS button menu (tested in SOCOM II and, with a DS4, Metal Gear Solid 3)
- **DS4 buttons in PS2 games that read button pressure**, such as Metal Gear Solid 3
- **Disc copy to the hard drive:** with a PS2 disc in, X copies the disc to the hard drive once (about 10 minutes for a DVD), then starts that copy; a copy already on the hard drive starts at once. Prism finds the copy by the disc's title ID, whatever the file is called, so a disc is not copied twice (fixed in 0.99) [TESTED: slim, a 0.98 build: with Metal Gear Solid 3 disc 2 in the drive, the copy named MGS3D2.ISO started; no second copy was made]. The game runs from the hard drive, not the disc: playing straight from a disc is not possible yet on these consoles
- **Network games (experimental):** play PS2 games from your PC or NAS with ps3netsrv, over an Ethernet cable. They show in the PS2 list as NET and start like any other game; nothing is copied. Set the addresses on the console: the NETWORK page, Network games, Triangle opens a sheet with Server, Port, Streaming address, Save and Test (new in 0.99) [TESTED: slim, on the 0.98 build of 12-22 only, where the row was under Settings: the sheet, Save, Test (two games listed), the PS3's own address and one ending in .255 refused. No network game was started on a 0.99 build]; a two-line `netgames.txt` still works (tested on one slim: Tiny Tees, SOCOM II). On Wi-Fi Prism says "Network games need a cable for now: the PS3 is on Wi-Fi" [TESTED: slim, 0.99 test 7]
- **PS2 USB 2.0 speed (experimental, off until you turn it on, on the CONTROLLERS page):** PS2 games started from a USB drive read it at USB 2.0 speed (about 27 MB/s in our test); hard drive and network games are not changed (tested on one slim: Call of Duty 3, SOCOM). The drive must be in one of the PS3's own USB ports: behind a hub it cannot switch, and the game plays at the old speed [TESTED: slim. 0.99 test 7: Call of Duty 3 behind a hub, the old speed in two starts, slow and choppy. 0.99 test 8: Tiny Tees, a very small game, in one of the slim's own ports: USB 2.0 speed, about 25 MB/s by the emulator's log, in a start of about 21 minutes. The released build: Call of Duty 3 from a drive in one of the slim's own ports ran at USB 2.0 speed, 27 MB/s by the emulator's log with no read error, and smoothly by the tester's word.]
- **Wireless DS4 and DualSense in PS2 games**: the CONTROLLERS page, Bluetooth pad support (off until you turn it on; needs the PS2 netemu). After pairing a new pad, start Prism once (tested on one slim with a DS4 v2, games started from Prism and webMAN; DualSense expected, not yet tested with this release)
- **A USB headset on a hub no longer slows down PS2 games**, including games that use its microphone (network and USB games, tested on one slim)

## PS2 picture, delay, patches and configs (other models with this Prism's netemu patch; all new in 0.99)
- **Less input delay:** a PS2 game gets a fresher controller reading, and a finished picture waits less before it is shown. On for every game; "Less input delay" on a game's page turns it off for that game. In the one game we measured (Area 51, timed by the emulator itself) the delay was about 10.6 ms shorter [TESTED: slim. An emulator test build of 2026-12-27: that measurement. 0.99 test 7: in step with the picture at 1080i, 1080p and 720p by the emulator's log, and Off took it away. 0.99 test 8: three clean starts, two with a DualShock 3 on its cable and the PS button menu opened, one of about 21 minutes. Not tried: a PAL (50 Hz) game]
- **PS2 picture size:** Auto, Native, 720p, 1080i or 1080p, per game ("Picture size" on a game's page) with a default on the CONTROLLERS page ("PS2 picture size"). The PS3's Display Settings must allow the size, or the picture stays as with Auto. The PS button menu keeps its normal size at 1080i and 1080p [TESTED: slim. 0.99 test 5: 1080i and 1080p sent, by the emulator's log. 0.99 test 7: the PS button menu at its right size at 1080i and 1080p; starts at 1080i, 1080p and 720p. 0.99 test 8: three starts at 1080p. Native: not looked at on a console. How fast heavy games run at 1080: not measured]
- **Your own patch and cheat files, per game:** PCSX2 `.pnach` files and PS2RD `.cht` files, from a USB drive (folders `PRISM_PATCHES` and `PRISM_CHEATS`) or beside the game. "Patches and cheats" on a game's page, or "Game patches and cheats" on the NETWORK page, chooses a file and what is on in it; Prism copies the file onto the console. For a game on a network server only `.cht` files can be used. Prism comes with no patch or cheat files to choose from; it can ask a site you type for them, see below (its own online patches for two games, under PS2 online below, are built in and used by themselves) [TESTED: slim, 0.99 test 5: a `.cht` file with one widescreen line switched on for Metal Gear Solid 3 disc 2: in effect by the emulator's log, widescreen by the tester's word. The released build: a `.pnach` widescreen patch for Resident Evil: Outbreak and a `.cht` widescreen cheat for Area 51, both fetched by Prism from typed addresses, were switched on, and each was applied in a start by Prism's and the emulator's logs; the patch gave a widescreen picture by the tester's word. A fetched patch for Metal Gear Solid 3 disc 2 holds lines Prism cannot run: its entry reads "Cannot run here" and cannot be switched on.]
- **PS2 game configs:** with the PS2 config pack (PS2CONFIG) installed on the console, Prism puts a game's config in place at each start, also for a game from a USB drive or a network server. A config of your own beside the game is used as it is. One thing a config can switch on is button pressure: without it the PS3's emulator turns every press of a DualShock 3 button into a full press. NETWORK page, "PS2 game configs", on by default [TESTED: slim, 0.99 test 5, Metal Gear Solid 3 disc 2 from a USB drive: off, the gun fired on every slow release of Square; on, it did not. No other game looked at]
- **Config, patch and cheat files from sites you choose:** NETWORK page, "Game file addresses": one address each for `.CONFIG`, `.pnach` and `.cht` files. Prism asks for one game's file, or for all your games' with "Fetch for all my games"; "Patches and cheats" on a game's page can search too. A fetched patch or cheat file switches nothing on: you choose what is on. https only. A site sees the console's network address and the serial of every game asked for, and for a patch file the checksum of the game's program: use sites you trust. Prism comes with no address of its own and names no site (new in 0.99) [TESTED: slim. Patch and cheat files, the released build: an address was typed for each. "Fetch for all my games" asked for eight patch files: three were saved, two were the same as on the console and three were not on the site, by Prism's log. Cheat files for five games were saved. The cheat address had been mistyped, and Prism found no file for any game until it was corrected (from a PC). With an entry of a fetched patch switched on, fetching that file again was refused. Config files: 0.99 test 5: a fetch failed because the site's certificate was not accepted. 0.99 test 8: an address typed and stored, the fetch for all games reported as working by the tester, no line of it in Prism's log. The rest: tests on a PC]
- The picture size, input delay and patch rows, and the 32 MB card, are grey, with the reason, until this Prism's PS2 netemu is installed or updated. The config rows and the server search do not need it

## PS2 online network settings
- Online patches for Metal Gear Solid 3 Subsistence (disc 2) and Area 51 (USA, not yet played online by us), used by themselves on netemu consoles
- Edit a memory card's network settings from Prism: name, IP and DNS
- Presets for community game servers, or type your own DNS
- Up to 6 settings on a card, so you can keep one per service
- Add a setting by copying one, and give each its own label
- Backs up the card before writing
- "PS2 online" on/off switch (netemu consoles; on the NETWORK page)
- **Per game:** Square on a PS2 game opens its page; the Server row picks a DNS preset for that game only (tested: SOCOM II online through PSRewired)
- **Server row on Auto** (new in 0.99, on by default): if Prism's table knows a community server for the game, it adds one network setting named after that server to the game's memory card at start and changes no other setting; Off gives the 0.97 behaviour [TESTED: slim, by Prism's own log only: Auto added the setting for Call of Duty 3 on the 0.98 build of 12-22 and found it in place on the 0.98 builds of 12-23 and 12-24; not looked at inside a game]
- **Server table by game** (new in 0.99): SOCOM series, Syphon Filter: The Omega Strain, Killzone, ATV Offroad Fury 2, Hot Shots Golf Fore!, Gran Turismo 4 Online beta (PSRewired); Call of Duty 3, Star Wars Battlefront I and II (NetworkMemories, free account needed); Need for Speed Underground (PS2Online). Only SOCOM II was played online by us [TESTED: slim, the lookup only, on a 0.98 build: Call of Duty 3 gave NetworkMemories; nothing played online on a 0.98 or 0.99 build]
- **PS2 online servers: search** (new in 0.99): the NETWORK page asks each community server in the table whether it answers, and lists your PS2 games with their servers [TESTED: slim, 0.99 test 5: all four servers answered]

## Copying your own discs
- Copies PS1, PS2 and PS3 discs, named by title
- PS1 becomes `.bin` and `.cue`, PS2 an `.iso`, PS3 a folder
- **Splits big PS2 games for you:** a game over 4 GB ripped or copied to a FAT32 card is split into parts automatically; to exFAT it stays one whole file
- PS2 discs and games over 4 GB also go to a FAT32 USB drive in parts; Prism shows, starts, copies back and deletes them as one game (a disc over 4 GB straight to USB: not tried on a console)
- Choose the destination; each device shows its free space, or why it cannot take the game
- Continues by itself when you reinsert a disc
- Circle stops a copy. A stopped or failed copy of a PS1 or PS2 disc leaves nothing behind. A stopped or failed copy of a PS3 game, or of a PS1, PSP or PS3 image from one mounted drive to another, leaves a partial copy: delete it before you use that game
- Tells you if part of a disc could not be read

## Copying, moving and deleting games
- Between the hard drive, USB drives and cards, including card to card
- PS1, PSP and PS3 images on a card's exFAT part or on an exFAT USB drive can be copied from there to the hard disk, another card's FAT32 part or another USB drive (new in 0.99). The original always stays, and an image over 4 GB goes to the hard disk only [TESTED: tests on a PC; not confirmed on a console]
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
- **32 MB PS2 cards** (new in 0.99; other models, with this Prism's PS2 netemu installed): START offers a new PS2 card as 8 MB or 32 MB. A 32 MB card is one file and one card to the game. It works in PS2 games started from Prism; on other emulators a game sees no card in it. It is not on the XMB's list: copy or delete its saves only in Prism, where saves go between 8 MB and 32 MB cards both ways. A start with one takes about a second longer [TESTED: slim. 0.99 test 5: a card made, a game saved to it, saves copied to a second 32 MB card and to an 8 MB card, and the XMB's Memory Card Utility showed no 32 MB card. 0.99 test 7 and test 8: twelve more starts with a 32 MB card in slot 1, each read without an error by the emulator's log. Not on early models]
- Rename cards
- **Delete a card**: asks twice, then moves the card file to a backup folder
- **Memory cards per game**: the game page's "Card, slot 1" row picks which card a PS2 game gets in slot 1. "Card, slot 2" (new in 0.99) picks slot 2's: the XMB's card, no card, or a card file. One card is never in both slots [TESTED: slim. 0.99 test 7: an 8 MB card in slot 2 beside a 32 MB card in slot 1, ten starts, by the emulator's log. 0.99 test 8: slot 2 set to slot 1's card was left empty, as the starting screen said. The released build: Tiny Tees was started with a 32 MB card in slot 1 and another in slot 2, and both were read without an error by the emulator's log. No card in slot 2: set and reported as right by the tester on test 8, no game started with it. Early models pending]
- Export saves as `.psu` files to USB or a card (`PS2SAVES` folder), and import them
- `.psu` files work with uLaunchELF and PCSX2 tools
- Backs up a card before changing it
- New cards show up in the XMB's Memory Card Utility after you quit Prism (8 MB cards; 32 MB cards are kept off that list)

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
- One screen: storage and About in the left column, the settings on the right. Network settings and controller settings have their own pages, opened from the icons at the top of the home screen (new in 0.99) [TESTED: slim. The one-screen layout: on the 0.98 build of 12-22 only, at one screen resolution. The NETWORK and CONTROLLERS pages: 0.99 test 5, 7 and 8. E01 pending]
- Help pages on the console
- Shows console type, webMAN status, storage devices and free space
- "Check the console again"
- **"Repair a DS4 at the XMB"** (CONTROLLERS page): removes false DS4 entries that 0.95 could cause (early models on 4.93), only when you choose it
- Wakes up a Bluetooth DS4 that does nothing at the XMB, each time the XMB starts (with PS2 play set up)
- The XMB add-ons (DS4 wake-up, cards on the XMB, DS4 repair) check the exact XMB file: on Evilnat 4.93 PEX and 4.93 CEX they load, on other system software they do not (4.93 CEX limited tested). The DS4 wake-up makes this check by itself at every XMB start, so it does nothing after a firmware change even before Prism is started again (new in 0.99) [TESTED: pending]. Prism's face over the XMB can still load once after a firmware change; Prism turns it off at its next start unless you said yes to the warning on that firmware [TESTED: pending]
- "Write logs, copy to USB" for bug reports, with no console ID, serial number or account details
- Terms of use shown on first start

## Safety
- Flash is written only if you install the netemu patch
- Your keys are kept on the console only after an Install or Update of the netemu patch, and you can say no or delete them
- Everything Prism adds can be taken out from Settings
- Your games, copies and memory cards stay if you delete Prism. So does a kept copy of your keys, unless you remove it first (Settings, "PS2 netemu: Remove")

Tested on a small number of consoles. See the release notes for what has been tried where.
