# ViceGaragePics

<p align="center"><img src="images/banner.jpg" width="800" alt="ViceGarage Pics: a picture of every car in the delivery app. The phone with the app in front of cars in Pegassi Tower"></p>

A GTA VI **story mode** mod that shows a picture of each of your registered cars in the game's own car delivery app, which
otherwise lists them by name only. Part of the [ViceGarage suite](#part-of-the-vicegarage-suite) of plugins.

- Every picture is of **your** car, washed, with its paint and its parts, on a clear background. It works for every
  vehicle you can register, whatever its size.
- A picture is taken when you register a car and when you change one at a mod shop. Pictures are kept as files, so they
  come back instantly the next time you play.
- Your phone has a **ViceGarage** app, shared by the mods of the suite and drawn on the phone itself. Its Pictures
  tab has the size of the pictures, from 50% to 120%, and **Take all pictures again**, for when you want new ones.
- With [ViceGarageBoats](https://github.com/vicegarage/ViceGarageBoats) 0.1.2 or later, your boats have their pictures in its Boat
  Hoes app. From 0.2.0 on, the pictures show the paint, fabrics and parts from its Rub 'n' Tug Marine shops.
- It works with Tequila's native PC renderer too, from Tequila 0.7.2 on.

<p align="center"><img src="images/garage.jpg" width="800" alt="Pictures the mod took of cars, pickups, a motorbike and boats"></p>

<p align="center"><img src="images/clean.jpg" width="800" alt="The same cars before 0.4.0 and now: clean, with a light that shows their shape"></p>

<p align="center"><img src="images/app.jpg" width="800" alt="The Pictures tab of the ViceGarage app: the picture size, and Take all pictures again"></p>

<p align="center"><img src="images/my-vehicles.jpg" width="800" alt="The game's car delivery app with a picture of each car, at three sizes"></p>

Offline story mode only. This repo contains no game files.

## Languages

English and Traditional Chinese, following the game's own language setting. The translation is by
[matt239768](https://github.com/matt239768). Want the mod in your language? Copy `lang/en.json`, translate the texts in it, and
[open an issue](https://github.com/vicegarage/ViceGaragePics/issues/new/choose) with your file.

## Requires VISE

**This mod does not run without [VISE](https://github.com/letilav0/VISE), version 1.0.1 or later.** VISE is a separate, free
project that loads mods into the game. Download it from the [VISE releases page](https://github.com/letilav0/VISE/releases)
and install it first, **with its own installer**: the ViceGarage app uses the menu kit and the script runner it installs.

## Part of the ViceGarage suite

ViceGaragePics is one of a set of plugins that overhaul how the game keeps your cars and boats.

- [ViceGarage](https://github.com/vicegarage/vicegarage): four parking lots to buy in the realty app on your phone, with
  172 spaces in all.
- ViceGaragePics (this one): a picture of each of your cars in the car delivery app.
- [ViceGarageBoats](https://github.com/vicegarage/ViceGarageBoats): five marinas for your boats, boat shops and boat delivery.

## Before you install

> **Early work in progress.**

- It doesn't change your save. The pictures are kept in a `ViceGaragePics` folder next to the mod.
- A picture takes some 5 to 10 seconds per car. After the update to 0.4.0, all are taken again once. You can keep playing, while it's taken.

## Install

1. **Required:** install [VISE](https://github.com/letilav0/VISE/releases) 1.0.1 or later, with its own installer. It goes in the folder of the program that runs
   the game, and makes a `plugins` folder there.
2. Download the zip from this repo's Releases page and copy `ViceGaragePics.asi` into that `plugins` folder. You can also
   build it yourself (below).
3. Start the game and load your story save. Pictures of the cars you already have are taken within the first minute.

If something doesn't work, look for the lines that start with `ViceGaragePics:` in `vise.log`, next to `vise_core.dll`.

## Reporting a bug

Open an issue here: https://github.com/vicegarage/ViceGaragePics/issues/new/choose

The form asks for a few things. The one that matters most is `vise.log` from your VISE folder: play until the problem shows, close the game, and attach the whole file. Without it most problems cannot be found.

Please also try once with only VISE and this mod installed. If the problem goes away, say which other mod brings it back.

## Build

You need Visual Studio 2022 or later (Desktop development with C++), CMake 3.21+ and git.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target ViceGaragePics
```

The result is `build\Release\ViceGaragePics.asi`. It needs nothing else at build time: VISE's plugin header is in
`external/vise`.

## Credits

[VISE](https://github.com/letilav0/VISE) (MIT): its plugin header is in `external/vise`, with its licence.
The native names and the way their arguments are laid out (`src/nat.h`, `src/natives_used.h`) come from
[ViceHook](https://github.com/0x000NULL/vicehook) (MIT) and its NativeDB (CC BY 4.0).
Not affiliated with Rockstar Games or Take-Two Interactive.

## License

The code in this repo is under the [MIT License](LICENSE). The parts from VISE and ViceHook have their own licences, in `external`.
The licence doesn't cover the game's own content in the pictures.
