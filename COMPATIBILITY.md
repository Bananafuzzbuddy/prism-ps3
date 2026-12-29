# Compatibility: what has been tried

Results from our own two test consoles, then results reported by testers. A game that is not listed has not been reported: that says nothing
against it. "Worked" means it started and played in our test, not that it was played to the end.

**Tried something yourself?** [Report a test](../../issues/new?template=test-report.yml), working or not.

**0.99 note:** every result in the tables below is from the Prism version named in its row, and stays true for that version. 0.98 was never published: its changes are in 0.99. The released build ran on the slim and on the E01 on 2026-12-29. Three earlier 0.99 builds ran on the slim: test 5 (2026-12-26), test 7 (2026-12-27 and 28) and test 8 (2026-12-28). The released build shows "0.99 (2026-12-29)" in Settings. It is the build called "0.99 test 9" with the version text changed and nothing else. Test 9 is test 8 plus the addresses for patch and cheat files; its netemu patch is test 8's, unchanged. The released build itself ran on the slim on 2026-12-29: the install, addresses typed for patch and cheat files, files fetched from them, and five PS2 starts (four from the hard disk, one from a USB drive). Among them were a start with a fetched patch, one with a fetched cheat, and one with a 32 MB card in both slots. The 0.98 builds of 2026-12-22, 12-23 and 12-24 ran on the slim from 2026-12-22 to 12-25. No PSP game has been started on a console with a 0.98 or 0.99 build, and no PS1, PS3 or network game with a 0.99 build. On our CECHE01, an earlier 0.99 build of 2026-12-28, without the address fetch for patches and cheats, was installed, and one PS2 game was started, played for about a minute and quit, by the tester's word. The released build was installed there on 2026-12-29: Settings showed its version, the row for game file addresses said that such files are for PS3 models without PS2 hardware, and one PS2 game (Crazy Taxi) started, ran and quit normally, by the tester's word. No 0.98 or 0.99 build has run on a HEN console. What was not looked at on those two stays [TESTED: pending].

## 0.99: three test builds and the released build ran on the slim, a short look on the E01; HEN is pending

The netemu patch and the app both changed in 0.99. Each of the three test builds carried its own version of the netemu patch; the released one is test 8's. Test 7's version had a fault: with "Less input delay" on, the PS button on a DualShock 3 on its cable stopped the game. Test 8 carries the repair, and test 7 was never published. A result from test 5 or test 7 is listed where test 8 did not repeat it.

