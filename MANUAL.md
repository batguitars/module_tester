# Module tester manual

Outputs: clock, gate, CV (-5V to +5V) and audio. Inputs: gate, audio and MIDI.

## Using the module

**Pages.** Each of the six buttons selects a page. Press the button of the current page
again for its next sub-page; after the last one, it goes back to the first. The title,
for example `TUNER 2/4`, is shown for a short time. Each page opens at the sub-page and
line where you left it. At power-on, the module shows `Forestcaver 2026`, the version
of the firmware and the type of its chip (`644` or `644P`) for 1.5 seconds. Press a
button or turn the encoder to skip this. It then opens the last sub-page that was shown
for more than 2 seconds. The outputs start at once.

| Button | Sub-pages |
|---|---|
| Clock out | CLOCK, SETUP, PRESETS |
| Gate out | GATE, PATTERN, BURST |
| CV out | CV, NOTES, CALIBRATE |
| Audio out | AUDIO, ENVELOPE |
| Audio in | FREQUENCY, TUNER, POINTS, DRIFT |
| Gate in | PULSE, CLOCK IN, DELAY, CABLE TEST, MIDI IN |

**Lines.** Turn the encoder to move between lines. The mark at the left of the selected
line shows what a click does:

| Mark | Click |
|---|---|
| `>` | Edits the value |
| Filled triangle | Does something: start, stop, load... (marked **click** below) |
| Hollow triangle | Nothing |

An arrow at the left of the other line shows that there are more lines above or below.

**Editing.** Click, turn, and click again when done. The outputs change at once; the
settings are saved when you finish. Turn faster to change `tempo`, `divide`, the CV
`level` and `freq.` in larger steps. While editing:

- the button of the current page cancels (`CANCELLED`): the previous value is restored;
- the button of another page keeps the value, as a click does.

**Busy module.** With a fast signal on the audio input and the slowest settings (short
periods, glide, sweep, envelope), the screen can be updated a little later: the outputs
come first, and never stop.

**Unused lines.** `--` instead of a value means that it has no effect with the other
settings: for example the `level` of the CV output when `mode` is not `fixed`. It can
still be edited: click to see the value.

## Clock output

### CLOCK

| Line | Function |
|---|---|
| `tempo` | 10 to 240 BPM |
| `resol.` | 1, 4, 8 or 24 pulses per quarter note |
| `divide` | Keep one pulse out of 1 to 64 |
| `swing` | Share of each pair of pulses taken by the first one: 50% (none) to 75% |
| `pulse` | Pulse length, in ms or in % of the period. With the MIDI clock, the lengths in % are 1ms |

### SETUP

| Line | Function |
|---|---|
| `midi` | `on`: follow the MIDI clock. `resol.`, `divide` and `pulse` still apply |
| `chan.` | MIDI channel used by all the MIDI functions, or `all` |
| `saver` | Screensaver: `text`, `anim.` (a moving wave), `blank` or `off`. See below |
| `delay` | Time without any action before the screensaver: 1, 2, 5, 10 (default) or 30 minutes, or 1 hour |
| `reset` | **Click** twice (`sure?`) to restore the default settings. The CV calibration and the presets are kept |

**Screensaver.** After the `delay` (10 minutes by default) without a button or the
encoder, the screen shows `Forestcaver` moving slowly, a moving wave, or nothing, as
chosen with `saver`. The backlight stays on: the module can't switch it off. The outputs
don't change. The first press of a button, click or turn only brings the screen back; it
doesn't change anything. It never starts on the Audio in and Gate in pages, so that a
measurement can be watched, nor while a value is edited or the calibration guide is
used. Both settings are part of the presets. Older firmware ignores the saved settings and presets in which `saver` is not
`text` or `delay` is not 10 minutes (it uses its default settings instead), so set them
back before going back to an older version.

### PRESETS

Each of the 4 presets is a copy of all the settings of the module, including the MIDI
channel, but not of the CV calibration.

| Line | Function |
|---|---|
| `slot` | Preset to load or save: 1 to 4; `used` or `empty` |
| `load` | **Click** to load the preset. This replaces all the current settings at once, without asking |
| `save` | **Click** to save the current settings. If the slot is used, click again (`sure?`) to overwrite it |

## Gate output

### GATE

| Line | Function |
|---|---|
| `period` | 10ms to 10s |
| `pulse` | Pulse length, in ms or in % of the period. For MIDI triggers, the lengths in % are 1ms |
| `source` | `period`, `cv step` (each step of the CV), or `manual` |
| `midi` | `gate` (as long as a MIDI note is held) or `trigger` (a pulse for each note), instead of `source` |

### PATTERN

Used when `source` is `period` or `cv step`.

| Line | Function |
|---|---|
| `steps`, `fills` | Euclidean pattern: number of steps, and of steps with a gate |
| `prob.` | Probability of each gate |

### BURST

