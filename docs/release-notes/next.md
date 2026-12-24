<!-- Draft for the next release. Each change adds its lines here as it lands; the release renames the file to its version and writes the summary. Keep the download line first: the release's notes start with it. -->

**Download:** [biltroyaudio.com/scope](https://biltroyaudio.com/scope). The files below are a mirror of the same downloads.

### Fixed
- **Changing a plugin's delay a lot during Measure could leave the Distortion curve wrong, with no warning.** While the sine sweep plays, Scope keeps the delay it found from your music. If you switched on a linear-phase mode or a long lookahead meanwhile, that delay no longer fit, and the curve stayed wrong until you stopped Measure and played music. Scope now finds the new delay from the sweep itself, leaves out the sweeps it couldn't line up, and says so while it does. The EQ curve's By level plays the same sweep and is fixed the same way.
- **The Tone headline and its big number could differ by 0.1 dB.** The sentence refreshed less often than the number. They now change together, and so do the EQ Curve, Null, Compression, Attack/Rel, intermodulation and aliasing scan headlines, which quote their number the same way.
