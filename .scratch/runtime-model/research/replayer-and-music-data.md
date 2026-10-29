# Replayer and music data

Ticket: `issues/06-replayer-and-music-data.md`. Method: Ghidra 12.2 headless on a private copy of the project; listing dump plus forced disassembly of `$10E00`..`$11600`; byte dumps of `out/main.bin`. "Confirmed" means read in the code. "Inferred" means a reading of the code or data that hasn't been run.

## Answer

### Where the audio code is

All audio code, music data and samples are in the main image. The game doesn't load any audio from a pack.

| Part | Range | Status |
|---|---|---|
| Sound effects: `PlaySfx` + 14 SFX coroutines with their own small waveforms | `$DC00`..`$E80B` | confirmed |
| Channel allocator (shared by music and SFX) | `$E80C`..`$E8D1` | confirmed |
| Music task (the routine named `TaskChecksum` so far) | `$F45A`..`$F517` | confirmed |
| Song table, 10 songs × 4 track pointers | `$F518`..`$F5B7` | confirmed |
| Voice init | `$F5B8`..`$F677` | confirmed |
| Track (sequence) data | `$F678`..`$10E55` | confirmed (all song pointers land here; it ends with `81 00 82 00` right before the code) |
| Replayer tick | `$10E56`..`$11023` | confirmed |
| Period table, 16 steps per semitone | `$11024`.. | confirmed |
| Command jump table, 64 longs | `$11424`..`$11523` | confirmed |
| Command handlers | `$11524`..`$115E7` | confirmed |
| Instrument table (4 pointers) + zone records | `$115E8`..`$11707` | confirmed |
| Music samples (multisampled waveforms, one sample per octave) | `$11708`..`$1E807` | confirmed by pointer arithmetic; contents not listened to |
| SFX noise sample, `$EAC` words | `$2360C` | confirmed non-zero in the file and outside the Vars clear (`$4B26` clears `$1CC2` words, up to `$22E0C`) |

Writes to Paula:
- `DMACON`: `$E856` and `$E8B0` (channel off), `$11016` (music DMA on), and each SFX coroutine (`move.w 8(a1),$96(a3)`, DMA on). `HardwareInit` turns all DMA off at boot. `$BB5A` (`$8080`) is copper DMA, not audio.
- `AUDxLC/LEN/PER/VOL`: replayer `$10F12`..`$11012`, allocator `$E8AA`/`$E8B6`, SFX coroutines through `a4` = AUDx base, and the pause key `$BE16` (all four `AUDxVOL` = 0).
- `INTENA`: `$E844` disables the four audio interrupts in `AudioInit`. `INTREQ`: `$E8BC` clears a channel's pending audio request when it is allocated.
- No `ADKCON` audio modulation. The only `ADKCON` write is the loader's at `$EFFC`.

### How it is driven