| Line | Function |
|---|---|
| `fire` | **Click** to send a burst |
| `burst` | Number of pulses sent by `fire`, with the `period` and `pulse` of GATE |

## CV output

The DAC has 3mV steps (3.6 cents at 1V/octave). A voltage that is held, such as a note
or `fixed`, alternates between the two nearest steps, so that it averages to the exact
voltage, to 0.4mV (0.45 cents). This adds a ripple of up to 3mV at 1.2kHz or more:
a VCO doesn't hear it, a voltmeter averages it, and a scope shows it. Moving voltages
(LFOs, glides) are rounded to the nearest step.

### CV

| Line | Function |
|---|---|
| `mode` | See below |
| `level` | Voltage in `fixed` mode, in 50mV steps |
| `period` | Duration of the LFO cycle, or of the whole scale or arpeggio. It is made longer if the notes would be too fast |
| `range` | ±1, ±2, ±5V, or 0 to +1, +2, +5V. For the LFO, and MIDI except notes |
| `glide` | Glide time, 1ms to 5s |
| `midi` | See below |

| `mode` | Output |
|---|---|
| `triangle`, `square`, `ramp up`, `ramp dn`, `sine` | LFO |
| `1oct arp`, `2oct arp` | Jumps between the root and 1 or 2 octaves above |
| `chrm.scl`, `maj.scl`, `min.scl` | Chromatic, major and natural minor scales |
| `maj.pent`, `min.pent` | Pentatonic scales |
| `c1 note`, `c3 note` | 1V, 3V |
| `fixed` | Voltage set by `level` |
| `harm.min`, `dorian`, `blues`, `whole` | Harmonic minor, Dorian, blues and whole tone scales |

| `midi` | Output, instead of `mode` |
|---|---|
| `note` | 1V/octave, with 0V for C2 (note 36) |
| `velocity`, `ptchbend`, `modwheel` | Within the `range` |
| `scale` | As `note`, moved to the nearest note (the lower one if there are two) of the scale selected by `mode` and `root`. The modes other than the major, minor, pentatonic, harmonic minor, Dorian, blues and whole tone scales leave the notes unchanged. The audio output is not changed |

### NOTES

| Line | Function |
|---|---|
| `root` | First note of the scales and arpeggios. C is 1V |
| `octave` | Number of octaves of the scales |
| `random` | Random notes, or random voltages for the LFO shapes |
| `step` | `period`, or `gate in`: each pulse on the gate input plays the next note, or samples the LFO |

### CALIBRATE

| Line | Function |
|---|---|
| `guide` | **Click** to start the calibration guide; shows the number of points with a trim of 0 |
| `cal pt`, `trim` | Calibration of a single point |

The calibration has 41 points, every 0.25V from -5V to +5V. Measure the CV output
with a good voltmeter.

1. Select the first point with `cal pt`. The guide goes up from there to +5V,
   then continues from -5V, so any point will do.
2. Go to `guide` and click. The CV output is held at the voltage on the screen.
3. Turn the encoder until the voltmeter is as close as possible. The trim is shown
   in mV: one step is 0.375mV (1/8 of a DAC step), turning faster moves by about
   1 or 3mV. A voltmeter with a 0.1mV resolution helps. `unset?` is shown when the
   trim is 0; this can also be right.
4. Click to go to the next point. Each trim is saved in the EEPROM.
5. After the last point, the guide ends. To stop earlier, press any page
   button: the trims are kept. The guide then starts again from the current point.

For a single point, edit `cal pt`, then `trim`: the CV output is held at the voltage of
the point. Click to keep the trim, or cancel with the CV out button.

A calibration made with an older firmware (in whole DAC steps) is kept, and converted
when the module starts. Older firmware still finds that calibration, but not the
finer trims.

The DAC also has an error which repeats every 128 steps (0.38V), so the trims of
neighbouring points can differ by 10mV or more. The firmware estimates the size of this
error from the trims, and corrects it between the points. This needs a complete
calibration: it is off when more than 10 points have a trim of 0. The size is updated
when a trim is saved.

## Audio output

### AUDIO

| Line | Function |
|---|---|
| `shape` | Saw, square, triangle, sine or noise |
| `freq.` | 10Hz to 5kHz, or a note |
| `level` | Output level, in 5% steps |
| `sweep` | Repeated sweep from 20Hz to 10kHz, in 1 to 10s |
| `midi` | `note`: the pitch follows the MIDI notes. `gate`: the sound is on while a note is held. `on`: both |

### ENVELOPE

| Line | Function |
|---|---|
| `envel.` | See below |
| `attack`, `decay` | Times of `att/dec`, 1ms to 5s |

| `envel.` | Sound |
|---|---|
| `off` | Always on, unless `midi` is `gate` or `on` |
| `gate` | On while the gate input is high, unless `midi` is `gate` or `on` |
| `trigger` | Decay, for each pulse on the gate input |
| `att/dec` | Attack and decay, for each pulse on the gate input, and each MIDI note if `midi` is `gate` or `on` |

