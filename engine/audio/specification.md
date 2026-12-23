# What the game asks of the sound engine

Written from the game's side of the sound (`engine/sound`, `game/sound`, the film player, the loading screen) and from
what the client does when it runs, before the engine was replaced. It holds facts, not a design. "Measured" means
measured on the stock data (16 archives, read only) or on a hidden run of the client that wrote its sound to a file.

## 1. The files

Counted from the archives' lists: 21,001 sound files, 48.6 hours.

| Format | Files | Shape |
| --- | --- | --- |
| WAV, PCM 16 bits, 22,050 Hz, mono | 18,759 | effects, voices, most ambiences |
| WAV, PCM 16 bits, 22,050 Hz, stereo | 688 | ambiences |
| WAV, PCM 16 bits, 44,100 Hz, mono | 324 | |
| WAV, PCM 16 bits, 44,100 Hz, stereo | 28 | |
| MP3, 44,100 Hz, stereo | 936 | music, narrations |
| MP3, 48,000 Hz, stereo | 258 | music |

- No other sample format, no ADPCM, no Ogg Vorbis in the stock data. Eight WAV files hold no frame
  (`Interface\Exploration\*.wav`): creating a sound from them must fail quietly.
- No WAV file of the stock data has a loop in a sampler chunk: a looping sound loops over the whole file. For MP3 the
  loop is the decoded length without the encoder's padding.
- Longest file: 544 s (`Sound\Music\GlueScreenMusic\WotLK_main_title.mp3`).
- Data added later brings Ogg Vorbis and more MP3 files. Both must be decoded, sought to a frame and looped exactly.
  A sampler chunk's first loop, when a WAV file has one, gives the loop points.
