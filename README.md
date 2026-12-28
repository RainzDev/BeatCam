# BeatCam

Creates a Virtual Camera so it can be used for live streaming, recording, Discord screensharing, etc.

## Requirements

* Horizon OS v81 or newer.

## Performance

New installs use 720p at 30 FPS. For less GPU work while streaming, try 540p
at 30 FPS. Stop capture before changing resolution or FPS. The settings
preview uses the live feed during capture and runs at up to 20 FPS on its own.

## Building

For a full introduction to Quest modding, visit the [BSMG Wiki](https://bsmg.wiki/modding/quest/intro.html).

To just build, install [QPM](https://github.com/QuestPackageManager/QPM.CLI/releases/latest), [CMake](https://cmake.org/download/), [Ninja](https://github.com/ninja-build/ninja/releases/latest), the [Android NDK](https://developer.android.com/ndk/downloads), and [Python 3](https://www.python.org/downloads/), then run:

```sh
qpm ndk resolve
qpm restore
qpm qmod zip
```

The first build downloads a pinned, SHA-256-verified Meta publisher Android
archive and packages its ARM64 native library. It is subject to the
[Oculus SDK License](https://github.com/oculus-samples/Unity-VirtualCameraPublisher/blob/52528d813f27c68c464572c04bce98a93d4bd2c4/LICENSE);
review the applicable terms before using or distributing it.

## Credits

* [Metalit](https://github.com/Metalit), [Lauriethefish](https://github.com/Lauriethefish), [Fern](https://github.com/Fernthedev), [Bobby Shmurner](https://github.com/BobbyShmurner) for: [this template](https://github.com/Metalit/quest-mod-template)
* [Metalit](https://github.com/Metalit), [Sc2ad](https://github.com/Sc2ad), [zoller27osu](https://github.com/zoller27osu), [jakibaki](https://github.com/jakibaki) for: [beatsaber-hook](https://github.com/QuestPackageManager/beatsaber-hook)
* [Fern](https://github.com/Fernthedev) for: [QPM](https://github.com/QuestPackageManager/QPM.CLI), [bs-cordl](https://github.com/QuestPackageManager/bs-cordl), [paperlog](https://github.com/Fernthedev/paperlog)
