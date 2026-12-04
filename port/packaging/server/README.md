# reG2 dedicated server

A dedicated server runs a reG2 network game, with no window, no sound and nobody playing on it. Players join it from
the game.

## What you need

- The GTA2 data files. **reG2 does not include or distribute the game**: use your own copy, or GTA2's free 2004
  release, kept on the Internet Archive ([gta2_rockstar-classics](https://archive.org/details/gta2_rockstar-classics),
  `GTA2INSTALLER.exe`).
- One open UDP port, 27920.
- Players on the same reG2 release as the server.

## Linux

The package (`reG2-server-linux-x86_64.tar.gz`, for x86_64 with glibc 2.29 or later) holds `reg2-server`, the start
script with the settings at its top, and `bin/`, the program.

**The data files.** If you already have them, copy the files at the top of your GTA2 `data` folder into a `data`
folder next to `reg2-server`, or set `DATA` to the folder that holds them (Settings). Otherwise, here is an example that takes them out of the free release: install unshield
(`sudo apt install unshield`, `sudo dnf install unshield` or `sudo pacman -S unshield`), then in the server's folder:

```bash
# Download the free release's installer (346 MB)
curl -fLO https://archive.org/download/gta2_rockstar-classics/GTA2INSTALLER.exe
# Check it: this must print 0cd380498dfbe62448d56aaddd3e36593cfda324aa8a3972b06a02d015b083a0
sha256sum GTA2INSTALLER.exe
# A temporary folder
mkdir gta2-tmp
# The installer's first cabinet, at this place in this exact file
dd if=GTA2INSTALLER.exe of=gta2-tmp/data1.cab iflag=skip_bytes,count_bytes skip=394410 count=582812
# The cabinets' index
dd if=GTA2INSTALLER.exe of=gta2-tmp/data1.hdr iflag=skip_bytes,count_bytes skip=977262 count=71292
# The cabinet that holds the game's files
dd if=GTA2INSTALLER.exe of=gta2-tmp/data2.cab iflag=skip_bytes,count_bytes skip=1048598 count=359762427
# Extract the game's files
unshield -g "App Executables" -d gta2-tmp x gta2-tmp/data1.cab
# Copy the files at the top of its data folder into data/
mkdir -p data
find gta2-tmp/App_Executables/data -maxdepth 1 -type f -exec cp {} data/ \;
# Delete the temporary folder and the installer
rm -r gta2-tmp GTA2INSTALLER.exe
```

**Start it:** `./reg2-server`. Ctrl-C stops it.

**The firewall**, if the machine has one: `sudo ufw allow 27920/udp`.

**Updating:** replace `bin/reg2` with the new package's. Your `data/` and the settings in `reg2-server` stay.

## Windows

The package (`reG2-server-windows-x64.zip`, for Windows 10 or later) holds `reg2-server.bat`, the start script with
the settings at its top, and `reg2-server.exe`, the program.

**The data files.** Install the game (the free release's installer, or the reG2 game's own setup), then copy the files
at the top of its `data` folder, not its subfolders, into a `data` folder next to `reg2-server.bat`. Or set `DATA` to the folder that
holds them (Settings): reG2's setup puts them in `%APPDATA%\reG2\data`, so `set DATA=%APPDATA%\reG2`.

**Start it:** double-click `reg2-server.bat`. Ctrl-C or closing its window stops it.

**The firewall:** allow the server when Windows asks, on public networks too.

**Updating:** replace `reg2-server.exe` with the new package's. Your `data` folder and the settings in
`reg2-server.bat` stay.

## Open the port

Players reach the server on UDP 27920: open it in the machine's firewall (above), in the provider's firewall for a
VPS, and for a server at home forward it in the router to the server's machine. Players open no port, unlike the
original game's network play: only the server needs one.

## How players join

In the game: **Multiplayer**, the server's address and a name, then **Join game**. On a LAN, use the server's LAN
address; over the internet, its public address.

## Settings

At the top of the start script:

| Setting | |
|---|---|
| `DATA` | the folder that holds the game's `data` folder. Empty: the start script's folder |
| `PORT` | the UDP port, 27920 |
| `MAPS` | empty: every map in `data/`, in turn. Or some, by their `.mmp` file names: `res-6p,mp1-6p` |
| `PLAYERS` | player slots, 1 to 10. The game's maps are made for 6 |
| `BOTS` | bots to play against; a person who joins takes a bot's place. The bots wait for a person to start a round |
| `OPTIONS` | any other options, below |

| Option | |
|---|---|
| `--gametype 1-3` | 1 frags (the default), 2 points, 3 tag |
| `--fraglimit N` | frags to win a round, 10 (in a points game, money: 10000) |
| `--timelimit min` | a round's time limit in minutes |
| `--police` | police on |
| `--minplayers N` | people in for a round to start, 2 (1 with bots). It starts once they are all ready (F1) |
| `--warmup s` | or this many seconds after they are in, 60 (0: only once all are ready) |

Options after the start script's name win over the settings, for example `--maps res-6p --bots 3`. `--help` after it
lists every option.

## Troubleshooting

- **"the server runs reG2 X, you run Y"**: the player has another release. Server and players need the same one.
- **"your data/nyc.gci differs from the server's"**: the player's GTA2 data is not the server's.
- **Nobody can join**: the port is closed somewhere (firewall, provider, router), or the address is wrong.
- **"Server: no data/fstyle.sty in ..."**: the data files are missing from `data`. The message says where it looked.
- **"net: no map data/<name>.mmp"**: a name in `MAPS` is misspelled. The `.mmp` files in `data` are the names.
