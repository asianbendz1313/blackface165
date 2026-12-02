# Blackface 165

A circuit-based amp model of the 1964–67 blackface Bassman (AB165) **Normal channel**, as a
standalone Mac app (plus AU / VST3 plugins for later).

## What's modeled (values from the AB165 schematic)

| Stage | How it's modeled |
|---|---|
| V3A 12AX7, 100k plate, 1.5k / 25µF cathode | Koren triode equations solved against the load line; cathode bypass cap charges under hard playing (bias shift) |
| Tone stack: 100k slope, 250pF / 0.1µF / 0.047µF, 250kA treble & bass, 6.8k mid | Full nodal circuit simulation, including how the plate impedance drives it |
| 1MA volume + 120pF bright cap, V3B Miller capacitance | Same circuit simulation, so Bright fades out as Volume goes up, like the real amp |
| V3B 12AX7 → 220k mixing network | Triode model + circuit sim |
| 12AX7 long-tail inverter (82k / 100k) | Gain + plate-swing limits, slight imbalance |
| 0.1µF / 220k grid networks, 1.5k stoppers | Grid conduction and coupling-cap "blocking" when cranked |
| 2× 6L6GC push-pull, fixed bias ~36 mA | Koren pentode model, plate swing via the OT, ~48 V bias found automatically |
| GZ34 rectifier | Supply sag under load |
| 820Ω / 100Ω negative feedback | Global feedback loop around inverter, power tubes and output transformer |
| Cab | Built-in 2x12 approximation, or load any cab IR (.wav) |

Runs at 4× oversampling to keep distortion clean of aliasing.

## Building (no tools needed on your Mac)

Push this folder to a GitHub repo; the **Build Mac app** action builds it automatically.
Download the `Blackface165-mac` artifact from the run's page.

First launch on macOS (the app isn't notarized by Apple), in Terminal:

```
xattr -dr com.apple.quarantine "/Applications/Blackface 165.app"
```

## Playing

1. Open the app, click **Options → Audio/MIDI Settings**, pick your interface, input 1 as input,
   and set buffer size to 64 or 128 samples. Unmute the input if JUCE shows the feedback warning.
2. Set **Input Trim** so your hardest picking peaks near the top of the meter.
3. Treat Volume like the amp: clean to ~4, edge of breakup around 5–6, cooking from 7 up.

## Not modeled yet

- Bass channel (Deep switch); channel jumping
- Speaker impedance interaction with the output stage