| 0.99 item | Console (planned) | Result |
|---|---|---|
| Install, and the netemu Update (a flash write) | slim | Worked on all three builds. Test 5: Update from the keys stick. Test 7: Update from the keys kept on the console. Test 8: Update with the stick plugged in; afterwards the file in flash had the hash Prism's own install log gives |
| PS2 games started under the 0.99 builds | slim, E01 | Slim, test 8: Tiny Tees from the hard disk, Metal Gear Solid 3 disc 2 from the hard disk, and Tiny Tees from a USB drive for about 21 minutes, all at 1080p with "Less input delay" on. Test 7: PS2 games from the hard disk at 1080i, 1080p and 720p (Metal Gear Solid 3 disc 2 among them), and Call of Duty 3 from a USB drive behind a hub. Test 5: Metal Gear Solid 3 disc 2 and Tiny Tees, each from the hard disk and from a USB drive. The released build: Metal Gear Solid 3 disc 2, Area 51, Resident Evil: Outbreak and Tiny Tees from the hard disk, and Call of Duty 3 from a USB drive, all at 1080p. E01, the released build: Crazy Taxi from the hard disk started, ran and quit normally, by the tester's word |
| Keys kept on the console | slim | Test 5: an Update from the stick kept the keys. Test 7: the next Update ran from the kept keys, with no stick in. Test 8: with the stick plugged in, the stick was read. The Remove box was looked at on test 5, not used. Triangle's "no" and "delete after", and deleting the kept keys: tests on a PC only |
| 32 MB PS2 memory card | slim | Test 5: a 32 MB card was made and given to a game, the game was started from the hard disk and from a USB drive and saved to the card, saves were copied to a second 32 MB card and to an 8 MB card, and the XMB's Memory Card Utility showed the 8 MB card and no 32 MB card. In a test on the same day, before test 5 went on, a 32 MB card came back byte for byte after a quick restart and after a full power off and on. Test 7 and test 8: twelve more starts with a 32 MB card in slot 1 (ten and two), each read without an error by the emulator's log. The empty slot after a disk error: tests on a PC only |
| "Card, slot 2" on a game's page | slim, E01 | Slim, test 7: an 8 MB card in slot 2 beside a 32 MB card in slot 1, in ten starts, by the emulator's log. Test 8: slot 2 set to slot 1's card gave "Slot 2 is empty: (card) is slot 1's card" and an empty slot 2, by both logs. The released build: Tiny Tees was started with a 32 MB card in slot 1 and another in slot 2, and both were read without an error by the emulator's log. "No card" in slot 2: the row was set and reported as right by the tester on test 8, but no game was started with it. E01: [TESTED: pending] |
| PS2 picture size | slim | Test 5: 1080i and 1080p sent, read from the emulator's log, with Metal Gear Solid 3 disc 2 from the hard disk. Test 7: the PS button menu at its right size at 1080i and 1080p in four looks, one with a Bluetooth DS4; starts at 1080i, 1080p and 720p. Test 8: three starts at 1080p. Native: not looked at. How fast heavy games run at 1080: not measured |
| Less input delay | slim | An emulator test build of 2026-12-27, Area 51 from the hard disk, timed by the emulator itself over 84 seconds of play: about 10.6 ms less delay. Test 7: in step with the picture at 1080i, 1080p and 720p by the emulator's log, and Off took it away. Test 8: two starts with a DualShock 3 on its cable and the PS button menu opened (the pad by the tester's word: the logs do not name it), and one start of about 21 minutes from a USB drive, all clean. A PAL (50 Hz) game: not tried |
| Your own patch and cheat files | slim | Test 5: a `.cht` file with one widescreen line was chosen for Metal Gear Solid 3 disc 2 and switched on; in effect by the emulator's log, widescreen by the tester's word; with everything off again, Prism's log said nothing was picked. The released build: a `.pnach` widescreen patch for Resident Evil: Outbreak and a `.cht` widescreen cheat for Area 51, both fetched by Prism from typed addresses, were switched on, and each was applied in a start by Prism's and the emulator's logs; the patch gave a widescreen picture by the tester's word. A fetched patch for Metal Gear Solid 3 disc 2 holds lines Prism cannot run: its entry reads "Cannot run here" and cannot be switched on. |
| PS2 game configs | slim | Test 5, Metal Gear Solid 3 disc 2 from a USB drive: with the row off, the gun fired on every slow release of Square; with it on, it did not. A hard-disk start used the config already beside the game, by Prism's log. A network game: not started |
| Config, patch and cheat files from your own addresses | slim | Patch and cheat files, the released build: an address was typed for each. "Fetch for all my games" asked for eight patch files: three were saved, two were the same as on the console and three were not on the site, by Prism's log. Cheat files for five games were saved. The cheat address had been mistyped, and Prism found no file for any game until it was corrected (from a PC). With an entry of a fetched patch switched on, fetching that file again was refused. Config files: test 5: an address was typed and the fetch failed, because that site's certificate was not accepted. Test 8: an address was typed and stored, and "Fetch for all my games" was reported as working by the tester; Prism's log holds no line of a fetch, so a fetched config is not confirmed on a console |
| PS2 online servers: search | slim | Test 5: all four servers answered (PSRewired, NetworkMemories, SaveMGO, PS2Online) |
| The four icons at the top of the home screen; the NETWORK and CONTROLLERS pages | slim, E01 | Slim: used in all three sittings. E01: [TESTED: pending] |
| PS2 USB 2.0 speed and where the drive is plugged in | slim | Test 7, Call of Duty 3, the drive behind a hub: the old speed in two starts, slow and choppy. Test 8, Tiny Tees (a very small game), the drive in one of the slim's own ports: USB 2.0 speed, about 25 MB/s by the emulator's log. The released build: Call of Duty 3 from a drive in one of the slim's own ports ran at USB 2.0 speed, 27 MB/s by the emulator's log with no read error, and smoothly by the tester's word. |
| Network games on Wi-Fi | slim | Test 7: refused with "Network games need a cable for now: the PS3 is on Wi-Fi". No network game was started on a 0.99 build: the slim was on Wi-Fi |
| A choice on a game's page shows at once | slim | Test 8: reported as right by the tester for "Card, slot 1", "Server" and "Patches and cheats". The fault was found on the slim with test 5 |
| Help: "OPL for Prism" and the new page "Bluetooth pads in PS2 games" | PC, slim | Seen on pictures drawn on a PC by Prism's own code. Slim, test 8: reported as right by the tester |
| Copy PS1, PSP and PS3 images from an exFAT card or drive | slim, E01 | Tests on a PC only. Not confirmed on a console |
| A USB microphone without a speaker as the game's headset | slim | Tests on a PC only: we have no such microphone |
| Wireless DS4 under a 0.99 build | slim | Test 7: a Bluetooth DS4 opened the PS button menu at 1080p |

