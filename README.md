# Gecko on Windows DRR

An opt-in Firefox VSync experiment for the scrolling issue in
[Mozilla bug 2006679](https://bugzilla.mozilla.org/show_bug.cgi?id=2006679).
The [patch](gecko-drr-recovery.patch) uses the DirectComposition compositor
clock with the existing WebRender swapchain. If a wait fails or returns too
quickly, Gecko uses its existing VSync path and retries the compositor clock.

## Results

One test system ran Windows 11 25H2 (26200.9974) with an RTX 5060 Ti
(driver 32.0.16.2140) and a 4K 27U-10 display. The official Nightly build
20261127095122 reproduced a 16.66 ms median interval between scroll updates
reported by the page with Windows DRR enabled.

| Local build | Page update median | Desktop pixel update medians |
| --- | ---: | ---: |
| Windows DRR on, experiment off | 16.66 ms | 16.51–24.23 ms |
| Windows DRR on, experiment on, before or after monitor power cycling | 8.34 ms | 8.32–8.36 ms |
| Windows DRR off, fixed 160 Hz, experiment off or on | 6.26 ms | 6.25–6.28 ms |

Firefox Profiler recorded a switch to DXGI and software VSync while the
monitor was off, followed by compositor-clock waits again in the same
process. The [measurements](measurements/) include per-trial medians and
Desktop Duplication records from the first 400 ms after each wheel event.
`desktop-frames.csv` covers the initial prototype; `recovery-desktop-frames.csv`
covers the patch in this repository. Desktop Duplication observes changes in
the composed desktop image. Mixed-refresh displays, full system suspend,
and Windows versions without the compositor-clock API remain untested.

## Reproduce

1. Enable Windows DRR. Open [wheel.html](repro/wheel.html) in a foreground Firefox window.
2. In the Web Console, run `window.arm("manual")`, close the console, scroll down one wheel notch, and wait for the tab title to report the median interval.
3. Reload before repeating. To compare the experiment, build Firefox with the patch applied, turn `gfx.vsync.windows-drr.enabled` on in a test profile, and restart. Leave `gfx.vsync.force-disable-waitforvblank` false.

The patch was built at Gecko revision
`36bede531421aa3711de1e7112a8efcc9608c94f`. From the Firefox checkout,
run `git apply --check <path-to-patch>`, then `git apply <path-to-patch>`
and `./mach build`. See the [Firefox build documentation](https://firefox-source-docs.mozilla.org/setup/windows_build.html).

The [desktop capture helper](tools/desktop-scroll-capture.cpp) accepts the
foreground Firefox window handle as a decimal integer and a capture duration
in milliseconds. It samples a stripe inside that window on a single
nonrotated display. Build it from an x64 Visual Studio Developer Command Prompt.

```text
cl /EHsc /std:c++17 tools\desktop-scroll-capture.cpp d3d11.lib dxgi.lib user32.lib
```

The prototype and measurement tooling were prepared with AI assistance.
Source code is distributed under the [Mozilla Public License 2.0](LICENSE).