## Audio input

### FREQUENCY

The first line shows the frequency, the note and cents, or the interval between the last
two notes in cents: click on it and turn to choose. The second line shows the note (or
the frequency, if the note is already on the first line). The note is `----` when there
is no signal, and outside of the MIDI range: below 8Hz or above 12.9kHz.

`too high` means that the signal is above 14kHz (10kHz when the audio output is noise).
It is then ignored, so that it does not disturb the outputs, until it is below 12kHz
(8kHz).

### TUNER and POINTS

Connect CV out to the 1V/octave input of the VCO, and the VCO to audio in. **Click**
on `tune`. The tuner measures 9 notes from 0V to 4V, again and again (about 5s each
time), using the note at 2V as the reference. It is not necessary to tune the VCO.
Calibrate the CV output first. The notes are 0.5V apart (0V, 0.5V, 1V...), at
calibration points: each is then within about half a cent, depending on the voltmeter.
Voltages between the calibration points are less accurate (a few mV).

A self-oscillating filter can be measured in the same way: connect CV out to its V/oct
input and its output to audio in, and turn the resonance up until it oscillates.

| Line | Function |
|---|---|
| `tune` | Voltage being measured, and tracking error in cents per volt (best-fit line) |
| 2nd | What to do, see below, and the largest error, for example `w-25ct` |
| `worst` | Largest error, and its voltage |
| `ends` | Errors at 0V and 4V |
| `moved` | Change of the 2V note during the pass. Up to 20 cents is taken as drift, and removed |

The POINTS sub-page shows the error of each note, and the pitch in Hz for 2V. Tuning
continues there, and stops on any other sub-page. It can only be started on TUNER.

| 2nd line | Meaning |
|---|---|
| `scale ok` | Within 1 cent per volt |
| `scale up`, `scale dn` | The VCO needs more, or less, change per volt |
| `moving` | The pitch moved too much: wait for the next pass |
| `no CV?` | The pitch does not follow the CV |
| `no signal` | Nothing on audio in |
| `unstable` | The 2V note is not steady |
| `too high` | The 2V note is too high for the input |

Notes marked `unstable`, `too high` or `----` are left out of the results. Slow
vibrato is not always detected.

### DRIFT

**Click** on `drift`. The CV is held at 2V. The first line shows the elapsed time, and
the second one the change of pitch and the total range (`span`), in cents. They remain
on the screen after stopping. It stops on any other sub-page.

## Gate input

### PULSE

| Line | Function |
|---|---|
| 1st | Click and turn to choose: period, frequency, or BPM with 1, 4, 8 or 24 pulses per beat (after `@`) |
| 2nd | Click and turn to choose: pulse duration, or duty cycle |

### CLOCK IN

All the pulses since the gate input page was selected. **Click** on any of these lines to
start again, for example after moving a cable.

| Line | Function |
|---|---|
| `avg.` | Average period, or average tempo when PULSE shows BPM |
| `min.`, `max.` | Shortest and longest periods |
| `jitter` | Difference between them. 0.03ms or so is the resolution of the input. With swing, this is not jitter |

### DELAY

Connect gate out to the module, and the gate output of the module to gate in. This
measures the delay of the answer to each gate output pulse, since the gate input page
was selected. **Click** on any of these lines to start again. The gate period must be
longer than the delay.

| Line | Function |
|---|---|
| `last` | Last delay; `----` if there was no answer within 1.7s |
| `avg.`, `min.`, `max.` | Average, shortest and longest delays (resolution: 0.03ms) |
| `miss` | Pulses without an answer / all the pulses. Stops counting after 40000 answers or 50000 misses |

### CABLE TEST

**Click** on `test`. Each output sends a different signal (the CV output is ±5V), and
the tester shows which one is connected to each input. Disconnect sensitive modules.

| Line | Function |
|---|---|
| `test` | Interruptions of the gate (`g`) and audio (`a`) inputs, up to 99 |
| 2nd | Signal on the gate input (`G`) and on the audio input (`A`) |
| `gate found`, `aud. found` | All the signals found so far: Clock, Gate, V (CV), Audio |

Only the presence of the signals is tested, not their levels. The test stops on
any other sub-page.

### MIDI IN

| Line | Function |
|---|---|
| `midi` | Tempo of the MIDI clock, measured over 2 beats |
| last 4 lines | Last messages on all channels, the most recent first: channel, type and values |

| Type | Values |
|---|---|
| `on`, `off` | Note, and velocity for `on` |
| `pat`, `aft` | Polyphonic (note, pressure) and channel aftertouch |
| `cc` | Controller, value |
| `prog` | Program, from 1 |
| `bend` | -8192 to +8191 |
| `start`, `cont.`, `stop`, `sysex`... | System messages. Clock and active sensing are not shown |