## 0.98 builds on the slim (0.98 was never published; these changes are in 0.99)

"The build of 12-22", "of 12-23" and "of 12-24" below are the three 0.98 builds, on the slim. The build of 12-24 shows "0.98 (2026-12-24)" in Settings and ran on 2026-12-25: a short check (the Memory Cards page, one save copied from card to card, and Call of Duty 3 cancelled twice and then started) and, later that day, four more games started: SOCOM U.S. Navy SEALs, Metal Gear Solid (PS1), Borderlands (PS3) and Metal Gear Solid 3 disc 2. A row that names no build is from the build of 12-23.

| Item | Console (planned) | Result |
|---|---|---|
| PS2 games under the 0.98 builds (SOCOM II, Call of Duty 3, SOCOM U.S. Navy SEALs, Metal Gear Solid 3 disc 2, Tiny Tees) | slim, E01 | Slim: SOCOM II (hard drive) started; Call of Duty 3 (USB drive) started and played, and started again on the build of 12-24 (not played there); Metal Gear Solid 3 disc 2 (the disc in the drive, from its hard-drive copy) started, and on the build of 12-24 it started and was played from a USB drive and from that hard-drive copy; SOCOM U.S. Navy SEALs (USB drive) started and was played for about a minute and a half on the build of 12-24. Tiny Tees not run. E01: [TESTED: pending] |
| PS1 and PS3 games started | slim | Slim, the build of 12-24: Metal Gear Solid (PS1, a .bin and .cue on a USB drive) and Borderlands (PS3, a game folder on a USB drive) each started once; how far they were played was not recorded. No PSP game was started: there was none on the slim |
| Settings on one screen | slim, E01 | Slim: worked on the build of 12-22 at one screen resolution (every row on screen), before the network and controller rows moved to their own pages; 720p against 1080p not compared. E01: [TESTED: pending] |
| Circle cancels a PS2 or PS1 start that Prism makes itself | slim, E01 | Slim, the build of 12-24, Call of Duty 3 from a USB drive: Circle pressed while the game was being mounted cancelled the start, twice, and the list came back; a third start with no Circle ran after the 2.5 second wait, and the play count went up once, for that start. A cancel in the 2.5 seconds after the mount was not seen on that build (the build of 12-23 cancelled there once). Metal Gear Solid (PS1) from a USB drive started after the same 2.5 second wait. Cancelling a PS1 start is not confirmed on a console: in two tries on the slim Circle was pressed after choosing the game and the game did not start, but Prism's log of starts has no entry for either try, and the screen was reported to say that the disc drive changed. Why is not known yet. Borderlands (PS3) from a USB drive: the screen offered no cancel, Circle pressed while the game was being mounted did nothing, and the game started. PSP starts, and PS2 or PS1 starts that Prism hands straight to the XMB, are not offered a cancel either: that is from reading the code and from tests on a PC, none was run on a console. The 0.99 test sittings had no cancel step. E01: [TESTED: pending] |
| Damaged PS2 memory card files are refused | PC, slim | The refusals were tried on a PC only, with card files damaged on purpose (list, export and copy), not on a console. Slim, the build of 12-24: the Memory Cards page listed the slim's own PS2 cards and one save copied from card to card, as Prism showed it; not looked at inside a game |
| Disc copy found by title ID (a disc is not copied twice) | slim | Worked: with Metal Gear Solid 3 disc 2 in the drive the copy named MGS3D2.ISO started, and no second copy was made |
| Server row on Auto adds the named network setting | slim | By Prism's own log only: Auto added the NetworkMemories setting for Call of Duty 3 on the build of 12-22 and found it in place on the builds of 12-23 and 12-24. Not looked at inside a game |
| Network-games addresses set on the console (Save and Test) | slim | Worked on the build of 12-22, where the row was under Settings: the sheet, Save, Test (two games listed); the PS3's own address and one ending in .255 were refused. Not run on a 0.99 build |
| DS4 wake-up checks the firmware by itself | E01 | [TESTED: pending] |
| PS3HEN hides "PS2 netemu: Install" and blocks PS2 disc images | HEN model | [TESTED: pending]. Two faults on HEN are known from reading the code: see Known issues in the 0.99 release notes |


