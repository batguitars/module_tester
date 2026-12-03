# Module tester manual

The six buttons select a page. Press the button of the current page again for its
next sub-page; after the last one, it goes back to the first. The title, for example
`TUNER 2/4`, is shown for a short time.

Turn the encoder to move between lines, click to edit a value, and click again when
done. Settings are saved when you finish editing. Turn the encoder faster to change
`tempo`, the CV `level` and `freq.` in larger steps. While editing, the button of the
current page cancels: the previous value is restored. The button of another page keeps
the value, as a click does. On some lines a click starts or stops something
(marked **click** below). Each page opens at the sub-page and line where you left it.
At power-on, the module opens the last sub-page that was shown for more than 2 seconds.

`--` instead of a value means that it has no effect with the other settings: for example
the `level` of the CV output when `mode` is not `fixed`. It can still be edited: click to
see the value.

The mark at the left of the selected line shows what a click does: `>` edits the value,
a filled triangle does something (start, stop, load...), and a hollow one does nothing. The arrow at
the left of the other line shows that there are more lines above or below.

| Button | Sub-pages |
|---|---|
| Clock out | CLOCK, SETUP, PRESETS |
| Gate out | GATE, PATTERN, BURST |
| CV out | CV, NOTES, CALIBRATE |
| Audio out | AUDIO, ENVELOPE |
| Audio in | FREQUENCY, TUNER, POINTS, DRIFT |
| Gate in | PULSE, CLOCK IN, DELAY, CABLE TEST, MIDI IN |

Outputs: clock, gate, CV (-5V to +5V) and audio. Inputs: gate, audio and MIDI.

## Clock output

### CLOCK

| Line | Function |
|---|---|
| `tempo` | 10 to 240 BPM |
| `resol.` | 1, 4, 8 or 24 pulses per quarter note |
| `divide` | Keep one pulse out of 1 to 64 |
| `swing` | Share of each pair of pulses taken by the first one: 50% (none) to 75% |
| `pulse` | Pulse length, in ms or in % of the period |

### SETUP

| Line | Function |
|---|---|
| `midi` | `on`: follow the MIDI clock |
| `chan.` | MIDI channel used by all the MIDI functions, or `all` |
| `reset` | **Click** twice to restore the default settings. The CV calibration and the presets are kept |

### PRESETS

Each of the 4 presets is a copy of all the settings of the module, including the MIDI
channel, but not of the CV calibration.

| Line | Function |
|---|---|
| `slot` | Preset to load or save: 1 to 4; `used` or `empty` |
| `load` | **Click** to load the preset. This replaces all the current settings |
| `save` | **Click** to save the current settings. If the slot is used, click again (`sure?`) to overwrite it |

## Gate output

### GATE

| Line | Function |
|---|---|
| `period` | 10ms to 10s |
| `pulse` | Pulse length |
| `source` | `period`, `cv step` (each step of the CV), or `manual` |
| `midi` | `gate` or `trigger` from MIDI notes |

### PATTERN

| Line | Function |
|---|---|
| `steps`, `fills` | Euclidean pattern: number of steps, and of steps with a gate |
| `prob.` | Probability of each gate |

### BURST

| Line | Function |
|---|---|
| `fire` | **Click** to send a burst |
| `burst` | Number of pulses sent by `fire` |

## CV output

### CV

| Line | Function |
|---|---|
| `mode` | LFO shapes, arpeggios and scales, `c1 note`, `c3 note`, `fixed` voltage, then more scales: harmonic minor, Dorian, blues, whole tone |
| `level` | Voltage in `fixed` mode, in 50mV steps |
| `period` | Duration of the cycle |
| `range` | ±1, ±2, ±5V, or 0 to +1, +2, +5V |
| `glide` | Glide time |
| `midi` | Note, velocity, pitch bend or modulation wheel to CV. `scale`: notes, moved to the nearest note (the lower one if there are two) of the scale selected by `mode` and `root`; other modes leave the notes unchanged. Only the CV output is changed, not the audio output |

### NOTES

| Line | Function |
|---|---|
| `root`, `octave` | First note and number of octaves of the scales |
| `random` | Random notes, or random voltages for the LFO shapes |
| `step` | Move on each `period`, or on each `gate in` pulse |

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
3. Turn the encoder until the voltmeter is as close as possible. One step is
   about 3mV. `unset?` is shown when the trim is 0; this can also be right.
4. Click to go to the next point. Each trim is saved in the EEPROM.
5. After the last point, the guide ends. To stop earlier, press any page
   button. The guide then starts again from the current point.

## Audio output

### AUDIO

| Line | Function |
|---|---|
| `shape` | Saw, square, triangle, sine or noise |
| `freq.` | Note or frequency |
| `level` | Output level |
| `sweep` | Frequency sweep, 1 to 10s |
| `midi` | MIDI control of the note and gate |

### ENVELOPE

| Line | Function |
|---|---|
| `envel.` | `off`, `gate`, `trigger`, or `att/dec` with the times below |
| `attack`, `decay` | Times |

## Audio input

### FREQUENCY

The first line shows the frequency, the note, or the interval between notes: click
on it and turn to choose. The second line shows the note (or the frequency, if the note
is already on the first line). `too high` means that the signal is above 14kHz (10kHz
when the audio output is noise). It is then ignored, so that it does not disturb the
outputs.

### TUNER and POINTS

Connect CV out to the 1V/octave input of the VCO, and the VCO to audio in. **Click**
on `tune`. The tuner measures 9 notes from 0V to 4V, again and again (about 5s each
time), using the note at 2V as the reference. It is not necessary to tune the VCO.
Calibrate the CV output first: CV steps are 3.6 cents, so each note can be off by
about 2 cents.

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
continues there, and stops on any other sub-page.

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
the second one the change of pitch and the total range (`span`), in cents. It stops on
any other sub-page.

## Gate input

### PULSE

| Line | Function |
|---|---|
| 1st | Period, frequency, or BPM with 1, 4, 8 or 24 pulses per beat (after `@`) |
| 2nd | Pulse duration, or duty cycle |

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
| `midi` | Tempo of the MIDI clock |
| last 4 lines | Last messages on all channels, the most recent first: channel, type and values |
