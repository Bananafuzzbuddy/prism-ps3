# Compatibility: what has been tried

Results from our own two test consoles, then results reported by testers. A game that is not listed has not been reported: that says nothing
against it. "Worked" means it started and played in our test, not that it was played to the end.

**Tried something yourself?** [Report a test](../../issues/new?template=test-report.yml), working or not.

## PS2 games with the PS2 netemu patch

Console: a CECH-20xx slim on Evilnat 4.93 PEX.

| Game | Prism version | Source | Result |
|---|---|---|---|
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