## PS2 games with the PS2 netemu patch

Console: a CECH-20xx slim on Evilnat 4.93 PEX.

| Game | Prism version | Source | Result |
|---|---|---|---|
| Call of Duty 3 | 0.99 | USB drive in one of the slim's own ports, USB 2.0 speed on | Worked. About 3 minutes at 1080p, smooth by the tester's word; 27 MB/s by the emulator's log |
| Resident Evil: Outbreak | 0.99 | Internal hard drive | Worked. 1080p, with a fetched widescreen patch on |
| Area 51 | 0.99 | Internal hard drive | Worked. 1080p, with a fetched widescreen cheat on |
| Tiny Tees | 0.99 | Internal hard drive | Worked. 1080p, a 32 MB card in both slots |
| Metal Gear Solid 3: Subsistence, disc 2 | 0.99 | Internal hard drive | Worked. 1080p, one widescreen cheat line on |
| Tiny Tees | 0.99 test 8 | USB drive in one of the slim's own ports, USB 2.0 speed on | Worked. About 21 minutes at 1080p with "Less input delay" on and a 32 MB card in slot 1; about 25 MB/s by the emulator's log |
| Tiny Tees | 0.99 test 8 | Internal hard drive | Worked. 1080p, DualShock 3 on its cable, PS button menu |
| Metal Gear Solid 3: Subsistence, disc 2 | 0.99 test 8 | Internal hard drive | Worked. 1080p, DualShock 3 on its cable, PS button menu open for about 43 seconds |
| Metal Gear Solid 3: Subsistence, disc 2 | 0.99 test 7 | Internal hard drive | Worked at 1080i and 1080p, PS button menu at its right size, also with a Bluetooth DS4. Problem on this test build only: the PS button on a DualShock 3 on its cable stopped the game (repaired in test 8) |
| Call of Duty 3 | 0.99 test 7 | USB drive behind a hub, USB 2.0 speed on | Worked with problems: behind the hub the drive stayed at the old speed, slow and choppy |
| Metal Gear Solid 3: Subsistence, disc 2 | 0.99 test 5 | USB drive | Worked. With "PS2 game configs" on, the gun is not fired by a slow release of Square |
| Metal Gear Solid 3: Subsistence, disc 2 | 0.99 test 5 | Internal hard drive | Worked at 1080i and 1080p. One widescreen cheat line switched on: widescreen by the tester's word |
| Tiny Tees | 0.99 test 5 | Internal hard drive, and a USB drive | Worked, with a 32 MB card in slot 1 |
| Area 51 (USA) | Emulator test build, 2026-12-27 | Internal hard drive | Worked: 84 seconds of play for the input delay measurement |
| Tiny Tees | 0.97 test build | Network (ps3netsrv on a PC, Ethernet) | Worked |
| SOCOM II | 0.97 test build | Internal hard drive | Worked. Online through PSRewired, set by the game page's Server row |
| Call of Duty 3 | 0.97 test build | USB drive, USB 2.0 speed on | Worked. About 27 MB/s, no stutter |
| SOCOM U.S. Navy SEALs | 0.97 test build | USB drive, USB 2.0 speed on | Worked. USB headset on a hub, voice chat worked |
| Metal Gear Solid 3: Subsistence, disc 2 | 0.97 test build | Disc copy, then started from the hard drive | Worked |
| SOCOM II | 0.96 test build | Internal hard drive | Worked. Online over LAN |
| SOCOM II | 0.96 test 3 | Internal hard drive | Worked. Online over Wi-Fi (three runs with this netemu patch; earlier test builds could stop with DNAS error -611) |
| SOCOM II | Test build before 0.95 | Internal hard drive | Worked. USB headset: game sound, chat and microphone |
| Metal Gear Solid 3: Subsistence, disc 2 | 0.96 test build | USB drive | Worked. Online over LAN, DS4 by cable, PS button |
| Call of Duty 3 | 0.96 test build of the netemu patch | USB drive | Worked. Online over Wi-Fi (one run) |
| Call of Duty 3 | 0.96 test 3 | USB drive | Worked with a DS3: buttons, PS button menu and Quit |
| Resident Evil: Outbreak (USA) | 0.96 test build | USB drive, in two parts (over 4 GB) | Worked |
| Half-Life (USA) | Test build before 0.95 | USB drive | Worked. USB headset, keyboard and mouse on a hub |

