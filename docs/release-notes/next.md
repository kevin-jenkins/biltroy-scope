<!-- Draft for the next release. Each change adds its lines here as it lands; the release renames the file to its version and writes the summary. Keep the download line first: the release's notes start with it. -->

**Download:** [biltroyaudio.com/scope](https://biltroyaudio.com/scope). The files below are a mirror of the same downloads.

### Fixed
- **Fixed: through a plugin that adds delay, the Distortion tab could stay on "Press Measure".** While the sine sweep played, Scope kept re-measuring the plugin's delay from the sweep itself. A sweep is a single tone at every moment, so those readings were often wrong, and each change of delay threw away the sweep under way, so none finished. While the sweep plays, Scope now keeps the delay it found from your music. If you press Measure before any music has played, it finds the delay once from the sweep and then keeps it, so plugins with long latency measure correctly too. The EQ curve's By level plays the same sweep and is fixed the same way. This affected plugins with latency, such as oversampled or linear-phase ones.