- The film player gives a whole sound file in memory (the film's sound track) and reads back the playing position in
  milliseconds to pace the pictures; it may also set the position.

## 2. Whole or streamed

- A file is kept whole in memory when it is not an MP3 and its size is at most `Sound_MaxCacheableSizeInBytes`
  (default 1,048,576, capped at 2,097,152). Otherwise it is streamed.
- Whole sounds are shared: one copy for a key made of the file name, "has a place" or not, loops or not. A count of
  users keeps a copy alive. When the sum of the decoded sizes passes `Sound_MaxCacheSizeInBytes` (default 16,777,216,
  kept between 4 MB and 128 MB), copies without a user are dropped, oldest first, until the sum is under the limit.
  The old engine summed the file sizes; for the uncompressed files of the stock data the two differ by the 44 bytes
  of a header, and a compressed file added later counts for what it really holds.
- Loading never blocks the frame: the file is opened on the game's thread, read and decoded by another. A sound asked
  to play before its data is ready starts when it is. A sound asked to stop before that never starts.
- A missing file is not an error worth a log line.

## 3. Sounds, as the game holds them

The game holds a handle. Under it a sound lives until it ended or was stopped and a delay passed (500 ms plus up to
511 ms, zero on failure). Each sound has a number, unique for the run, by which the game can find it again.

Per sound, set before or while it plays: volume (0 to 1), pitch (a factor on the file's rate), priority, place in the
world or none, nearest and farthest distance, cone (inside angle, outside angle, outside volume, direction), "feeds
the reverb" or not, fade in and fade out times, a named group, an effect chain by name, a game object to follow, user
data released with the sound, two "finished" functions and one "faded out" function.

- **Loop**: decided at creation. A looping sound that is not music starts at a random frame of its first half, unless
  asked not to.
- **Fades** run on the game's clock, once a frame: the fade volume moves by elapsed / fade time. A fade in ends at 1.
  A fade out that reaches 0 calls "faded out", then stops the sound at once.
- **Stop** with a fade time above 0 starts a fade out; otherwise the sound stops at once. Stopping calls the
  "finished" functions at once, on the game's thread, inside the call. Dropping the handle of a looping sound fades it
  out over 0.5 s.
- **End**: a sound that reaches its end calls the "finished" functions, on the game's thread. Inside them, and from
  then on, the sound answers "not playing": the film player ends a film on that answer.
- **Volume heard** = the sound's volume x its fade volume x the volume and mute of its group and of each parent
  group x what the game's volume function answers for the sound (ducking, see 7).
- **Position** in milliseconds can be read and set.
- **Pitch**: the game uses 0.85 to 1.15 at random for sound kits flagged so, and other values for some effects.
- **Volume variation**: plus or minus 0.15 at random for sound kits flagged so, on the game's side.

## 4. Channels and priorities

- Up to 512 sounds exist at once. `Sound_NumChannels` (default 32, kept between 12 and 128, without a warning for a high number) says
  how many are mixed. The others keep their position moving and are not heard.
- Who is mixed is chosen again for every block of the mix: the lower priority number first (0 to 256, default 128),
  then the louder at the listener (volume after distance and after the gain of a muting limit), then the lower voice
  number.
- A sound with the default priority that is mixed and does not loop gets priority 127: it is kept over a newcomer.
- `Sound_VirtualPlayWindow` (default 400) ms after its voice started, counted from the start of the voice and not from
  the arrival of its data, a sound that the caller did not ask to stream moves from the first limit of its sound kit
  to the second (section 5) and, when it is not among the mixed ones at that moment or later, is stopped. A voice
  that the mixer has not taken once yet is not stopped for that. A sound that is mixed but silent by distance stays.
- Game priorities: 100 zone music and ambience, 110 units, spells and combat, 115 footsteps.

## 5. Groups

**Named volume groups.** `<master>` and, under it, groups made on first use: `SFX`, `MUSIC`, `AMBIENCE`,
`SCRIPTMUSIC`, `MOVIE`, ... Each has a volume and a mute. One group can be made outside the master (the film's and the
cinematics' sound). All sounds of a group can be faded out together. Changing a group's volume or mute reaches its
sounds at the next frame.

**Limits by sound kit.** Each sound kit has two limits of 3 sounds heard together. A sound starts under the first
(the quietest is stopped to make room) and moves to the second after the 400 ms window. The second limit has one of
three behaviours, chosen per play: stop the quietest (default), refuse the newcomer, or mute. Under a limit that
mutes every sound keeps playing and the ones heard are chosen again at each update, as in section 4: the lower
priority number first, then the louder at the listener (volume after distance, before the limit), then the older.
The others are silent. A newcomer over the limit starts silent; a sound that gains or loses its place moves to its
new level over the fade time (default 0.5 s). So the three nearest of five torches are heard, whichever lit first.

**Limits by kind**, kept by the game itself: at most 1 racial cinematic, 1 vocal error, 2 splashes, 1 exertion,
2 weapon swings, 2 injuries, 1 player injury, 6 footsteps, 4 impacts, ... A play over the limit is refused.

## 6. The world

- Right handed: the listener has a position, a forward and an up vector; right is forward x up. A velocity is given
  for the Doppler shift (factor 1, speed of sound 340 units a second). Sources have no velocity.
- **Distance curve**, the game's own: 1 up to the nearest distance `min`; then `min / (min + 4 (d - min))`; over the
  last tenth before the farthest distance `max` the level also falls in a straight line to 0; 0 beyond.
- **Without a place**: the same level on the left and on the right, 0.6 of the file's level (measured: 0.600).
  A stereo file keeps its sides.
- **With a place**: one point, a stereo file is added to mono. Measured on a stereo output, source at full level:
  to one side 1.0 on that side and 0 on the other; straight ahead about 0.707 on each.
- **Cone**: inside the inner angle full level, outside the outer angle the outside volume, a straight line between.
  The angle compared is `(1 - cosine) x 180`, the cosine being taken between the way the source points and the way
  to the listener: 0 in front, 180 at the side, 360 behind, and not the angle of geometry in between. With 90, 180
  and an outside volume of 0: 1.000 at 60 degrees of geometry, 0.518 at 75, 0 from 90 on. The direction is given
  at any length.
- **Pan level** between 0 (as without a place) and 1 (fully placed), per sound, changed while it plays.
- A sound can follow a game object: once a frame its position is asked; when the object is gone the sound stays where
  it was.
- No occlusion and no geometry: the game never asks for them.
- `Sound_EnableSoftwareHRTF` (default 0) asked the old library to muffle what is behind the listener.
- **Speakers.** The device is opened with its own number and order of channels, one to eight, and the mix is made
  for them; a device with more channels, or without a front left and a front right among more than two, is given
  two and the system fits them. When the device changes its channels while it plays, the game starts its sound again
  (section 10). The null and file outputs take the number asked, two by default.
  - Without a place, from the old engine's speaker levels: front left and right 0.6, surround 0.2, centre 0.001,
    low frequency channel 0, a single speaker 0.6. The old engine went by the number of speakers; here the surround
    level goes to the speakers the device really has behind the listener: the back pair; else the side pair (the
    5.1 set with side speakers, which Windows reports as often as the one with back speakers); else a single back
    centre speaker. What stands behind besides them has 0.001: the side pair of a 7.1 set, the back centre speaker
    of a 6.1 set. A file of two channels keeps its sides: its left on the left speakers, its right on the right
    ones, both halved on a speaker that is neither.

    | Set | Channels, in order | Level of each without a place |
    | --- | --- | --- |
    | Stereo, 2.1 | FL FR (LFE) | 0.6 0.6 (0) |
    | Four speakers | FL FR BL BR, or FL FR SL SR | 0.6 0.6 0.2 0.2 |
    | 4.0 with a centre | FL FR FC BC | 0.6 0.6 0.001 0.2 |
    | 5.1 with back speakers | FL FR FC LFE BL BR | 0.6 0.6 0.001 0 0.2 0.2 |
    | 5.1 with side speakers | FL FR FC LFE SL SR | 0.6 0.6 0.001 0 0.2 0.2 |
    | 6.1 | FL FR FC LFE BC SL SR | 0.6 0.6 0.001 0 0.001 0.2 0.2 |
    | 7.1 | FL FR FC LFE BL BR SL SR | 0.6 0.6 0.001 0 0.2 0.2 0.001 0.001 |
    | 7.1 with a second front pair | FL FR FC LFE BL BR and two between front and centre | 0.6 0.6 0.001 0 0.2 0.2 0 0 |

    A speaker the engine has no name for (the second front pair, a speaker above) gets nothing at all.
  - The sound of a film is kept to the front left and right speakers, at its full level, as films always played;
    on two speakers and on one that changes nothing.
  - With a place, two speakers: equal power from the side alone, as measured above; the same between the front
    pair when no other speaker takes placed sounds (2.1, or front and centre). More than two: the direction around
    the listener is taken and the sound shared with equal power between the two speakers on either side of it.
    Front left and right stand at 30 degrees; a back pair at 110, or at 150 when there is a side pair too; a side
    pair at 90, or at 110 when nothing stands behind it; a back centre speaker at 180. The centre speaker and the
    low frequency channel get nothing. A sound more than 60 degrees above or below the listener's plane spreads,
    at the same power, over all those speakers, the more the nearer it is to straight above or below, where it is
    the same in all: it has no direction around the listener there, and would else jump from the front pair to
    the back pair. On two speakers nothing of this applies. One speaker: 0.707, the level of a centred sound in
    each of two. This sharing is the engine's own: the old engine's on more than two speakers was not measured.
  - The reverb's left and right go to every left and right speaker, at the same total power as on two; effects and
    the limiter treat every channel alike, the limiter with one gain for all.

## 7. Ducking, music and ambience

These live in the game, not in the engine; the engine only has to follow volumes smoothly.

- Ducking: a playing sound of an "advanced" sound kit lowers music, ambience or effects by a factor for a time; the
  factor is part of the game's volume function of section 3.
- Zone music and ambience each hold two sounds, the one that plays and the one that leaves: a change fades one out
  while the other fades in. Music does not loop: when it ends the game waits a silence, then plays another file.
- The login screen plays one music file (streamed, once) and one looping ambience at 0.45, plus random one-shots.

## 8. Reverb

- `Sound_EnableReverb` (default 0). When on, the zone or the water gives a row of `SoundProviderPreferences`: the
  listener properties of EAX: environment, size, diffusion, room, room HF, room LF, decay time, decay HF and LF ratios,
  reflections level and delay, reverb level and delay, echo and modulation, HF and LF reference, room rolloff.
  Diffusion and density are always 100.
- Off is: environment -1, room -10,000.
- Every sound feeds the reverb, with or without a place, except a sound without a place created with "no reverb".

## 9. Effect chains

- `SoundFilter` names chains, `SoundFilterElem` gives their elements in order, each a kind and up to nine numbers:

| Kind | Numbers used (index in the row) |
| --- | --- |
| pitch shift | 1: pitch; the window is 512 |
| high pass, low pass | 1: cutoff in Hz, 2: resonance |
| chorus | 1: dry, 2 to 4: three wet levels, 5: delay in ms, 6: rate in Hz, 7: depth, 8: feedback |
| echo | 1: delay in ms, 2: decay ratio, 3: dry, 4: wet |
| volume | 1: volume of the whole chain |

  Number 0 says whether the element is active (0: bypassed).
- A sound is put in a chain by name when it starts (death knight voices: `Death Knight <race> <sex>`).
- A chain with no sound for 3 s has its effects switched off until a sound enters it again.
- `Sound_EnableDSPEffects` (default 1, 0 on one processor) turns all of it off.

## 10. What comes back to the game

- "Finished" at most once for each sound, and only for a sound whose voice was made: at its end, at a stop (inside
  the call), or when a limit stopped it to make room. A sound stopped while its data loads, a missing or unreadable
  file and a sound that a limit refused never call it.
- Per sound: is it playing, is it heard, its position in ms, how loud it is at the listener. After a jump the
  position is the new one at once, also for a streamed sound whose decoder has not given its first frames yet.
- For the debug display: for each sound its state (loading, heard, not heard, other), place, distances, volume,
  priority, fades; and counts by state.
- The list of output devices changed, the device in use went away, or it changed its channels: the game then restarts
  its sound, keeping the device by name when it still exists.

## 11. Devices

- Lists of output devices by index; index 0 is "System Default" (the interface's text `SYSTEM_DEFAULT`).
- The device is chosen by `Sound_OutputDriverName`, with `Sound_OutputDriverIndex` as a hint; a name that is not found
  gives index 0. The index found is written back to the setting.
- When there is no output device, or the device cannot be opened, the game's sound still runs, on an output that
  drops it, and logs it: sounds are made, play at the pace of the clock and end, so nothing that waits for a sound
  waits for ever. The list of devices is watched all the while; a device that appears is a change of the list like
  any other (section 10) and the game starts its sound again on it. A device that is listed and did not open (busy,
  or not ready yet) is tried again every 3 seconds, without the list having to change, and the game is told as for
  a new device once it opens. The old engine stayed without sound until asked to restart.
- Entry 1 of the list is the system's default device, whatever its place in the system's own list: the game compares
  the device in use with it when the setting says "System Default".
- `Sound_EnableSoundWhenGameIsInBG` (default 0): the game mutes the master when its window loses the focus.

## 12. Settings and Lua, names and defaults that stay

| Setting | Default | Meaning |
| --- | --- | --- |
| `Sound_EnableAllSound`, `Sound_EnableSFX`, `Sound_EnableMusic`, `Sound_EnableAmbience` | 1 | mutes of the groups |
| `Sound_MasterVolume`, `Sound_SFXVolume`, `Sound_MusicVolume`, `Sound_AmbienceVolume` | 1.0, 1.0, 0.4, 0.6 | group volumes |
| `Sound_EnableErrorSpeech`, `Sound_EnableEmoteSounds`, `Sound_EnablePetSounds`, `Sound_ZoneMusicNoDelay`, `Sound_ListenerAtCharacter`, `Sound_EnableArmorFoleySoundForSelf`, `Sound_EnableArmorFoleySoundForOthers` | 1, 1, 1, 0, 1, 1, 1 | game side |
| `Sound_EnableSoundWhenGameIsInBG` | 0 | |
| `Sound_EnableReverb`, `Sound_EnableDSPEffects` | 0, 1 | |
| `Sound_NumChannels` | 32 | sounds mixed together |
| `Sound_OutputDriverIndex`, `Sound_OutputDriverName` | 0, `Primary Sound Driver` | |
| `Sound_DSPBufferSize` | 0 | sound kept ready ahead of the device: 0 lets the engine choose (60 ms), 4 to 10 ask for that many blocks of 1,024 frames (85 to 213 ms) |
| `Sound_EnableSoftwareHRTF` | 0 | **ignored** (old library: a filter on what is behind the listener) |
| `Sound_OutputQuality` | 1 | **ignored** (old library: the resampler, only read with mix mode 2) |
| `Sound_EnableHardware` | 0 | **ignored** (old library: mixing by the sound card) |
| `Sound_EnableMode2`, `Sound_EnableMixMode2` | 0 | **ignored** (old library: its other output and mixing paths) |
| `Sound_MaxCacheSizeInBytes`, `Sound_MaxCacheableSizeInBytes` | 16777216, 1048576 | section 2 |
| `Sound_VoiceChat*`, `EnableVoiceChat`, `EnableMicrophone`, `VoiceChatMode`, ... | | voice chat |
| `ChatMusicVolume`, `ChatSoundVolume`, `ChatAmbienceVolume` | 0.3, 0.4, 0.3 | levels while someone talks |

Lua: `PlaySound`, `PlayMusic`, `PlaySoundFile`, `StopMusic`, `Sound_GameSystem_GetNumInputDrivers`,
`Sound_GameSystem_GetInputDriverNameByIndex`, `Sound_GameSystem_GetNumOutputDrivers`,
`Sound_GameSystem_GetOutputDriverNameByIndex`, `Sound_GameSystem_RestartSoundSystem`, the same four lists for
`Sound_ChatSystem_`, and the `VoiceChat_` functions.

The ignored settings keep their names, their defaults and their place in the configuration file, so that an old
file loads and the interface's scripts find them; changing one changes nothing. The settings report prints
`[not used]` for them instead of a value.

`Logs\Sound.log` is not written and an old one is left as it is; `Logs\SESound.log` gets the settings report and the engine's lines, among them
a line whenever the output device lacked frames in the last ten seconds.

## 13. Measured on the old engine

- Mix: 48,000 Hz, 16 bits, blocks of 1,024 frames, 4 blocks in the output buffer (85 ms).
- Time to mix one second of sound, voices of a 22,050 Hz mono file at varied pitch: 1.29 ms for 32 voices and 5.16 ms
  for 128 without a place; 1.36 ms and 5.46 ms with a place.
- Every one of the 21,001 files decoded in 137 s; 20,993 gave frames.
- Login screen, 45 s: music and ambience start in the first frame; one-shots at random times of the ambience.

## 14. Measured on the new engine, against the old one

- Every WAV file (19,807) decodes to the same samples, bit for bit. The 1,194 MP3 files decode 1 to 17 MP3 frames
  (0.03 to 0.44 s) shorter: the old decoder counted frames that hold no sound. Their level over the whole file is the
  same within 0.07 dB. All 21,001 files decoded in 120 s.
- Login screen, 45 s: the same six sounds are created, played and ended in the same order; the lengths of the four
  one-shots agree within 41 ms; the level of the whole recording agrees within 0.1 dB.
- A written scene (levels, group volume, fades, a source left, right and ahead, streamed music, pitch): the levels
  agree within about 1 dB, the sides are the same, nothing reaches full scale, no step larger than before.
- Reverb (cave, concert hall): the level of a sound with its tail agrees within about 1 dB and the tail ends at the
  same time within 0.2 s; inside the tail the two differ by up to 5 dB, and left and right are less alike than before.
- Time to mix one second of sound: 1.81 ms for 32 voices and 7.18 ms for 128 without a place; 1.82 ms and 5.84 ms
  with a place.
- Time to mix one second of sound by number of output channels, least of several runs on a computer that was not
  idle, 32 and 128 voices without a place, then with one: 1 channel 2.5, 9.7, 2.6, 9.1 ms; 2 channels 2.3, 7.7, 1.9,
  8.1 ms; 4 channels 4.8, 18.0, 3.4, 12.2 ms; 6 channels 5.3, 21.7, 3.9, 14.0 ms; 8 channels 7.1, 26.7, 3.6,
  13.7 ms. A voice without a place feeds every speaker, a placed one two. On two channels the output is, sample for
  sample, what it was before the engine learned of more.
- The mixing thread against a busy computer: 32 placed voices and a reverb, the program held to two processors, as
  many busy threads as the computer has processors inside it and as many again outside, a stand-in device that takes
  10 ms of sound every 10 ms, 20 s a run. At normal priority the device lacked 5.9 to 8.3 s of sound out of 20,
  whether 30, 60 or 85 ms were kept ready. In the system's class for sound threads it lacked nothing in three runs
  each at 30, 60 and 85 ms. The thread asks for that class, else for a high priority, and keeps 60 ms ready. Under
  that load the system can take about a second to grant the class, before the first frame is mixed.