## PS2 games through Prism's OPL

Console: a CECHE01 on Evilnat 4.93.

| Game | Prism version | Source | Result |
|---|---|---|---|
| WWE (a PS2 WWE game) | 0.95.1 | Card slot | Worked with problems. Four Bluetooth controllers worked; one more connecting during play upset them all |
| Grand Theft Auto: San Andreas | Test build, November 2026 | Card slot | Worked, with a save loaded again. Froze at the start with OPL's own 480p setting |
| Crazy Taxi (USA) | Test build, December 2026 | CompactFlash card | Worked (with OPL's in-game reset off, Prism's default) |
| Bully | Test builds, December 2026 | Card slot | Worked. With the PAD emulator on, it sometimes froze in the intro |
| SOCOM: U.S. Navy SEALs | Test builds, December 2026 | SD card | Worked with problems. USB headset voice commands worked; title screen and cutscenes lagged |

On this console a PS2 game start sometimes stays on a black screen: see [issue 7](../../issues/7).

## Features

| Feature | Console | Prism version | Result |
|---|---|---|---|
| A USB headset on a hub, with its microphone on, no longer slows the game (Tiny Tees from the network; SOCOM U.S. Navy SEALs from USB) | CECH-20xx slim | 0.97 test build | Worked |
| Copy a PS2 disc to a FAT32 USB drive (3.0 GB) | CECH-20xx slim | 0.96 test build | Worked |
| Copy a PS2 game over 4 GB from the hard drive to a FAT32 USB drive, and back | CECH-20xx slim | 0.96 test build | Worked |
| Update the PS2 netemu patch from an older Prism | CECH-20xx slim | 0.96 test 3 | Worked |
| Bluetooth DS4 at the XMB after a restart | CECHE01 | 0.96 test 3 | Worked |
| A new PS2 memory card shows at the XMB without a restart | CECHE01 | 0.96 test 3 | Worked |
| "Repair a DS4 at the XMB" | CECHE01 | 0.95.1 | Worked |

## Reported by testers

We did not run these ourselves. Thanks to the testers in [THANKS.md](THANKS.md).

| Game or feature | Console | Prism version | Source | Result |
|---|---|---|---|---|
| PS2 games (titles not recorded) | CECHA01, 4.93 CEX | 0.85 or just before | SD card | Worked |
| PS2 games (titles not recorded) | CECHC01 | 0.85 or before | SD card | Worked |
| PS2 games started from Prism | CECHA01 | 0.85 or just after | Not recorded | Worked with problems: no memory card assigned, no network over Wi-Fi. Prism's PS2 start changed in 0.86; not confirmed by the tester since |
| OPL for Prism | CECHA01, 4.93 CEX | 0.86.1 | SD card | Worked. Game videos hung with OPL's GSM setting on |
| Guitar Hero, with a guitar controller | CECHA01, 4.93 CEX | Test build, December 2026 | Card slot, OPL | Worked |
| Bluetooth DS4 in OPL | CECHA01, 4.93 CEX | Test build, December 2026 | Card slot, OPL | Worked with problems: connected on the second try |
| Bluetooth DualSense in OPL | CECHA01, 4.93 CEX | Test build, December 2026 | Card slot, OPL | Worked |
| Two DS4s and a DualSense at once in OPL | CECHA01, 4.93 CEX | Test build, December 2026 | Card slot, OPL | Froze or crashed |