By the VBL. There is no audio interrupt and no CIA timer.
- `MainInit` spawns the music task (`$F45A`) at `$4454` with `SpawnTaskVbl`, priority 0. After a one-shot code checksum into `$149E(a6)` (the anti-tamper sum is real, but it's only the prelude), it loops forever: song change/fade logic, `Yield`, `MusicTick` (`$10E56`). That is one call per VBL pass. Confirmed.
- `MusicTick` uses a tempo accumulator: `acc -= MusicTempo`; while `acc < 0`: run one step on all four voices, `acc += 12`. The default tempo is 12 (`$F5C2`), which gives one step per frame. Command `$92` changes the tempo, so tempo T runs T/12 steps per frame. Every step does both sequencing and the per-step update (vibrato, release, period/volume writes). Confirmed.
- SFX are separate VBL tasks. `PlaySfx` spawns each effect as a coroutine (`SpawnTaskVbl`, priority `$7F`, block size `$122`). It pokes its channel registers and calls `SfxWaitFrame` (`$DCB2` = `Yield` + check that it still owns the channel) once per frame. Confirmed.
- Pause (key P) only zeroes `AUDxVOL` from inside `VblKeyCommands`. Key M (`$37`) toggles `MusicOff` (`$BE10`).

### Entry points

| Entry | Address | Contract |
|---|---|---|
| `AudioInit` | `$E80C` | called from `MainInit` (`$43E6`); builds the 4 channel records, audio interrupts off |
| `PlaySfx` | `$DC38` | `d1` = SFX id 0..13. Does nothing in demo mode (`$351A(a6)`). Priority `$64`. Side from the caller's `$122(a5)`: ≥ `$7F` prefers right, otherwise left (inferred: the object's x position) |
| `ChannelAlloc` | `$E866` | `d0` priority, `d1` owner id, `d2` side (0 = left pair ch0/ch3 only, 1 = right pair ch1/ch2 only, 2 = left then right, 3 = right then left). Returns `a1` = channel record or 0 (Z set on failure) |
| `ChannelStop` | `$E84C` | `a1` = channel record: volume 0, DMA off, priority and owner cleared |
| Song request | write `SongRequest` (`$397C(a6)`) | the music task picks it up. Setters: `$44EA`/`$451A`/`$4604`/`$4B3E` (0), `$44F4` (4), `$4674` (7), `$478A` (8), `$49E2` (9), `$9A08` (3), `$493A`/`$9A36` (from `SongLevel`). `SongLevel` = `[1,2,4,1][level/10]` (`$49A2`) |
| `MusicSetSong` | `$F4E4` | `d0` = song; no-op if it's already current; loads 4 track pointers from `SongTable + 16*d0` and inits the voices with interrupts off |
| `MusicTick` | `$10E56` | one VBL's worth of steps |

The music task fades on a song change: `MusicVolume` (0..100) drops by 2 per frame, then the new song starts at 100. When `MusicOff` is set and the current song is 1, 2, 3, 4 or 8 (the in-game songs, inferred), the music is silenced.

### Song data layout

Ten songs × 4 tracks, one byte stream per voice (`SongTable` `$F518`, 16 bytes per song). Song 0 = all four tracks point at `$F74E` = `82 00` (silence). There's no header, no pattern table and no order list.

The track byte stream:
- `nn dd` with `nn < $80`: a note. `nn` becomes the high byte of the pitch word (1/256-semitone units); `dd` = duration in steps. Note 0 = rest (releases the channel, plays nothing).
- `cc pp` with `cc ≥ $80`: a command with a 1-byte parameter (`$11424` table, index `cc-$80`). Commands run until the next note.

| Cmd | Effect | Voice field |
|---|---|---|
| `$80 n` | loop start, n repeats (0 = 65536, effectively forever); pushes `'LM'`, count, pointer, 8 bytes, 16 levels deep | `+$E`, `+$10` |
| `$81 xx` | loop end | |
| `$82 xx` | end of track: voice off, channel released | `+0` |
| `$83 b` | vibrato on/off | `+1` |
| `$84`..`$87 b` | flags `+2`..`+5`, not read by the tick (unknown) | |
| `$88 v` | volume 0..`$40` | `+$98` |
| `$89 p` | channel priority (default `$32`) | `+$9A` |
| `$8A id` | owner id (defaults 1..4) | `+$9C` |
| `$8B s` | side preference (`ChannelAlloc` `d2`) | `+$9E` |
| `$8C`/`$8D`/`$8E` | vibrato delay / step / half period | `+$A0`/`+$A2`/`+$A4` |
| `$8F n` | release start = duration >> n | `+$AE` |
| `$90 r` | release rate (volume drop accelerates by r per step) | `+$B0` |
| `$91 t` | transpose, signed semitones | `+$96` (byte) |
| `$92 t` | tempo (global) | `MusicTempo` |
| `$93 i` | instrument 0..3 | `+$BA` |
| `$94`..`$BF` | same as `$82` | |

Voice record: `$C2` bytes ×4 at `$3672(a6)`, `$3734`, `$37F6`, `$38B8`. Fields: `+0` active, `+6` sample started, `+8` step counter, `+$A` track pointer, `+$94` pitch, `+$B6` channel record, `+$BA` instrument, `+$BE` current zone, `+$A6`..`+$B4` vibrato/release work fields.

