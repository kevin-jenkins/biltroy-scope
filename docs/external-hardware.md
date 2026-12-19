# Measuring outboard hardware

Biltroy Scope measures anything between its two instances, and that includes a piece of
outboard gear patched into your interface. Put the gear on the track through your host's
external-effect insert, with a Scope before it and a Scope after it. Scope finds the round
trip's delay from the audio, as it does a plugin's, so there is nothing to type in.

This page covers Cubase's External FX in detail, then Logic and Pro Tools.

## What you need

- An audio interface with a spare output and a spare input, and two cables to patch the gear
  between them.
- A host with an external-effect insert: Cubase's **External FX** (Cubase Pro; check that your
  edition has it), Logic's **I/O** plugin, or Pro Tools' **hardware insert**.
- Biltroy Scope on the track twice: one instance in the slot before the external effect and
  one in the slot after it.

## Set it up in Cubase

1. **Patch the gear.** Connect an interface output to the gear's input, and the gear's output
   to an interface input. Use a stereo pair for stereo gear.
2. **Make the External FX.** Open **Studio > Audio Connections**, go to the **External FX**
   tab and click **Add FX**. Name it, choose mono or stereo to match the gear, and pick the
   send (the interface output you patched) and the return (the interface input).
3. **Insert it.** On an audio track, put Biltroy Scope in an insert slot, the External FX
   you made in the next slot down, and a second Biltroy Scope in the slot after that.
4. **Set the roles by hand.** In the first Scope's window choose **Pre** on its role switch;
   in the second, **Post**. Cubase reports the external effect's delay as plugin latency,
   and with latency ahead of the Scope after it, Scope can't tell the two apart on its own.
5. **Leave the External FX's gains at 0 dB** (its send and return gain), so the curve shows
   the gear and not the insert's trims. Cubase's **Check Delay Compensation** in the External
   FX's window lines the track up with the rest of your project; Scope doesn't need it, and it
   does no harm.
6. **Measure.** Play some audio through the track, or open the second Scope's **EQ Curve** tab
   and press **Measure** (bottom right): the first Scope plays white noise through the gear and
   the second maps its frequency response.

## What to expect

**The delay.** Within a few seconds of audio the second Scope finds the round trip's delay and
lines the first Scope's audio up with it. The **EQ Curve** tab shows it over the plots as
*Plugin delay N samples (x ms), lined up*; Dynamics, Waveform, Compression and Attack / Release
show it in the line under the headline.

The round trip is your host's output buffer, the interface's output converter, the gear, the
input converter and the input buffer. So it is roughly two buffers plus a millisecond or two:

| Sample rate | Buffer | Round trip, about |
|---|---|---|
| 48 kHz | 64 samples | 4 ms |
| 48 kHz | 256 samples | 12 ms |
| 96 kHz | 512 samples | 12 ms |
| 44.1 kHz | 1024 samples | 48 ms |
| 44.1 kHz | 2048 samples | 95 ms |

Drivers add their own safety buffers, so yours may read a little more. From 10 ms on, Scope adds
*normal for external hardware or a lookahead plugin* to the delay, so a large number doesn't read
as a fault. Scope looks for a delay of up to 250 ms, which covers a 2048-sample buffer at
44.1 kHz with room to spare.

**The curve.** The EQ curve shows the gear's frequency response and the phase panel its phase,
with the delay taken out. Expect a few things that aren't the gear's sound:

- **An overall level offset.** The interface's output and input levels rarely match exactly, so
  a flat unit can read a dB or two up or down across the whole band. Line them up with the
  interface's trims, or read the curve's shape rather than its absolute level.
- **The converters' edges.** The curve may roll off just below 20 Hz and near the top of the band,
  from the converters' filters.
- **A faint curve where the gear is noisy.** Where the gear's own noise is close to the test noise,
  Scope can't trust the curve and draws it faint. Raise **LEVEL** in the dock, as far as the gear's
  headroom allows.

## Logic and Pro Tools

The idea is the same: a Scope set to **Pre** before the external insert and one set to **Post**
after it.

- **Logic:** insert Biltroy Scope, then **Utility > I/O**, then Biltroy Scope again. In the I/O
  plugin set **Output** to the interface output the gear is patched from and **Input** to the
  input it returns on. Logic's **Ping** sets its own latency compensation; Scope finds the delay
  either way.
- **Pro Tools:** set up the insert in **Setup > I/O > H/W Insert Delay** and **Inserts**, then put
  Biltroy Scope, the hardware insert and Biltroy Scope in three insert slots. Pro Tools gives the
  Scopes their roles at the first Play (or set them by hand).

## Troubleshooting

**It stays on *measuring plugin delay...*, or the EQ curve says the output is silent.** Nothing
is coming back. Check the patch cables, that the gear is on and not bypassed, the External FX's
send and return ports, and the interface's input gain.

**The delay is never found on a very large buffer.** Scope searches up to 250 ms. A round trip
longer than that, such as a 4096-sample buffer each way at 44.1 kHz with a long driver safety
buffer, is out of range: lower the buffer size while you measure.

**The EQ curve says *Can't map an EQ curve*.** The gear's output doesn't follow its input closely
enough at any frequency: it is distorting (a tube unit or a compressor driven hard), or the delay
lined up is wrong. Lower **LEVEL** or the gear's drive. For how the gear distorts, use the
Harmonics and Distortion tabs instead.

**The phase reads 180 degrees across the band.** The gear, a cable or the patchbay inverts
polarity. The level curve is still right.

**You changed the buffer size and the readings jumped.** The round trip changed with it. Scope
finds the new delay within a couple of seconds of audio.

**It howls or feeds back.** The return is reaching the send: check the interface's direct
monitoring and its mixer routing, so the input the gear returns on isn't sent back out to the gear.
