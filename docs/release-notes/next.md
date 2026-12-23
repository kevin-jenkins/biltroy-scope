<!-- Draft for the next release. Each change adds its lines here as it lands; the release renames the file to its version and writes the summary. Keep the download line first: the release's notes start with it. -->

**Download:** [biltroyaudio.com/scope](https://biltroyaudio.com/scope). The files below are a mirror of the same downloads.

### Fixed
- **Fixed: through a plugin that adds delay, the Distortion tab could stay on "Press Measure".** While the sine sweep played, Scope kept re-measuring the plugin's delay from the sweep itself. A sweep is a single tone at every moment, so those readings were often wrong, and each change of delay threw away the sweep under way, so none finished. While the sweep plays, Scope now keeps the delay it found from your music. If you press Measure before any music has played, it finds the delay once from the sweep and then keeps it, so plugins with long latency measure correctly too. The EQ curve's By level plays the same sweep and is fixed the same way. This affected plugins with latency, such as oversampled or linear-phase ones.
- **Fixed: the Stereo tab could show three different numbers for one width change.** The headline rounded it, the big number showed tenths and the table ran ahead of both. The headline now says *Wider* or *Narrower*, and the big number is the table's Post less its Pre, updated together. Until it has a reading, the tab says it is listening. When the verdict itself changes, the headline waits a moment before it follows, as on every tab.
- **Fixed: the Stereo tab's Width, Phase and In mono readouts jumped about at small buffer sizes.** They were averaged over buffers, so at 64 samples they moved eight times faster than at 512. They're now averaged over one second, at any buffer size and sample rate.
- **Fixed: the Dynamics headline and its big number could show different average cuts.** They're now the same number and change together.

### Changed
- **A plainer title on the Null graph:** *what's left after matching delay and level, in dB*.
- **Less text above the headline.** The line above it no longer starts with LISTEN or TEST: it's just the tab's question.
