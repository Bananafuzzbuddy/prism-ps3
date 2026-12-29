# Network games: play PS2 games from your PC or NAS (ps3netsrv)

Since Prism 0.97, **experimental**: tested on one PS3 slim (CECH-20xx) with Tiny Tees and SOCOM II, which also played online. Those
tests were made with 0.97. No network game has been started with a 0.99 build.

Prism can play PS2 games that sit on a PC or NAS on your home network. The game **streams** the whole time it runs: nothing is copied to
the PS3's hard drive.

## What you need
- A PS3 without PS2 hardware that plays PS2 games through Prism's netemu (Settings, PS2 netemu: installed). On the backwards-compatible
  models, Prism says that network games play under netemu only.
- **An Ethernet cable** from the PS3 to your router or switch. Network games do not work over Wi-Fi yet.
- A PC or NAS on the same home network, running **ps3netsrv**.
- Your PS2 games as `.iso` (or `.bin`) files.
- **One free address** on your network for the streaming module (step 4).

## 1. Put the games in place
Make one folder, for example `D:\PS3NET`, with a sub-folder **`PS2ISO`**, and put your PS2 games in it:
```
D:\PS3NET\
  PS2ISO\
    My Game.iso
```
`DVD` and `CD` sub-folders are read too. Hidden files, empty files and other file types are not listed.

## 2. Run ps3netsrv
- **Windows:** download ps3netsrv from its author, aldostools: https://github.com/aldostools/ps3netsrv/releases. Unzip it and run
  `ps3netsrv.exe D:\PS3NET 38008 192.168.1.*`
  - `38008` is the port (the standard one; Prism uses it when you give no port).
  - `192.168.1.*` is a whitelist: only devices on your home network may connect. Use your own network's first three numbers.
- **NAS:** install your NAS's ps3netsrv package and point it at a folder with the same layout.
- Leave it running while you play: the game reads from it the whole time. Keep the PC awake (no sleep).

## 3. Let it through the firewall (Windows)
The first time ps3netsrv starts, Windows asks whether to allow it. Choose **Allow** on **Private networks** (your home network should be
set to Private). Missed it? Windows Security > Firewall & network protection > Allow an app through firewall > ps3netsrv.
Only TCP port 38008 is needed.

## 4. Pick a free address for the streaming module
While a network game runs, the streaming module needs its own address on your network.
- It must **not** be the PS3's own address. Prism refuses that: the game uses the PS3's address for online play, and sharing it breaks
  online games (DNAS error -612).
- It must not be the PC's or NAS's address, and it must be on the same network (same first three numbers).
- Choose one outside your router's DHCP range, for example `192.168.1.242` if DHCP hands out `.2`-`.200`. Or reserve one in the router.

## 5. Tell Prism where the server is
**On the console (new in 0.99):** open Prism's **NETWORK** page (press Up on the home screen, then choose the first icon), go to the
**Network games** row and press **Triangle**. The sheet "Network games addresses" opens: set **Server** (the PC or NAS running ps3netsrv),
**Port** (38008 unless you changed it) and **Streaming address** (the free address from step 4), then choose **Save**. Save refuses an
address that is not a valid one, a streaming address that is the same as the server's, the PS3's own address, and addresses ending in
.0 or .255. **Test the server** says how many PS2 games it found, or what is wrong. If there was a `netgames.txt`, the old one is kept as `netgames.txt.bak`.

**Or with a file, as before:** create a text file **`netgames.txt`** in `/dev_hdd0/game/PRSM00001/USRDIR/` (by FTP, for example) with exactly these two lines:
```
server=192.168.1.50:38008
nsip=192.168.1.242
```
- `server=` is the PC or NAS running ps3netsrv. `:38008` may be left out.
- `nsip=` is the free address from step 4.
- Lines starting with `#` are comments. Any other line, or a value longer than 39 characters, makes Prism refuse the file.

Then look at Prism's **NETWORK** page. The **Network games** row shows your server, for example
`Network games: 192.168.1.50:38008 (X: test)`. Press **X**: Prism connects and says how many PS2 games it found, or what is wrong.
("not set up" = no netgames.txt; "netgames.txt cannot be used" = a bad line.)

## 6. Play
Your server's games show in the PS2 list with the place **NET**, with covers and titles like any other game. Start one as usual. Online
games work when the game's own online setup works from your console.

## Good to know
- One network game at a time per PS3.
- Older ps3netsrv builds (the Windows 20161016 build many guides link) can quit in some error cases. Prism avoids those cases, but a
  current ps3netsrv is the safer choice.

## If something goes wrong
| You see | Likely cause |
|---|---|
| "the server did not answer (is ps3netsrv running, and allowed through the PC's firewall?)" | ps3netsrv not running, the firewall blocks it, a wrong `server=` address or port, or the whitelist leaves out the PS3 |
| "Network games need a cable for now: the PS3 is on Wi-Fi" | the PS3 is on Wi-Fi. Plug in an Ethernet cable |
| "must not be the PS3's own" | `nsip=` is the PS3's own address: pick a free one (step 4) |
| "must be on the PS3's own network" | `server=` or `nsip=` is on another network (different first three numbers) |
| DNAS error -612 in an online game | the `nsip=` address is in use by another device: pick another free one |
| The game stops reading mid-play | the PC slept, ps3netsrv was closed, or the file was moved or renamed |
