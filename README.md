# Blackface 165

A circuit-based amp model of the 1964–67 blackface Bassman (AB165) **Normal channel**, as a
standalone Mac app (plus AU / VST3 plugins for later).

## What's modeled (values from the AB165 schematic)

| Stage | How it's modeled |
|---|---|
| V3A 12AX7, 100k plate, 1.5k / 25µF cathode | Koren triode equations solved against the load line; cathode bypass cap charges under hard playing (bias shift) |
| Tone stack: 100k slope, 250pF / 0.1µF / 0.047µF, 250kA treble & bass, 6.8k mid | Full nodal circuit simulation, including how the plate impedance drives it |
| 1MA volume + 120pF bright cap, V3B Miller capacitance | Same circuit simulation, so Bright fades out as Volume goes up, like the real amp |
| V3B 12AX7 → 220k mixing resistor | Triode model |
| V2B 12AX7 mixer stage, 470k plate-to-grid feedback | Feedback solved per sample, including the other channel's mixing leg loading the grid |
| 12AX7 long-tail inverter (82k / 100k) | Gain + plate-swing limits, slight imbalance |
| 0.1µF / 220k grid networks, 1.5k stoppers | Grid conduction and coupling-cap "blocking" when cranked |
| 2× 6L6GC push-pull, fixed bias ~36 mA | Koren pentode model, plate swing via the OT, ~48 V bias found automatically |
| GZ34 rectifier | Supply sag under load |
| 820Ω / 100Ω negative feedback | Global feedback loop around inverter, power tubes and output transformer |
| Cab | Built-in Greenback-style (G12M) 2x12 voicing, or load any cab IR (.wav) |

## Effects

| Section | What it is |
|---|---|
| FET Compressor (first pedal) | 1176-style: fixed threshold, Input / Output, Attack and Release 1–7 (faster clockwise, ~800 µs–20 µs attack, ~1.1 s–50 ms release), Ratio 4/8/12/20 and All (all buttons in), Parallel mix, gain-reduction meter |
| Clean Boost (second pedal) | Single-transistor clean boost (EHX LPB-1 style, 2N5088, 9 V): up to +20 dB, coupling-cap low trim, soft rail clipping when pushed |
| JFET Preamp pedal (third pedal, into the amp) | Modeled on the Benson Preamp (via the documented "Son of Ben" parts list): three J201 stages on 9 V, biased like the build doc (Q1 ~5.2 V, Q2/Q3 4.0 V drains); Drive (A1M between Q1 and Q2), dual-gang Bass high-pass, Treble low-pass, Volume. Clean boost at low Drive, overdrive around noon, fuzz at the top |
| Delay (after the cab) | Tap tempo or DAW tempo sync; 1/2, 1/4, dotted 1/4, 1/4 triplet, 1/8, dotted 1/8, 1/8 triplet, 1/16; Feedback, Tone (darkens repeats), Mix |
| Plate Reverb (last) | Dattorro plate algorithm, stereo output; Decay, Pre-delay, Tone, Mix |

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
2. Input calibration: 0 dB Input Trim assumes full scale on your interface = 2 V at the guitar jack, which matches a typical Hi-Z input (e.g. SSL 2+ MKII) with the gain around 11 o'clock and hard strums reaching the yellow LEDs. Use Input Trim (±24 dB) if your interface or pickups differ.
3. Treat Volume like the amp: clean to ~4, edge of breakup around 5–6, cooking from 7 up.
4. Tap the **TAP** button in quarter notes (2+ taps) to set the delay tempo; pick the subdivision from the menu.

## Not modeled yet

- Bass channel (Deep switch); channel jumping
- Speaker impedance interaction with the output stage
