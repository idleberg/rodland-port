# Identify the replayer

Ticket: [07 Identify replayer](../issues/07-identify-replayer.md). Method: compared the static findings in [replayer-and-music-data.md](replayer-and-music-data.md) against UADE's player list, libxmp's format list, the ExoticA (UnExoticA) rip archive, and the programmer's own account in an interview. I also checked `out/main.bin` for a credits string. "Confirmed" means read in a primary source (code, a format list, or the author's own words). "Inferred" means my reading, not stated anywhere.

Some sites returned 403 or a bot wall to the fetcher (Lemon Amiga, MobyGames, Hall of Light, ExoticA, EAB). Their facts below come from search-engine extracts of those pages and are marked "(via search extract)". They should be spot-checked in a browser.

## Answer

**No known format.** Rodland's music is Ronald Pieket Weeserik's own driver. It was written for this game only and has no name. The only "format" any archive gives it is **DeliTracker Custom** (`cust.Rodland`), a container that wraps the game's own 68k replayer and data in an Amiga hunk file. It is not a documented music format. libxmp has no player for it. UADE plays it only by running the ripped 68k code under emulation. Confidence: high.

### Who made the music

| Fact | Source | Status |
|---|---|---|
| The binary has `(C) 1991 THE SALES CURVE LTD` / `LICENSED FROM JALECO` near `PRESS FIRE BUTTON TO PLAY GAME`. It has no musician credit string. | `strings out/main.bin` | confirmed |
| Rodland credits: "Code: Ronald Pieket Weeserik", "ST Code: John Croudy", "Graphics: Ned Langman", "Music: Ronald Pieket Weeserik", developer The Sales Curve, © 1991 Storm | [Codetapper interview, softography](https://codetapper.com/amiga/interviews/ronald-pieket-weeserik/) | confirmed |
| Same credits, plus John Croudy as a second coder | [Lemon Amiga #912](https://www.lemonamiga.com/games/details.php?id=912) (via search extract), [MobyGames Amiga credits](https://www.mobygames.com/game/12239/rod-land/credits/amiga/) (via search extract) | confirmed (secondary) |
| He didn't compose the tunes. Jaleco supplied the score. The arcade composer is Tsukasa Tawada. | interview: "They gave us the original graphics files, and the music score." … "Ned converted the graphics, and I converted the music." / "I did not compose music for The Ninja Warriors and Rodland, but I provided some of the instrument sounds" | confirmed |

The candidates in the ticket (Whittaker, Follin, Tel/Maniacs of Noise, Richard Joseph) don't apply. There was no outside musician: "There was never a sound guy. … I did all the sound effects myself." (interview).

### What the author says about the driver

From the [Codetapper interview](https://codetapper.com/amiga/interviews/ronald-pieket-weeserik/), all confirmed as quotes:

- On Ninja Warriors (the game before Rodland): "I recreated the wave data for missing instrument sounds with a simple FM synthesizer that I wrote for the Amiga. The same one, by the way, that I used for Saint Dragon, Rodland, and Qbic." … "I converted the sheet music to numbers, by hand." … "The music driver uses dynamic voice allocation to give the illusion (perhaps not entirely successfully) of more than 4 channels."
- Q: "Is the music player on St Dragon, Rodland and QBic identical?" A: "No, the music code and the data format were thoroughly revised between those titles."

So even his own games before and after Rodland don't share its data format. There's no "Pieket Weeserik format" family that a player could target.

### How the quotes fit the data layout

| Static finding (ticket 06) | Author's account | Fit |
|---|---|---|
| `ChannelAlloc` (`$E866`): music and SFX share four channels by priority; a voice that loses its channel goes quiet until its next note | "dynamic voice allocation to give the illusion … of more than 4 channels" (said of Ninja Warriors; the driver was revised for Rodland, so this is inferred to carry over) | matches |
| Track streams of `note,duration` / `command,param` byte pairs; no patterns, no order list | "converted the sheet music to numbers, by hand" | matches (inferred: hand-entered note lists, not a tracker export) |
| Instruments are one waveform resampled once per octave, attack + short loop tail | instrument waves made with his own Amiga FM synth | consistent (inferred: synth-rendered waves are easy to render once per octave) |
| No header or ID string; song table is absolute pointers in the main image | driver written into the game | matches |

### Archives and players

| Source | What it has for Rodland / this composer | Status |
|---|---|---|
| [UADE `eagleplayer.conf`](https://gitlab.com/uade-music-player/uade/-/raw/master/eagleplayer.conf) | About 180 player entries. None for Sales Curve, Storm, Pieket or Weeserik. The only matching entry is the generic `custom prefixes=cus,cust,custom`. | confirmed |
| [libxmp `docs/formats.txt`](https://raw.githubusercontent.com/libxmp/libxmp/master/docs/formats.txt) | Trackers and packers plus a few game formats. Nothing for Rodland and no DeliTracker Custom support (libxmp doesn't emulate 68k code). | confirmed |
| [ExoticA / UnExoticA: Rodland](https://www.exotica.org.uk/wiki/Rodland) | Composer Ronald Pieket Weeserik, team Storm, publisher The Sales Curve, **Music Format: Custom**, 1991. Archive `Game/Pieket_Weeserik_Ronald/Rodland.lha` holds a single `cust.Rodland`, 64,248 bytes. "Re-added with correct composer name" on 6 Jan 2013. | confirmed (via search extract) |
| [Lemon Amiga](https://www.lemonamiga.com/games/details.php?id=912) | Nine subsongs, `cust.Rodland-1` … `-9`, linked to ExoticA | via search extract |
| [EAB thread "Rodland music"](https://eab.abime.net/showthread.php?t=36377) | The rip plays with the custom DeliPlayer and carries `$VER: DeliCustom: Rodland - (c) 1991` | via search extract only; unverified |
| [Zophar's Domain](https://www.zophar.net/music/amiga/rod-land) | MP3 recordings only (9 tracks, named after the arcade titles). No module. | confirmed |

What "Custom" means, confirmed by [Just Solve: Custom Amiga Module](http://justsolve.archiveteam.org/wiki/Custom_Amiga_Module) and the [uade man page](https://manned.org/uade/d50e21e8): a DeliTracker custom module is an Amiga hunk executable with the ripped replay code and the song data together, tagged `DTP_CustomPlayer` (`$80004455`). DeliTracker and EaglePlayer run it natively on the real hardware. UADE runs it under 68k + Paula emulation and loads it with `-P`, as a player. So ExoticA's label means "game replayer, ripped as is", not a format with a spec.

Cross-checks against our data (inferred):
- `$F45A`..`$1E807` (music task through the last music sample) is 62,382 bytes. `cust.Rodland` is 64,248 bytes, which leaves about 1.8 KB for the hunk header, DeliPlayer tags and glue. That fits a rip of exactly this block: replayer, tables, tracks and samples, without the SFX.
- Nine subsongs = songs 1..9 in `SongTable` (song 0 is silence, `82 00`). The Zophar track names may help with open question 2 (which song is which), but I haven't mapped them.

### Is there a player to reuse?

| Player | License / language | Plays Rodland from the game's data layout? |
|---|---|---|
| UADE | LGPL-2.1 according to the [GitLab project](https://gitlab.com/uade-music-player/uade) (`COPYING`); C host with an m68k/Paula emulator (from UAE) running the original Amiga players | Only by running the ripped 68k replayer. It has no decoder for the format. Same as running our own `main.bin` code under Musashi. |
| DeliTracker / EaglePlayer | Amiga-native; [EaglePlayer](https://sourceforge.net/projects/eagleplayer/) is free; `cust.*` runs on real Paula | Same as UADE: the ripped code runs itself. |
| libxmp | MIT; C | No. |

No open-source player decodes this format. Anything that plays `cust.Rodland` is running Pieket Weeserik's own 68k code, which is what the port is reimplementing anyway.

## Consequences

- **Ticket 08 (audio approach):** nothing to adopt. A third-party player wouldn't replace a 1:1 C port of `MusicTick`/`ChannelAlloc`. The format spec in `replayer-and-music-data.md` is the only documentation that exists.
- **Testing:** `cust.Rodland` played in UADE gives an independent reference *recording* of songs 1..9 (music only, no SFX or channel stealing). It's useful as an ear check on the C port's Paula model. It isn't a parity oracle: RAM and register-write parity still come from Musashi on `main.bin` (ADR 0005).
- **Naming:** call it "Rodland's in-house driver" or "the Pieket Weeserik driver" in notes. Don't call it by any format name.

## Open

1. Download `Rodland.lha` from ExoticA in a browser to confirm the size and `$VER`, and check that its data bytes equal `main.bin` `$F518`..`$1E807` (it would also show whether the rip patched anything).
2. Map the nine Zophar/ExoticA track names onto `SongTable` indices 1..9 (feeds ticket 06 open question 2).
