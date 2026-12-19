# Measuring through your interface: external-effect inserts

Biltroy Scope measures anything between its two instances, and that includes the trip out of
your interface and back in. Put a Scope before your host's external-effect insert and a Scope
after it. Scope finds the round trip's delay from the audio, as it does a plugin's, so there is
nothing to type in.

The simplest loop is a plain loopback: one cable from a line output to a line input, or your
interface's own software loopback if it has one. That shows the converters' round trip found and
lined up, and a flat curve. Any device in the loop (an outboard EQ, a compressor, a tape machine)
measures the same way.

This page covers Cubase's External FX in detail, then Logic and Pro Tools.

## What you need

- An audio interface with a spare line output and a spare line input, and a cable between them
  (or two, with a device patched in the middle). An interface with a software loopback needs no
  cable.
- A host with an external-effect insert: Cubase's **External FX** (Cubase Pro; check that your
  edition has it), Logic's **I/O** plugin, or Pro Tools' **hardware insert**.
- Biltroy Scope on the track twice: one instance in the slot before the external effect and
  one in the slot after it.

## Set it up in Cubase

1. **Make the loop.** Connect a line output to a line input with one cable, or turn on your
   interface's software loopback. For a device, patch the output to its input and its output
   to the line input instead. Use a stereo pair for a stereo loop.
2. **Make the External FX.** Open **Studio > Audio Connections**, go to the **External FX**
   tab and click **Add FX**. Name it, choose mono or stereo to match the loop, and pick the
   send (the interface output) and the return (the interface input).
3. **Insert it.** On an audio track, put Biltroy Scope in an insert slot, the External FX
   you made in the next slot down, and a second Biltroy Scope in the slot after that.
4. **Set the roles by hand.** In the first Scope's window choose **Pre** on its role switch;
   in the second, **Post**. Cubase reports the external effect's delay as plugin latency, and
   with latency ahead of the second Scope its timeline can't put the two in order; Scope then
   works the order out from the audio, but setting the roles by hand is the sure way.
5. **Leave the External FX's gains at 0 dB** (its send and return gain), so the curve shows
   the loop and not the insert's trims. Cubase's **Check Delay Compensation** in the External
   FX's window lines the track up with the rest of your project; Scope doesn't need it, and it
   does no harm.
6. **Measure.** Play some audio through the track, or open the second Scope's **EQ Curve** tab
   and press **Measure** (bottom right): the first Scope plays white noise round the loop and
   the second maps its frequency response.

## What to expect

**The delay.** Within a few seconds of audio the second Scope finds the round trip's delay and
lines the first Scope's audio up with it. The **EQ Curve** tab shows it over the plots as
*Plugin delay N samples (x ms), lined up*; Dynamics, Waveform, Compression and Attack / Release
show it in the line under the headline, as *lined up for N samples (x ms) of plugin delay*.

The round trip is your host's output buffer, the interface's output converter, whatever is in the
loop, the input converter and the input buffer. So it is roughly two buffers plus a millisecond or two:

| Sample rate | Buffer | Round trip, about |
|---|---|---|
| 48 kHz | 64 samples | 4 ms |
| 48 kHz | 256 samples | 12 ms |
| 96 kHz | 512 samples | 12 ms |
| 44.1 kHz | 1024 samples | 48 ms |
| 44.1 kHz | 2048 samples | 95 ms |

Drivers add their own safety buffers, so yours may read a little more. From 10 ms on, the line
under the headline reads *lined up for x ms, normal for external hardware or a lookahead plugin*
instead (on **EQ Curve**, *plugin delay x ms, normal for ...*), so a large number doesn't read as a
fault. Just after you reopen the window it says *as last measured* instead, until the audio has
confirmed the delay again; and on Waveform, while its test wave sets the delay, it says *found
from the test wave*. Scope looks for a delay of up to 250 ms, which covers a 2048-sample buffer at
44.1 kHz with room to spare.

**The curve.** The EQ curve shows the loop's frequency response and the phase panel its phase,
with the delay taken out. A plain loopback reads flat, within a fraction of a dB across the band;
a device in the loop shows its own curve. To see a known curve come round the loop, put a plugin
EQ on the return, after the External FX and before the second Scope. Expect a few things that
aren't the loop's sound:

- **An overall level offset.** The interface's output and input levels rarely match exactly, so
  a flat loop can read a dB or two up or down across the whole band. Line them up with the
  interface's trims, or read the curve's shape rather than its absolute level.
- **The converters' edges.** The curve may roll off just below 20 Hz and near the top of the band,
  from the converters' filters.
- **A faint curve where the loop is noisy.** Where the loop's own noise is close to the test noise,
  Scope can't trust the curve and draws it faint. Raise **LEVEL** in the dock, as far as the loop's
  headroom allows.

## Logic and Pro Tools

The idea is the same: a Scope set to **Pre** before the external insert and one set to **Post**
after it.

- **Logic:** insert Biltroy Scope, then **Utility > I/O**, then Biltroy Scope again. In the I/O
  plugin set **Output** to the loop's interface output and **Input** to the input it returns
  on. Logic's **Ping** sets its own latency compensation; Scope finds the delay
  either way.
- **Pro Tools:** set up the insert in **Setup > I/O > H/W Insert Delay** and **Inserts**, then put
  Biltroy Scope, the hardware insert and Biltroy Scope in three insert slots. Pro Tools gives the
  Scopes their roles at the first Play (or set them by hand).

## Troubleshooting

**It stays on *measuring plugin delay...*, or the EQ curve says the output is silent.** Nothing
is coming back. Check the cables or the software loopback, that any device in the loop is on and not
bypassed, the External FX's
send and return ports, and the interface's input gain.

**The delay is never found on a very large buffer.** Scope searches up to 250 ms. A round trip
longer than that, such as a 4096-sample buffer each way at 44.1 kHz with a long driver safety
buffer, is out of range: lower the buffer size while you measure.

**The EQ curve says *Can't map an EQ curve*.** The loop's output doesn't follow its input closely
enough at any frequency: something in it is distorting (an input driven into clipping, a tube unit
or a compressor driven hard), or the delay lined up is wrong. Lower **LEVEL**, the interface's
input gain or the device's drive. For how a device distorts, use the
Harmonics and Distortion tabs instead.

**The phase reads 180 degrees across the band.** A device, a cable or the patchbay inverts
polarity. The level curve is still right.

**You changed the buffer size and the readings jumped.** The round trip changed with it. Scope
finds the new delay within a couple of seconds of audio.

**It howls or feeds back.** The return is reaching the send: check the interface's direct
monitoring and its mixer routing, so the input the loop returns on isn't sent back out of the output it leaves from.
