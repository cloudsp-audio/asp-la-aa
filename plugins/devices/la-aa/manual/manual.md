# ASP LA-AA User Manual

![ASP LA-AA](images/plugin.png)

ASP LA-AA is a free compressor plugin by ClouDSP. It is a model of a classic 1960s tube optical
leveling amplifier: two knobs, a smooth release that follows the music, and a gentle tube colour.

This manual explains every control, gives you some starting points, and answers common questions.
You do not need to know the original hardware to use it.

## Contents

1. [What it is](#1-what-it-is)
2. [Installing](#2-installing)
3. [Quick start](#3-quick-start)
4. [The front panel](#4-the-front-panel)
5. [Why it sounds smooth: the release](#5-why-it-sounds-smooth-the-release)
6. [The top bar](#6-the-top-bar)
7. [Presets](#7-presets)
8. [Mouse and keyboard](#8-mouse-and-keyboard)
9. [Starting points](#9-starting-points)
10. [How it measures](#10-how-it-measures)
11. [Troubleshooting and questions](#11-troubleshooting-and-questions)
12. [Licence and independence](#12-licence-and-independence)

---

## 1. What it is

A *leveling amplifier* is a compressor that rides the level of a track the way a careful engineer
rides a fader: loud parts are turned down, quiet parts are left alone, and the changes are smooth.

Inside the original, the audio lights a small lamp. A light-sensitive cell (the *optical cell*)
sits next to the lamp, and the more light it gets, the more it turns the level down. The cell
reacts fast but lets go slowly, and that is where most of the sound comes from.

### The original unit and how it is used

The unit that inspired this plugin is a studio compressor from the 1960s. Its sound goes through a
small lamp and a light-sensitive cell, which acts as the volume control. It has only two main knobs
and one switch, so it is quick to use. Engineers reach for it in three ways:

- **On vocals**, to keep the level even without a pumping sound.
- **On bass**, so every note sits at about the same level.
- **On a mix or a group**, a little at a time, as gentle "glue".

ASP LA-AA is our own software model of this kind of unit. It is not made by, or approved by, any
hardware maker.

What you get:

- **Two-knob operation**: PEAK REDUCTION sets how much it compresses, GAIN sets the output level.
- A **COMPRESS / LIMIT** switch: a gentler curve or a firmer one.
- A release that **follows the music**: quick at first, then slow, with no attack or release knobs.
- **Side-chain High**: makes the compression react more to high frequencies, for example to tame
  "s" sounds.
- A VU meter that shows gain reduction or output level.
- Input and output trims, a dry/wet Mix, A/B compare and presets.
- Optional oversampling (up to 4x), with separate settings for playback and for rendering.

### Our extra features (the top bar)

The strip above the panel holds tools the original did not have. Each is explained in
[The top bar](#6-the-top-bar).

| Feature | In one line |
|---|---|
| **Presets** | Factory settings sorted by instrument, plus your own. Load, save and browse them. |
| **A / B** | Two slots, to compare two settings at once. |
| **In and Out trims** | Set the level into and out of the plugin, -24 to +24 dB each. |
| **Link** | Moves In and Out in opposite directions, so the loudness stays about the same. |
| **Mix** | Blends the clean and processed sound, 0 to 100 %, for parallel compression. |
| **Power (bypass)** | Switches the plugin off and on without clicks. |
| **Oversampling** | Runs the plugin at 2x or 4x for cleaner highs, at the cost of CPU. |
| **Menu** | Window size, graphics options, preset folder, help and About. |

Formats: VST3 and CLAP, for Windows, macOS and Linux. The plugin works on mono and stereo tracks.
On stereo tracks both sides are always reduced together, so the stereo image does not move.

---

## 2. Installing

Download the plugin from [Gumroad](https://cloudsp.gumroad.com/l/la-aa). It is free: enter 0,
or pay what you like. Then copy the plugin file into your plugin folder:

| System | VST3 folder | CLAP folder |
|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3` | `C:\Program Files\Common Files\CLAP` |
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/CLAP` |
| Linux | `~/.vst3` | `~/.clap` |

The files are called `ASP LA-AA.vst3` and `ASP LA-AA.clap`. Start your DAW and let it scan for new
plugins. The plugin is listed under **ClouDSP**, usually in the effects or dynamics group.

On Windows, the folders are inside `Program Files`, so copying into them needs administrator
rights.

### macOS: first start

The Mac builds are signed, but not yet with a paid Apple developer certificate, so macOS marks a
downloaded copy as "from an unidentified developer". After copying the plugin into your plugin
folder, clear that mark once in Terminal:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ASP LA-AA.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/CLAP/"ASP LA-AA.clap"
```

A plugin you build yourself on your own Mac does not need this.

### Files the plugin makes

| What | Where |
|---|---|
| Your presets | `Documents/ClouDSP/ASP LA-AA/Presets` |
| Settings shared by all ClouDSP plugins | Windows: `%APPDATA%\ClouDSP\settings.json`<br>macOS: `~/Library/Application Support/ClouDSP/settings.json`<br>Linux: `~/.config/ClouDSP/settings.json` |

### Uninstalling

1. Close your DAW.
2. Delete the plugin files from the folders above.
3. If you also want to remove your presets and settings, delete the `ClouDSP` folders in
   Documents and in the settings location above. Copy your presets somewhere safe first.

---

## 3. Quick start

1. Put **ASP LA-AA** on a track or bus.
2. Pick a preset from the preset bar at the top (see [Presets](#7-presets)), or start from
   **Default**.
3. Leave the switch on **COMPRESS**.
4. Play the loudest part of the track and turn **PEAK REDUCTION** up until the meter shows about
   3 to 6 dB of gain reduction on the loud parts.
5. Then turn **GAIN** to bring the level back up. GAIN does not change the compression, so set it
   last.
6. Click the power icon in the top bar to hear the track without the plugin, and again to bring it
   back. Match the loudness with GAIN or the **Out** trim first: louder almost always sounds
   "better", so compare at equal loudness.
7. Save your sound with **Save…** in the preset menu.

---

## 4. The front panel

![The front panel, numbered](images/overview-numbered.png)

| # | Control | What it does | Range |
|---|---|---|---|
| 1 | **VU meter** | Shows gain reduction or output level, as chosen with the meter selector (6). The lamp is lit while the plugin is on. | |
| 2 | **COMPRESS / LIMIT** | COMPRESS: a gentle curve with a lower ratio. LIMIT: a firmer curve with a higher ratio. | COMPRESS, LIMIT |
| 3 | **Side-chain High** (screw) | Makes the compression react more to high frequencies. 0 is flat. | 0 to 10, in steps of 0.1 |
| 4 | **GAIN** | Sets the output level. It does not change the compression. | 0 to 100, whole steps |
| 5 | **PEAK REDUCTION** | Sets how much the plugin compresses. 0 is no compression. | 0 to 100, whole steps |
| 6 | **Meter selector** | Chooses what the meter shows. | OUTPUT +10, GAIN REDUCTION, OUTPUT +4 |
| 7 | **Power switch** | Active: the plugin is working. Bypassed: you hear the track without it. | Active, Bypassed |

**Reading the dials.** The 0 to 100 scales are knob positions, as on the hardware, not decibels.
PEAK REDUCTION has no fixed threshold: turning it up lowers the point where compression starts
and gives more reduction at the same time. GAIN at 28 is about unity gain (the same level out as
in, at 1 kHz).

**Hearing a value.** Hover the mouse over any control to see its exact value.

**Built-in starting values:** PEAK REDUCTION 0, GAIN 28, COMPRESS, Side-chain High 0 (flat), and the
meter on GAIN REDUCTION. With these settings the plugin does not compress.

### Peak Reduction and Gain

![PEAK REDUCTION and GAIN](images/section-gain-and-peak-reduction.png)

Use the two knobs in this order:

1. **PEAK REDUCTION** first, for the amount of compression you want. Watch the meter on GAIN
   REDUCTION.
2. **GAIN** second, to set the output level.

The two knobs are independent: GAIN only changes the level after the compression. If you want the
plugin to compress more without changing the PEAK REDUCTION knob, turn the **In** trim up (see
[In, Out and Link](#in-out-and-link)).

As a guide from our own measurements at 1 kHz: with PEAK REDUCTION at 100, an input of about
-31 dBFS already gives 10 dB of gain reduction. At 70 it takes about -17 dBFS. So on quiet tracks
you may need the knob high; on loud tracks a little goes a long way.

### Compress or Limit

![COMPRESS / LIMIT switch and Side-chain High](images/section-mode-and-sidechain.png)

- **COMPRESS** has a soft curve and a lower ratio. It is the usual choice for vocals, bass and
  instruments.
- **LIMIT** has a firmer curve and a higher ratio, so peaks are held more tightly. The ratio
  grows as you push harder.

In both modes compression starts gently and becomes firmer as the level rises (a *soft knee*).
The difference is easiest to hear on loud peaks with 8 dB or more of reduction. Measured ratios are
in [How it measures](#10-how-it-measures).

The **Side-chain High** screw is explained in
[Side-chain High](#side-chain-high-reacting-to-the-highs).

### The meter

![The meter, meter selector and power switch](images/section-meter-and-power.png)

The meter selector has three positions:

| Position | What the meter shows |
|---|---|
| **GAIN REDUCTION** (middle) | How much the plugin is turning the level down, in dB. The needle rests at 0 with no reduction and moves left as reduction grows. |
| **OUTPUT +10** | The output level. 0 on the meter means about +10 dBu. |
| **OUTPUT +4** | The output level. 0 on the meter means about +4 dBu. |

- In GAIN REDUCTION the needle follows the optical cell, as on the hardware, so it shows the slow
  return too. Treat it as a guide, not an exact readout.
- In the output views, the plugin treats 0 dBFS as +16 dBu, but the needle reads 3.5 dB higher
  than that, by design. On OUTPUT +4 the needle sits
  at 0 with an output of about -15.5 dBFS; on OUTPUT +10, at about -9.5 dBFS. The sound is not
  affected.
- The meter position is saved with your project. It is not part of presets.

The **Power** switch turns the whole plugin on and off. It is the same control as the power icon
in the top bar and the bypass button of your DAW. Switching makes a short, smooth fade, so it does
not click.

---

## 5. Why it sounds smooth: the release

This kind of compressor has no attack or release knobs. The optical cell sets both, and the way it
does so is the reason people reach for it.

**Attack.** The cell reacts fast, but more softly than a fast electronic compressor. The very
start of a drum hit or a plucked note slips through a little, so the sound keeps its life.

**Release in two stages.** When the music gets quieter, the cell lets go in two steps:

1. A quick first step. In our measurements about half of the reduction is gone in about 35 ms.
2. A slow second step. The rest returns gradually, over a second or more.

The quick step keeps the track from sounding squashed. The slow step means the level never jumps
back up, so the compression is hard to hear as "pumping".

**It follows the music.** After long, loud passages the cell is "warmer" and reduces a little more
deeply. So the same phrase can sound slightly different when you play it straight after a loud part
and when you play it from silence. This is normal, and part of the character.

How to use it:

- **Gentle and constant**: 3 to 6 dB of reduction on vocals or acoustic instruments evens out the
  level without being heard as compression.
- **Deep and even**: 6 to 10 dB on bass makes every note sit at the same level.
- If the level keeps dropping after loud parts, turn PEAK REDUCTION down a little rather than
  looking for a release control.

### Side-chain High: reacting to the highs

The *side-chain* is the part of a compressor that listens to the signal and decides how much to
turn it down. **Side-chain High** (the screw on the left of the panel) changes what it listens to.

- At **0** (the start value) the side-chain is flat: all frequencies cause about the same
  reduction. Most music is best here.
- Turning it up makes the compression react more to high frequencies and less to low ones. Loud
  "s" sounds, cymbals and bright attacks then trigger more reduction, so it works as a gentle
  de-esser.
- It also stops a bass-heavy mix from pumping, because the low end no longer pushes the
  compression as hard.

Because the low end now causes less reduction, the overall compression usually drops. Check the
meter and turn PEAK REDUCTION up again if needed.

The control comes from broadcasting, where the highs of a signal were boosted before
transmission and had to be held back more than the lows.

---

## 6. The top bar

The strip above the panel holds the tools the original hardware did not have.

![The top bar, numbered](images/top-bar-numbered.png)

| # | Control | What it does |
|---|---|---|
| 1 | **Previous / Next** | Loads the previous or next preset in the same folder. |
| 2 | **Preset name** | Shows the loaded preset. Click it to open the preset browser. |
| 3 | **A / B** | Two slots for comparing two settings. |
| 4 | **In** | Input trim, -24 to +24 dB. |
| 5 | **Link** | Links the In and Out trims. |
| 6 | **Out** | Output trim, -24 to +24 dB. |
| 7 | **Mix** | Blends the original (dry) and processed (wet) sound, 0 to 100%. |
| 8 | **Power** | Turns the plugin on and off (bypass). Lit means on. |
| 9 | **Oversampling** | Shows and sets the oversampling, for example "2x LP". |
| 10 | **Menu** | Settings, preset folder, help and information. |

### In, Out and Link

- **In** changes the level going into the compressor. More input means more gain reduction at the
  same PEAK REDUCTION setting, and more tube colour. If a track is very quiet and PEAK REDUCTION
  at 100 is still not enough, turn In up.
- **Out** changes the level of the processed sound. Use it, or GAIN, to match loudness when you
  compare with the plugin off.
- **Link** (the chain icon): when it is lit, In and Out move in opposite directions. Turn In up by
  3 dB and Out goes down by 3 dB, so you can change how hard you drive the compressor without
  changing the level much. When you switch Link on, Out jumps to the opposite of In.

Both trims start at 0 dB, and Link starts off. Changes are smoothed, so they do not click.

### Mix

**Mix** blends the original sound with the processed sound. 100% (the start value) is fully
processed; 0% is the original sound only. Values in between give *parallel compression*: heavy
compression mixed under the original keeps the attacks of the original and adds the density of the
compressed sound. The In and Out trims work on the processed sound only, before the Mix.

### Power

The power icon turns the whole plugin on (lit) or off. It is the same control as the Power switch
on the panel and the bypass button of your DAW. Your DAW shows it as **Active** or **Bypassed**.
Switching fades quickly (10 ms), so it does not click.

### A/B compare

A/B lets you try a change and compare it with what you had.

1. Start on **A** with a sound you like.
2. Click **B** and change something. A keeps the settings you had.
3. Click **A** and **B** to switch between the two.

**Copy A to B** in the menu makes B the same as A again. The A/B slots are saved with your project.
They are not part of presets.

### Oversampling

Oversampling runs the plugin internally at a higher sample rate. This reduces aliasing (harsh,
false high tones that distortion can create), at the cost of more CPU.

Click the oversampling button (9) to open its menu:

| Row | Choices | Starts at |
|---|---|---|
| **Real-time** (playback and recording) | 1x, 2x, 4x | 2x |
| Phase for real-time | Zero latency, Linear phase | Linear phase |
| **Offline** (render and export) | 1x, 2x, 4x | 4x |
| Phase for offline | Zero latency, Linear phase | Zero latency |

- **Real-time** is used while you play and record. Keep it low to save CPU.
- **Offline** is used when your DAW renders or exports. It can be higher, because nothing has to
  run live.
- **Zero latency** (shown as ZL) has the lowest delay, but changes the phase slightly.
- **Linear phase** (shown as LP) keeps the phase untouched, but adds a small delay. Your DAW
  compensates for it.

The button shows the real-time setting. At first it reads "2x LP"; after you change it, it might
read "1x ZL". The bottom of the menu
always shows the real-time latency in samples and milliseconds, whatever mode your DAW is in. After
an export, it also shows how long the last offline render took and at which oversampling.

### The menu

Click the three-line icon (10) to open the menu.

| Item | What it does |
|---|---|
| **Settings > UI Scale** | Sets the window size: 75%, 85%, 100%, 150% or 200%. |
| **Settings > GPU Acceleration** | Draws the window with your graphics card (ticked) or in software (not ticked). Only shown when your system offers both. |
| **Settings > Animations** | When ticked, knobs and switches glide smoothly to new values, for example when a preset loads. Untick it to make them jump at once. |
| **Settings > Save Settings as Default…** | Saves the current oversampling, UI scale, GPU acceleration and animation settings for new instances of every ClouDSP plugin. It asks first. |
| **Copy A to B** | See [A/B compare](#ab-compare). |
| **Open Preset Folder** | Shows your preset folder in your file manager. |
| **Change Preset Folder…** | Chooses another folder for your presets. Your old presets stay where they are. |
| **Manual** | Opens this manual. |
| **Report a Problem…** | Opens a new issue page on GitHub with details about your system filled in, and copies the same details to the clipboard. You need a free GitHub account to send it. |
| **About** | Shows the version, build date, plugin format, system and DAW. **Check for Updates** (or a click on the version) asks GitHub whether a newer version exists and offers to open its release page, which links to the download on Gumroad. **GitHub** opens the plugin's page on GitHub, **Copy Info** copies the details, and **Licences & Credits** lists the open-source software inside the plugin. |
| **Support Development…** | Opens a page about supporting the project. |

**Privacy.** The plugin only goes online when you click **Check for Updates**, **Report a
Problem**, **GitHub**, **Support Development**, or a link in the About box. Nothing is sent when
the plugin loads, and nothing is checked in the background.

**Where the window settings are kept.** Oversampling, UI Scale, GPU Acceleration and Animations
are settings for your computer, not for a song. They are not saved in projects or presets. Each new
instance of the plugin starts with the settings saved by **Save Settings as Default** (or the
built-in ones), and a project you open later uses them too. To keep a change for the future, use
**Save Settings as Default**.

---

## 7. Presets

![The preset browser](images/preset-browser.png)

Click the preset name to open the preset browser. Folders open to the side when you point at them.
A tick marks the preset that is loaded. Point at a preset to read its notes, if it has any.

- When no preset is loaded, the bar shows **-init-**.
- A `*` and an underline after the name mean you have changed something since loading it.
- The arrows left of the name load the previous or next preset in the same folder.

At the bottom of the browser:

- **Initialize Preset** sets every control to its built-in starting value (no compression) and
  clears the preset name.
- **Save…** opens a form with a **Name**, optional **Notes** and a **Folder**. New presets go to
  the `User` folder unless you pick another. If the name already exists, you are asked before it
  is replaced.
- **Delete** deletes the loaded preset, after asking. The file goes to the Recycle Bin (Windows)
  or the Trash (macOS).

### What a preset holds

A preset holds PEAK REDUCTION, GAIN, the COMPRESS / LIMIT switch, Side-chain High, the In and Out
trims, Link and Mix. It does not hold Power, the meter position, A/B, oversampling, or the window
settings.

### The Default preset

A new instance of the plugin loads the preset called **Default** from the top of your preset
folder. The factory Default has every control at its built-in starting value, the same as
**Initialize Preset**: it does not compress until you turn PEAK REDUCTION up.

To start every new instance your own way, save a preset named "Default" in the top folder (not in
a subfolder) and replace the old one. If there is no Default preset, the plugin starts with the
built-in values.

A project you saved earlier always restores its own settings. It never loads Default.

### Your preset folder

Presets are ordinary files ending in `.aspreset`, in `Documents/ClouDSP/ASP LA-AA/Presets`. You can
copy them to another computer, share them, and sort them into your own folders. The browser lists
up to 1000 presets, in folders up to 10 levels deep.

The factory presets are copied into the folder when the plugin starts and finds no `Default`
preset there. Existing files are never overwritten. To get back factory presets you deleted, move
or rename `Default.aspreset` and open the plugin again.

### Factory presets

**Default** is the starting point with no compression. The others are grouped by what they are
for. Treat them as starting points and adjust to your material: how much a preset compresses
depends on how loud your track is.

The factory presets are tuned for a track at about **-18 dBFS RMS**. If your track is hotter or
quieter, set the **In** trim (Input Trim) to match, rather than turning PEAK REDUCTION.

**Vocals**: lead, backing, rap and spoken vocals, from a light touch to parallel density.
Velvet Lead Vocal, Vocal Peak Catcher, Pop Vocal Up Front, Feather Ballad Vocal,
Backing Vocal Stack, Steady Rap Vocal, Soft-Ess Vocal, Thick Vocal Parallel, Steady Voice-Over.

**Bass**: bass DI, miked bass amp and upright bass.
Even Bass DI, Rock Bass Hold, Warm Bass Amp, Upright Bass Pluck.

**Guitar**: acoustic and electric guitar, from strumming to sustained lead notes.
Even Acoustic Strum, Light Fingerpicked Gtr, Electric Rhythm Hold, Clean Lead Sustain.

**Keys & Strings**: piano, organ, strings and brass.
Piano Leveller, Steady Organ, Silky Strings, Brass Section Hold.

**Drums**: snare, full kit, overheads and room microphones.
Snare Thwack, Glued Drum Kit, Tamed Overheads, Room Mic Crush, Kit Smash Parallel.

**Bus**: gentle glue for a full mix, a stem or a sub-mix.
Mix Bus Touch, Stem Soft Limit.

**Chains**: for use before or after a fast compressor.
Smooth Before Fast Comp, Smooth After Fast Comp.

**Creative**: effect returns, heavy drive and tube colour.
Reverb Tail Swell, Tamed Delay Return, Low-End Grit Smash, Tube Colour Only,
Guitar Bloom Parallel.

The factory presets also appear in your DAW's own preset (program) list, in the order above. Your
own presets do not.

---

## 8. Mouse and keyboard

| Action | What happens |
|---|---|
| **Drag up or down** | Turns a knob or the Side-chain High screw. Up turns it clockwise. |
| **Mouse wheel** | Turns a knob. On the panel, one step is 1 on PEAK REDUCTION and GAIN, and 0.1 on Side-chain High. |
| **Hover** | Shows the exact value of a control. |
| **Double-click** | Opens a box where you type a value. Press Enter to apply. Press Esc, or click elsewhere, to cancel. Works on the knobs and the screw. |
| **Alt + click** | Resets a control to its built-in starting value. On the meter selector it goes back to GAIN REDUCTION. Holding Alt during a drag holds the starting value. |
| **Ctrl + drag** (Cmd on a Mac) | Fine adjustment, at one tenth of the speed. On the panel knobs, the screw and the top bar knobs. |
| **Shift + drag** | Snaps to round values: steps of 10 on PEAK REDUCTION and GAIN, whole numbers on Side-chain High, 1 dB steps on In and Out, 10% steps on Mix. |
| **Right-click** | Opens your DAW's own menu for that control (for automation and similar), where the DAW offers one. Some DAWs have none; then nothing happens. |

Switches (COMPRESS / LIMIT and Power) change with a click. Drag the meter selector to move it to
another position.

You can press or release Shift, Ctrl and Alt in the middle of a drag; the knob does not jump. If
you hold more than one, the one you pressed last counts.

### Typing values

The type-in box understands units and simple maths:

- A plain number: `45`.
- A unit: `3 dB`, `50%`. Units are optional.
- Sums: `30+5`, `90/2`, with `+ - * /` and brackets.
- A change to the current value: start with a doubled sign. `++5` adds 5, `--5` takes 5 away,
  `**2` doubles, `//2` halves.

Values outside a control's range are set to the nearest allowed value. PEAK REDUCTION and GAIN
round to whole numbers.

---

## 9. Starting points

These are places to start, not rules. How much PEAK REDUCTION you need depends on how loud your
track is, so the settings below are given as gain reduction on the meter (GAIN REDUCTION view).
Turn PEAK REDUCTION until the meter shows the amount, then set GAIN. Always compare with the plugin
off at equal loudness.

**Vocal: even and present**

- COMPRESS, 3 to 6 dB of reduction on the loud phrases.
- If "s" sounds jump out, turn Side-chain High up slowly and re-check the reduction.
- Preset: **Velvet Lead Vocal**.

**Bass: every note at the same level**

- COMPRESS for a round sound, LIMIT for a tighter one; 6 to 10 dB of reduction.
- Keep Side-chain High at 0, so the low notes drive the compression.
- Preset: **Rock Bass Hold**.

**Drum bus or room microphones: dense and big**

- LIMIT, heavy reduction, then **Mix** about 50% to bring back the attacks.
- Preset: **Kit Smash Parallel**.

**Mix bus: gentle glue**

- COMPRESS, 1 to 3 dB of reduction.
- If the low end makes the mix pump, raise Side-chain High a little.
- Preset: **Mix Bus Touch**.

**De-essing**

- COMPRESS, PEAK REDUCTION about 70, Side-chain High high, so mainly the bright "s" sounds trigger
  reduction.
- Preset: **Soft-Ess Vocal**.

---

## 10. How it measures

UADx LA-2A, Relic RF-2A and Analog Obsession LALA are trademarks of their respective owners. They
are named only to say what was measured; their owners have not endorsed or reviewed this plugin.

These graphs come from our own test tones (1 kHz unless stated), run through the finished plugin at
48 kHz. They show what the plugin does, so you know what to expect. Each graph answers one
question, and the text under it says how to read it. Four plugins are measured the same way and
drawn together: ASP LA-AA 1.1.0, UADx LA-2A 1.0.13, Relic RF-2A 0.5.5 and Analog Obsession LALA
3.1.0. Unless a graph says otherwise, the plugin is otherwise at its start values.

**How the levels were matched.**
- GAIN was set so that a quiet 1 kHz tone (-50 dBFS, PEAK REDUCTION 0) comes out +5.5 dB louder on
  all four. That is GAIN 30 on ASP LA-AA and UADx LA-2A, GAIN 51.9 on Relic RF-2A and GAIN 43.9 on
  Analog Obsession LALA. At GAIN 30 the last two give -5.1 dB and -0.1 dB.
- PEAK REDUCTION is at the same printed number on every plugin (0, 40, 60, 80).

**What could not be set exactly the same.**
- The same PEAK REDUCTION number does not give the same squeeze. At a 0 dBFS tone and PEAK REDUCTION
  60, gain reduction in COMPRESS is 20.1 dB (ASP LA-AA), 20.3 dB (UADx LA-2A), 20.0 dB (Relic
  RF-2A) and 14.3 dB (Analog Obsession LALA). In LIMIT it is 23.3, 23.1, 21.7 and 27.1 dB. We read
  the RF-2A and LALA dials as 0 to 100 straight across their travel; their panel text was not read.
- The mode switch of Analog Obsession LALA has no text. We named its two positions by how they
  behave: the one that settles near 2:1 is called COMPRESS here, the one near 20:1 is called LIMIT.
- On Relic RF-2A, Auto Gain was turned off, because it would hide the compression. Its other
  controls stayed at their defaults.
- Oversampling is off on all four.

**ASP LA-AA was tuned toward UADx LA-2A**, so those two lying close together on the graphs is by
design. It does not show that either is close to a real unit.

### How hard does COMPRESS squeeze loud sounds?

![Output level against input level in COMPRESS mode](images/1-compress-curves.png)

Follow a line from left to right (input level in dBFS, output level in dBFS). Where it bends away
from the grey dashed line, the compressor starts to turn the sound down. The higher PEAK REDUCTION
is, the earlier and harder it bends.

- With PEAK REDUCTION 0 nothing is compressed: a 0 dBFS tone in comes out at about +4.4 dBFS.
- With 40, 60 and 80, the same tone comes out at about -8.3, -14.6 and -24.3 dBFS.
- At +12 dBFS in, PEAK REDUCTION 40 gives about -5.6 dBFS out, against +6.0 dBFS with no
  compression.
- Left panel, all four plugins at PEAK REDUCTION 60: ASP LA-AA, UADx LA-2A and Relic RF-2A lie
  almost on top of each other (20.1, 20.3 and 20.0 dB of reduction at 0 dBFS in). Analog Obsession
  LALA bends less and keeps rising (14.3 dB). The right panel shows ASP LA-AA alone at three
  settings.

### How hard does LIMIT hold back loud sounds?

![Output level against input level in LIMIT mode](images/2-limit-curves.png)

As on the COMPRESS graph, but in LIMIT the lines go almost flat once they bend. Over a wide range,
loud sounds come out at about the same level. At PEAK REDUCTION 60, the output stays between
-19.5 and -17.8 dBFS while the input goes from -20 to +12 dBFS. At PEAK REDUCTION 80 the output
creeps up again above 0 dBFS in. This is part of how the limiter behaves.

In the left panel (all four at PEAK REDUCTION 60), ASP LA-AA and UADx LA-2A stay flat. Relic RF-2A
keeps creeping up, by about 3 dB from -10 to +12 dBFS in. Analog Obsession LALA bends earlier and
sits about 4 dB lower. At 0 dBFS in the reductions are 23.3, 23.1, 21.7 and 27.1 dB (in the order
ASP, UADx, RF-2A, LALA).

### How fast does the compression let go after a loud note stops?

![Gain reduction after a loud note stops](images/3-release-over-time.png)

The left panel shows the quick first part: about half of the gain reduction is gone after 100 ms.
The right panel shows the slow tail, which takes several seconds to reach zero. In our test, 15.4 dB
of gain reduction falls to 2.3 dB after 0.5 s, 1.1 dB after 1 s, 0.33 dB after 2 s and 0.02 dB after
5 s. A short note and a long note give the same curve within 0.06 dB on all four plugins.

The other three plugins, after a note that left 15.5 dB (UADx LA-2A), 15.6 dB (Relic RF-2A) and
11.2 dB (Analog Obsession LALA) of reduction:

| Plugin | Left after 0.5 s | Left after 2 s |
|---|---|---|
| ASP LA-AA 1.1.0 | 2.29 dB | 0.33 dB |
| UADx LA-2A 1.0.13 | 2.33 dB | 0.55 dB |
| Relic RF-2A 0.5.5 | 2.09 dB | 0.17 dB |
| Analog Obsession LALA 3.1.0 | 9.06 dB | 2.68 dB |

ASP LA-AA, UADx LA-2A and Relic RF-2A have a slow tail of a few seconds. Relic RF-2A drops faster
at the start. Analog Obsession LALA has no slow tail: it falls at a steady rate of about 4.2 dB per
second and is fully back after about 2.7 s.

### How much distortion does it add as the input gets louder?

![Distortion against input level](images/4-distortion.png)

Higher means more distortion (THD, in percent). The dashed lines (no compression, PEAK REDUCTION 0)
jump up in the shaded area, where the output starts to clip. With no compression, distortion passes
1 % at -3 dBFS in. The solid lines (PEAK REDUCTION 60) stay near 1.5 %, because the compression
keeps the output level down. So if you want clean sound on loud input, use some PEAK REDUCTION.
If you want the clipping, set PEAK REDUCTION to 0 and drive the input.

Where 1 % distortion is reached (100 Hz and 1 kHz give the same points):

| Plugin | PEAK REDUCTION 0 | PEAK REDUCTION 60 (100 Hz) |
|---|---|---|
| ASP LA-AA 1.1.0 | -3 dBFS in | -22 dBFS in |
| UADx LA-2A 1.0.13 | -3 dBFS in | -23 dBFS in |
| Relic RF-2A 0.5.5 | -6 dBFS in | -20 dBFS in |
| Analog Obsession LALA 3.1.0 | -1 dBFS in | -1 dBFS in |

Analog Obsession LALA stays very clean until the input itself is loud.

### Which overtones does it add to a bass note?

![Added harmonics on a 100 Hz note](images/5-harmonics.png)

Each bar is how far an overtone (a harmonic) sits below the 100 Hz note, so a shorter bar is
quieter. The 3rd harmonic is the strongest overtone, about 37 dB below the note. The 2nd is about
56 dB below, the 4th about 71 dB below and the 5th about 53 dB below. This is the gentle tube
colour. These bars are for a -12 dBFS note at PEAK REDUCTION 60.

The same note on the others, 2nd and 3rd harmonic below the note: UADx LA-2A -57 dBc and -37 dBc,
Relic RF-2A -41 dBc and -32 dBc, Analog Obsession LALA -72 dBc and -75 dBc (ASP LA-AA -56 dBc and
-37 dBc). The plugins compress this note by different amounts, and more compression gives more
overtones.

### Other numbers

| What | Measured |
|---|---|
| Input for 10 dB of gain reduction, PEAK REDUCTION 100 | about -31 dBFS |
| Input for 10 dB of gain reduction, PEAK REDUCTION 70 | about -17 dBFS |
| Ratio, COMPRESS | about 5:1 |
| Ratio, LIMIT | about 9:1 at 10 dB of reduction, rising to about 12:1 at 15 dB |
| Release, first stage | about half of the reduction gone in 35 ms |
| Harmonics at 10 dB of reduction, PEAK REDUCTION 100 | second about -77 dBc, third about -54 dBc |
| Side-chain at flat (Side-chain High 0) | 100 Hz causes about 1.6 dB more reduction than 1 kHz |

- **The model is built from the original hardware:** its circuit and published measurements of real
  units, with UADx LA-2A 1.0.13 as a main reference beside them. Everything here is a measurement of
  the plugin and of three other software plugins next to it. The numbers do not show how close it is to any particular
  unit.
- Old hardware units differ from each other: their optical cells age and their tubes vary. A real
  unit can compress more or less than this plugin at the same knob settings.
- The ratio of an optical compressor is not fixed: it changes with level and with the recent
  history of the signal. The ratios above are for steady tones and are a guide only.
- The meter readings follow the cell and are a guide, not an exact measurement (see
  [The meter](#the-meter)).
- Graphs stop at +12 dBFS, the loudest level where the UADx LA-2A readings stay usable.
- Method: steady sine tones, levels in dBFS at the plugin input, 1 kHz unless stated.

More graphs are on the project's [GitHub page](https://github.com/cloudsp-audio/asp-la-aa).

---

## 11. Troubleshooting and questions

**The plugin does not show up in my DAW.**
Check that the file is in the right folder (see [Installing](#2-installing)), then rescan plugins
in your DAW or restart it. Make sure your DAW supports the format you installed (VST3 or CLAP).

**macOS will not open the plugin, or warns about an unidentified developer.**
Run the Terminal commands in [macOS: first start](#macos-first-start).

**Nothing happens when I turn PEAK REDUCTION up.**
Your track may be too quiet to reach the compression. Turn PEAK REDUCTION further, or turn the
**In** trim up. Check that the meter is on GAIN REDUCTION and that Power is on.

**The level keeps dropping after loud parts.**
This is the slow second stage of the release, and it is by design (see
[the release](#5-why-it-sounds-smooth-the-release)). Turn PEAK REDUCTION down a little if it is too
much.

**Can I set the attack and release?**
No. On this kind of compressor the optical cell sets them, and that is a large part of its sound.

**It compresses more than the hardware I know.**
Optical cells lose sensitivity as they age, so many old units compress less than a fresh one.
Turn PEAK REDUCTION down, or lower the **In** trim.

**Does the stereo image shift?**
No. On stereo tracks both sides are always reduced together.

**The window is too small or too big.**
Open the menu and choose another **UI Scale**. To keep it for new instances, use **Save Settings
as Default**.

**The window looks wrong, flickers or feels slow.**
Open the menu and switch **GPU Acceleration** off (or on). If the window still feels slow, untick
**Animations**.

**The plugin uses too much CPU.**
Set the **Real-time** oversampling to 1x. You can keep **Offline** higher for a clean export.

**The sound is delayed.**
Linear-phase oversampling adds a small delay. The menu shows the exact latency, and your DAW
should compensate. Choose **Zero latency** if you need no delay at all, for example while
recording.

**My level jumps when I turn the plugin on.**
Compression lowers the level. Match it with **GAIN** or the **Out** trim.

**My saved project opens with different oversampling or window size.**
These are computer settings, not project settings (see [The menu](#the-menu)). Set them as you like
and use **Save Settings as Default**.

**Right-click does nothing.**
Right-click opens your DAW's own menu for a control, and some DAWs have none. Use double-click to
type a value and Alt + click to reset.

**My factory presets are gone.**
See [Your preset folder](#your-preset-folder) for how to get them back.

**Does the plugin go online?**
Only when you click an item that needs the internet, such as **Check for Updates**. See
[The menu](#the-menu).

**How do I report a problem or ask for a feature?**
Use **Report a Problem…** in the menu, or open an issue on the
[GitHub page](https://github.com/cloudsp-audio/asp-la-aa/issues). Please describe what you
did, what happened and what you expected.

---

## 12. Licence and independence

ASP LA-AA is made by ClouDSP and is free software under the GNU Affero General Public License
version 3 (AGPL-3.0). The source code is on [GitHub](https://github.com/cloudsp-audio/asp-la-aa).
The open-source software it uses, with each licence, is listed in the plugin under
**About > Licences & Credits**.

ASP LA-AA is an independent software model. ClouDSP has no connection to any maker of the hardware
that inspired it, and the plugin is not made, licensed or endorsed by them. The name, graphics and
code are our own.

VST is a registered trademark of Steinberg Media Technologies GmbH.

© 2026 ClouDSP.
