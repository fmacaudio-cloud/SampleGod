# YT Sampler: link-to-sample plugin for FL Studio

Paste a YouTube / SoundCloud / Spotify link, get a **WAV or MP3** in seconds, then drag it into
the FL Studio playlist or Channel Rack, or play it from MIDI with the built-in sampler.

## How it works
- The plugin (C++ / JUCE, VST3) shells out to **yt-dlp** + **ffmpeg** on a background thread (never the audio thread).
- Files land in `Music/YTSampler/`. Progress and status show in the UI.
- **Drag** a row out of the list into FL. **Double-click** a row to load it into the sampler
  (any MIDI note triggers it; C5 / note 60 = original pitch).
- **Spotify:** audio is DRM-protected and is *not* extracted. For a track link, the plugin reads
  the public title/artist and searches SoundCloud for a match. Always check it's the right version.
  Only track links are supported (no playlists/albums).

## Build (easiest: GitHub Actions)
1. Push this folder to a GitHub repo.
2. The **Build** workflow compiles Windows + macOS. Download the artifact.
3. Copy `YT Sampler.vst3` to `C:\Program Files\Common Files\VST3\` (Windows) or
   `/Library/Audio/Plug-Ins/VST3/` (Mac).

## Build locally
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target YTSampler_VST3
```
Needs CMake 3.22+ and Visual Studio 2022 (Windows) or Xcode (Mac). JUCE downloads automatically.

## First run in FL Studio
1. FL: *Options > Manage plugins*, then *Find installed plugins*.
2. Add **YT Sampler** as a generator (Channel Rack, +, VST3).
3. Click **Install / update tools**. On Windows this fetches yt-dlp and ffmpeg automatically.
   On Mac, run `brew install ffmpeg` once; the button installs yt-dlp.
4. Re-press that button every few weeks: yt-dlp needs updating when YouTube changes.

## Notes
- If Ctrl+V doesn't reach the text box in FL, use the **Paste** button.
- YouTube/SoundCloud audio is already lossy, so "WAV" is decoded lossy audio.
- Downloading may violate a site's Terms of Service and copyright law. Use it for your own
  material, Creative Commons, or content you have permission to sample.
- Tested here: compiles and links on Linux. Not yet run inside FL Studio, so expect to do some
  first-run debugging on Windows/Mac.