Instruments: `InstrumentTable` (`$115E8`) holds 4 pointers to linked lists of zone records, `$E` bytes each: `+0` sample pointer, `+4` length (words), `+6` loop length (words; the loop is the sample's last `+6` words), `+8` lowest pitch, `+$A` pitch offset, `+$C` next. Zones split every octave (`$6800`, `$5C00`, `$5000`, `$4400`, `0`), and each zone's sample is half or twice the length of the next (`$80`..`$1000` words), with offsets `0`, `$C00`, `$1800`, ... So each instrument is one waveform resampled per octave: a one-shot attack followed by a short loop (loop = 1/64 of the length).

Pitch → period (`$10FA8`): `p = pitch + transpose + zone offset + vibrato + $308 - $6000`; add `$C00` until `p ≥ 0` and count octaves; `period = PeriodTable[p>>4] << octaves`. Volume: `vol` minus the release amount, clamped at 0, then `* MusicVolume >> 8`. At full scale that's 64 × 100/256 = 25, so music peaks at about 25/64 while SFX write their own volumes (up to `$40`). Inferred: this is the music-under-SFX mix.

Note start (inferred from the order of the writes, which is the standard Paula trick): `ChannelAlloc` (DMA off, period 1), write `LC`/`LEN` of the whole sample. In the same step, `VoiceUpdate` sets the period and volume and turns DMA on. On the next step it writes `LC`/`LEN` of the loop tail, which Paula latches for the repeat.

### How SFX and music share channels

Channel records: `$E` bytes ×4 at `AudioChannels` (`$3636(a6)`) = ch0..3. Fields: `+0` owner id, `+2` priority, `+4` `INTENA`/`INTREQ` bit, `+6` `DMACON` clear bit, `+8` `DMACON` set bit, `+$A` AUDx base. Confirmed.

- Every music note and every SFX calls `ChannelAlloc`. It looks at the two channels of the requested side, takes the one with the lower priority, and wins if `d0 ≥` that priority (so equal priority steals). It then stops the channel and stamps owner and priority.
- Music voices: priority `$32`, ids 1..4. Voices 0 and 1 prefer left (side 2); voices 2 and 3 prefer right (side 3). SFX: priority `$64`, id = `SfxSerial` (`$3634(a6)`) incremented, with bit 15 set. Any SFX can therefore take a channel from music. Music can take a channel back from an SFX only with a track that raises its priority (`$89`).
- Losing a channel: the music voice checks `owner == its id` every step. If not, it stops writing registers and asks again at its next note. An SFX checks once per frame in `SfxWaitFrame` and calls `TaskExit` straight away (`$DCB6` → `$DCD0`). Normal SFX end: `SfxEnd` (`$DCCC`) = `ChannelStop` + `TaskExit`.
- Inferred side effect: priority stays at `$32` while a music note holds. A music voice whose preferred pair is taken (an SFX on one channel, the other voice on the other) steals its sibling voice's channel before it falls back to the other side.

### Byte signatures

- `PeriodTable` `$11024`: `01F8 01F6 01F4 01F3 01F1 01EF 01ED 01EB 01EA 01E8`
- Tempo loop `$10E56`: `302E 3670 916E 366E 6008 610A 066E 000C 366E 6BF6 4E75`
- Loop-stack marker `'LM'` (`$4C4D`) written by command `$80`.
- Typical track opening: `93 02 92 0C 8F 00 90 08 80 00 ...` (song 1 voice 0 at `$F678`).
- No format ID string in any file (`TFMX`, `SMOD`, `FC14`, `BPSM`, `M.K.` all absent).

### Replayer family

Custom, written in-house (inferred, strongly). The evidence: the code is built into the game's coroutine scheduler and `Vars` (`a6`), SFX are scheduler tasks, music and SFX share one priority allocator, the song table is hard-wired with absolute pointers, and the data has no header or ID string. Commands with a 1-byte parameter, pitch in 1/256-semitone units with a 16-steps-per-semitone period table, and octave-split multisamples don't match ProTracker, Future Composer, SoundMon, TFMX or Whittaker. Ticket 07 should check this against the known Sales Curve / Storm titles of 1990–91.

### Packs

No pack holds music or samples (confirmed for everything the audio code points at: all addresses are in the main image). I didn't check whether a pack load ever overwrites `$F678`..`$1E807`, but it is unlikely.

### Answer to "which unnamed VBL task is the sound driver"

None of `$4764`, `$48DC`, `$48EA`, `$99D0`, `$C05E`, `$CFC0`, `$B99A` or `$BC24`. The music driver is the task that was named `TaskChecksum` (`$F45A`).

## Notes section

```markdown
## Audio

Source: `.scratch/runtime-model/research/replayer-and-music-data.md`.

Custom in-house driver. Everything (code, songs, samples) is in the main image; no pack holds audio. Driven only by the VBL: no audio interrupt (`AudioInit` disables them), no CIA timer, no `ADKCON` modulation.

| Part | Address | What it does |
|---|---|---|
| `TaskMusic` | `$F45A` | VBL task, prio 0 (was `TaskChecksum`). One-shot code checksum into `$149E(a6)`, then forever: song change/fade, `Yield`, `MusicTick`. |
| `MusicSetSong` | `$F4E4` | `d0` song → 4 track pointers from `SongTable` (`$F518`, 10 × 16 bytes), `MusicInitVoices` (`$F5B8`). |
| `MusicTick` | `$10E56` | `acc -= MusicTempo`; per underflow one step of all 4 voices, `acc += 12`. Default tempo 12 = 1 step/frame. |
| `PlaySfx` | `$DC38` | `d1` id 0..13 from `SfxTable` (`$DC00`). Off in demo mode. Spawns a VBL coroutine (prio `$7F`, size `$122`) that pokes its channel every frame. |
| `ChannelAlloc` | `$E866` | `d0` prio, `d1` owner, `d2` side (0 L, 1 R, 2 L→R, 3 R→L). Takes the lower-priority channel of the pair if `d0 ≥` its prio. |
| `ChannelStop` | `$E84C` | vol 0, DMA off, clear owner/prio. |

- Song control: write `SongRequest` (`$397C(a6)`); the music task fades `MusicVolume` (`$3980`, 0..100) by 2/frame, then switches. Level music `SongLevel` = `[1,2,4,1][level/10]` (`$49A2`). Key M toggles `MusicOff` (`$3982`), which silences songs 1,2,3,4,8. Pause zeroes `AUDxVOL`.
- Track byte stream per voice: `nn dd` note (`nn` < `$80`, pitch = `nn<<8`, 0 = rest; `dd` steps) or `cc pp` command (`$11424` table): `$80` loop n, `$81` loop end, `$82` end, `$83` vibrato, `$88` vol, `$89` prio, `$8A` owner id, `$8B` side, `$8C`-`$8E` vibrato, `$8F`/`$90` release, `$91` transpose, `$92` tempo, `$93` instrument.
- Instruments (`$115E8`, 4): linked zone lists, `$E` bytes: sample ptr, len, loop len (tail), lowest pitch, pitch offset, next. One sample per octave, samples at `$11708`..`$1E807`. Period = `PeriodTable` (`$11024`, 16 steps/semitone) `<< octave`.
- Sharing: music voices prio `$32`, ids 1..4, voices 0/1 left, 2/3 right; SFX prio `$64`, id `SfxSerial|$8000`. SFX always win. A music voice that loses its channel goes quiet until its next note; an SFX that loses its channel exits.
- RAM: channel records `$3636(a6)` (4 × `$E`), voices `$3672(a6)` (4 × `$C2`), tempo `$366E`/`$3670`, all inside the cleared Vars block.
```

## Symbols

Rename (replaces the existing line `0000F45A TaskChecksum code`):

```
0000F45A TaskMusic code
```

New lines, in address order:

```
0000DC00 SfxTable data
0000DC38 PlaySfx code
0000DCB2 SfxWaitFrame code
0000DCCC SfxEnd code
0000E80C AudioInit code
0000E84C ChannelStop code
0000E866 ChannelAlloc code
0000F4E4 MusicSetSong code
0000F518 SongTable data
0000F5B8 MusicInitVoices code
0000F5F6 VoiceInit code
00010E56 MusicTick code
00010E6C MusicStep code
00010E8C VoiceSequence code
00010EC2 VoiceNoteOn code
00010F4C VoiceUpdate code
00011024 PeriodTable data
00011424 MusicCmdTable data
000115E8 InstrumentTable data
00011708 MusicSamples data
00022ABC SfxSerial data
00022ABE AudioChannels data
00022AF6 MusicTempoAcc data
00022AF8 MusicTempo data
00022AFA MusicVoices data
00022E02 SongCurrent data
00022E04 SongRequest data
00022E06 SongLevel data
00022E08 MusicVolume data
00022E0A MusicOff data
```

(`$10E56`..`$11023` and `$11524`..`$115E7` are disassembled in the shared project. Most of `$111A4`..`$11423` and the handlers in between are data or labels. `MusicCmdTable` entries are absolute longs, so `SymbolsImport` may need to create functions at `$11524`..`$115D6` for `code` to round-trip. `MusicInitVoices` and `VoiceInit` already exist as functions.)

## Consequences

**Ticket 07 (identify replayer):** expect the answer "custom, no known format". There's no header or ID string, and the code is welded to the game's scheduler and `Vars`. No libxmp, UADE or eagleplayer support is likely, but checking for a "Sales Curve" or "Storm" player in UADE's list is cheap. The format is now fully described here (commands, zones, period table), so 07 can stay short.

**Ticket 08 (audio approach):** this strongly favours a 1:1 port onto a Paula model.
- All music state is in `Vars` (`$3634`..`$3983`), and parity compares RAM. Only a 1:1 replayer reproduces it. An external player would need those ranges masked.
- SFX are scheduler coroutines on the VBL list. They port with the ADR 0006 coroutine scheme anyway, so no separate SFX engine is needed.
- Music and SFX interact through `ChannelAlloc` priorities, so channel stealing is game logic, and RAM parity covers it. A library player can't share channels with game-driven SFX.
- The code is small: the replayer is about `$5D0` bytes, the allocator `$C6`, the SFX about `$B00` bytes, and the data is self-contained in `main.bin`.

**Map fog "Shape of the Paula model":** now mostly settled.
- No audio interrupts, no `ADKCON` modulation, no CIA timer. Paula is touched only from the VBL (music task, SFX tasks, the pause key) and from `PlaySfx` callers (allocator writes from the calling task, on the VBL list, inferred).
- The model needs: per-channel `LC`/`LEN`/`PER`/`VOL` registers; `DMACON` enable/disable bits; latching on DMA start, so that `LC`/`LEN` written while a channel plays take effect at the next loop (the replayer's loop-tail trick depends on this); and `INTREQ`/`INTENA` audio bits accepted and ignored. Period 1 while DMA is off has no audible effect.
- Channel stealing is plain game RAM, not a Paula concern.
- For tests (ADR 0005): compare register-write logs per frame (Musashi), not audio output.

**New open questions:**
1. What decides the SFX side? Is `$122(a5)` really the caller's x position, and does every `PlaySfx` caller have a block of at least `$124` bytes? (16 call sites, `$76B4`..`$AAE0`+.)
2. What are songs 3, 5, 6, 7, 8, 9 (title, game over, boss, ...)? Songs 5 and 6 have no constant setter. Check `$9A08`, `$4674`, `$478A`, `$49E2`.
3. Voice flags `+2`..`+5` (commands `$84`..`$87`) are set but never read by the tick. Are they dead or read elsewhere?
4. In what order do the music task (prio 0) and the SFX tasks (prio `$7F`) run within one VBL pass? This matters when both write the same channel in one frame. The port gets it right if the scheduler is 1:1, but the order is worth stating in the Paula model's tests.
5. Does any pack load overwrite `$F678`..`$1E807`? (The runtime loader ticket.)
