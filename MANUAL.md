# Module tester manual

The six buttons select a page. Turn the encoder to move between lines, click to
edit a value, and click again when done. Settings are saved when you finish
editing. Turn the encoder faster to change `tempo`, `level` and `freq.` in larger
steps. The button of the current page ends editing. Each page opens at the line where
you left it. On some lines a click starts or stops something instead (marked
**click** below).

Outputs: clock, gate, CV (-5V to +5V) and audio. Inputs: gate, audio and MIDI.

## Clock output

| Line | Function |
|---|---|
| `tempo` | 10 to 240 BPM |
| `resol.` | 1, 4, 8 or 24 pulses per quarter note |
| `divide` | Keep one pulse out of 1 to 64 |
| `swing` | Share of each pair of pulses taken by the first one: 50% (none) to 75% |
| `pulse` | Pulse length, in ms or in % of the period |
| `midi` | `on`: follow the MIDI clock |
| `chan.` | MIDI channel used by all the MIDI functions, or `all` |
| `reset` | **Click** twice to restore the default settings. The CV calibration is kept |

## Gate output

| Line | Function |
|---|---|
| `period` | 10ms to 10s |
| `pulse` | Pulse length |
| `source` | `period`, `cv step` (each step of the CV), or `manual` |
| `steps`, `fills` | Euclidean pattern: number of steps, and of steps with a gate |
| `prob.` | Probability of each gate |
| `burst` | Number of pulses sent by `fire` |
| `fire` | **Click** to send a burst |
| `midi` | `gate` or `trigger` from MIDI notes |

## CV output

| Line | Function |
|---|---|
| `mode` | LFO shapes, arpeggios and scales, `c1 note`, `c3 note`, or `fixed` voltage |
| `level` | Voltage in `fixed` mode, in 50mV steps |
| `period` | Duration of the cycle |
| `random` | Random notes, or random voltages for the LFO shapes |
| `step` | Move on each `period`, or on each `gate in` pulse |
| `root`, `octave` | First note and number of octaves of the scales |
| `glide` | Glide time |
| `range` | ±1, ±2, ±5V, or 0 to +1, +2, +5V |
| `midi` | Note, velocity, pitch bend or modulation wheel to CV |
| `cal pt`, `trim` | Calibration of a single point (see below) |
| `guide` | **Click** to start the calibration guide; shows the number of points with a trim of 0 |

### Calibrating the CV output

The calibration has 41 points, every 0.25V from -5V to +5V. Measure the CV output
with a good voltmeter.

1. Select the first point with `cal pt`. The guide goes up from there to +5V,
   then continues from -5V, so any point will do.
2. Go to `guide` and click. The CV output is held at the voltage on the screen.
3. Turn the encoder until the voltmeter is as close as possible. One step is
   about 3mV. `unset?` is shown when the trim is 0; this can also be right.
4. Click to go to the next point. Each trim is saved in the EEPROM.
5. After the last point, the guide ends. To stop earlier, select a page with a
   button. The guide then starts again from the current point.

## Audio output

| Line | Function |
|---|---|
| `shape` | Saw, square, triangle, sine or noise |
| `freq.` | Note or frequency |
| `envel.` | `off`, `gate`, `trigger`, or `att/dec` with the `attack` and `decay` times |
| `sweep` | Frequency sweep, 1 to 10s |
| `level` | Output level |
| `midi` | MIDI control of the note and gate |

## Audio input

The first line shows the frequency, the note, or the interval between notes: click
on it and turn to choose. `too high` means that the signal is above 15kHz (11kHz
when the audio output is noise). It is then ignored, so that it does not disturb the
outputs.

### VCO tuner

Connect CV out to the 1V/octave input of the VCO, and the VCO to audio in. **Click**
on `tune`. The tuner measures 9 notes from 0V to 4V, again and again (about 5s each
time), using the note at 2V as the reference. It is not necessary to tune the VCO.
Calibrate the CV output first: CV steps are 3.6 cents, so each note can be off by
about 2 cents.

| Line | Function |
|---|---|
| `tune` | Voltage being measured |
| `scale` | Tracking error, in cents per volt (best-fit line) |
| `worst` | Largest error, and its voltage |
| `adjust` | What to do, see below |
| `ends` | Errors at 0V and 4V |
| `moved` | Change of the 2V note during the pass. Up to 20 cents is taken as drift, and removed |
| `0.0V` to `4.0V` | Error of each note; pitch in Hz for 2V |

| `adjust` | Meaning |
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

### Drift

**Click** on `drift`. The CV is held at 2V. `drift` shows the elapsed time, `now` the
change of pitch, and `span` the total range. The tuner and drift stop when another
page is selected.

## Gate input

| Line | Function |
|---|---|
| 1st | Period, frequency, or BPM with 1, 4, 8 or 24 pulses per beat (after `@`) |
| 2nd | Pulse duration, or duty cycle |

### Trigger delay

Connect gate out to the module, and the gate output of the module to gate in. This
measures the delay of the answer to each gate output pulse, since this page was
selected. **Click** on any of these lines to start again. The gate period must be
longer than the delay.

| Line | Function |
|---|---|
| `lat.` | Last delay; `----` if there was no answer within 1.7s |
| `lavg`, `lmin`, `lmax` | Average, shortest and longest delays (resolution: 0.03ms) |
| `miss` | Pulses without an answer / all the pulses. Stops counting after 40000 answers or 50000 misses |

### Clock analysis

All the pulses since this page was selected. **Click** on any of these lines to
start again, for example after moving a cable.

| Line | Function |
|---|---|
| `avg.` | Average period, or average tempo when the first line shows BPM |
| `min.`, `max.` | Shortest and longest periods |
| `jit.` | Difference between them. 0.03ms or so is the resolution of the input. With swing, this is not jitter |

### Cable and self test

**Click** on `test`. Each output sends a different signal (the CV output is ±5V), and
the tester shows which one is connected to each input. Disconnect sensitive modules.

| Line | Function |
|---|---|
| `gate`, `aud.` | Signal on this input, then all the signals found so far: Clock, Gate, V (CV), Audio |
| `drops` | Interruptions of the gate (`g`) and audio (`a`) inputs, up to 99 |

Only the presence of the signals is tested, not their levels. The test stops when
another page is selected.

### MIDI monitor

| Line | Function |
|---|---|
| `midi` | Tempo of the MIDI clock |
| last 4 lines | Last messages on all channels, the most recent first: channel, type and values |
