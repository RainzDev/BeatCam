# BeatCam

Creates a Virtual Camera that can be used for live streaming and recording Beat Saber!

## Requirements

* Horizon OS v81 or newer.

## Setup 

1. Install `BeatCam.qmod` with [MBF](https://mbf.bsquest.xyz/).
2. After installing the mod, toggle on the `Virtual Camera` permission and repatch.<br>
3. Run the game, then open the Camera app and navigate to: `Camera Settings -> Camera View`.
4. Select `Spectator`, then return to the game and start recording by holding `Home + Right trigger`.
>If you are unsure how to enable `Virtual Camera` with MBF, you can watch this 
[video](https://www.youtube.com/watch?v=u6K8VN99n9k
).<br>

>Beat Saber must already be running in order for the `Spectator` option to appear.

## Configuration
Once in-game, you can access settings for BeatCam by going to `Settings -> Mod Settings -> BeatCam`.<br>
Once you have reached this menu you can configure:
* Show Camera Preview: The live preview lies flat on the floor in front of your feet while you scroll through BeatCam settings.
* Camera Mode:
  * **Third-Person** (default) uses the position, rotation, and turn smoothing settings below.
  * **Headset View** follows your head movement and rotation from 20 cm behind the headset. It keeps your configured field of view and leaves your Third-Person settings saved.
* Headset Smoothing (0–20): Reduces shake in Headset View by smoothing both movement and rotation. Start at `5` (default), increase for steadier footage, or lower it for less delay. `0` restores direct tracking.
* Camera Pos X
* Camera Pos Y
* Camera Pos Z
* Auto Camera Rotation (on by default): Aims at the player's tracking anchor. Turn it off to enable manual rotation.
* Camera Rotation X, Y, Z: Pitch, yaw, and roll in degrees. On 90° and 360° maps, lane turns add to your saved yaw using Camera Turn Smoothing. Pitch and roll stay unchanged.
* Camera FOV
* Camera Turn Smoothing (0–20): Controls how gradually the spectator camera follows lane turns on rotating maps. `0` turns instantly, `5` keeps the original behavior, and higher values add more delay.
* Camera FPS 
* Camera Resolution
<br>


## Building

For a full introduction to Quest modding, visit the [BSMG Wiki](https://bsmg.wiki/modding/quest/intro.html).

To just build, install [QPM](https://github.com/QuestPackageManager/QPM.CLI/releases/latest), [CMake](https://cmake.org/download/), [Ninja](https://github.com/ninja-build/ninja/releases/latest), the [Android NDK](https://developer.android.com/ndk/downloads), and [Python 3](https://www.python.org/downloads/), then run:

```sh
qpm2 ndk resolve --download
qpm2 restore
qpm2 qmod zip
```

The first build downloads a pinned, SHA-256-verified Meta publisher Android
archive and packages its ARM64 native library. It is subject to the
[Oculus SDK License](https://github.com/oculus-samples/Unity-VirtualCameraPublisher/blob/52528d813f27c68c464572c04bce98a93d4bd2c4/LICENSE);
review the applicable terms before using or distributing it.

## Credits

* [Metalit](https://github.com/Metalit), [Lauriethefish](https://github.com/Lauriethefish), [Fern](https://github.com/Fernthedev), [Bobby Shmurner](https://github.com/BobbyShmurner) for: [this template](https://github.com/Metalit/quest-mod-template)
* [Metalit](https://github.com/Metalit), [Sc2ad](https://github.com/Sc2ad), [zoller27osu](https://github.com/zoller27osu), [jakibaki](https://github.com/jakibaki) for: [beatsaber-hook](https://github.com/QuestPackageManager/beatsaber-hook)
* [Fern](https://github.com/Fernthedev) for: [QPM](https://github.com/QuestPackageManager/QPM.CLI), [bs-cordl](https://github.com/QuestPackageManager/bs-cordl), [paperlog](https://github.com/Fernthedev/paperlog)
