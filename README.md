# Call of Duty 3 - XEX Recomp

An unofficial native PC port of the Xbox 360 version of Call of Duty 3, with extended graphics options, keyboard and mouse support, and other enhancements.

This port was created using the [Xbox 360 XEX Recomp](https://github.com/TGP482/Xbox360XEX-Recomp) tool.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

## Installation

- Place your game files in the `assets` folder. This can be an ISO, or the extracted data files. The USA and Europe releases are supported.
- Run `CoD3.exe`, or `CoD3mp.exe` for multiplayer, which can also be started from the main menu. The first start compiles the game's code for your PC, this only happens once.
- Recomp settings can be adjusted in the in-game options menu while the game is running, or through the Settings overlay, which is opened with F10 by default, , or Back and Start together on a controller.
<img width="1920" height="1080" alt="{48C78169-0DBD-4450-A153-6131CB2A75D0}" src="https://github.com/user-attachments/assets/bd59b19c-12f5-42a5-a045-0efbf6ebd1c9" />

## Features

### Display
- **Monitor** - Picks the monitor the game shows on, for Fullscreen and Borderless (and where Windowed opens). Lists every connected monitor by its Windows number and desktop resolution.
- **Display Mode** - Switch between Fullscreen, Borderless and Windowed.
- **Resolution** - Lists every mode your monitor reports and defaults to your desktop resolution.
- **Render Resolution** - Renders the game at 20% to 200% of the output resolution, allowing supersampling or downscaling independent of the window size.
- **V-Sync** - Reduces screen tearing.
- **HDR Output** - Enables HDR10 output on displays with Windows HDR turned on, detected automatically. Highlights extend up to the display's peak brightness.
- **Max Frame Rate** - Caps the frame rate to your monitor's refresh rate or a custom value, or removes the cap entirely.
- **FPS Counter** - Displays the frame rate on screen.
- **Colour Blind Mode** - Adjusts the colours for Protanopia, Deuteranopia or Tritanopia.
- **HUD Scale** - Switch between the Call of Duty 2 PC HUD and the original console one.
<div align="center">
  <table>
    <tr>
      <td width="50%"><img style="width:100%" src="https://github.com/user-attachments/assets/cff51380-cdb8-4843-9a1d-7379e9bcdfa0"></td>
      <td width="50%"><img style="width:100%" src="https://github.com/user-attachments/assets/758d0417-6f6f-4a2c-a58f-a8462b9193b6"></td>
    </tr>
    <tr>
      <td align="center">Console</td>
      <td align="center">PC</td>
    </tr>
  </table>
</div>

- **Hit Indicator** - Shows the red marker pointing at whoever hit you.
- **Letterbox** - Shows the black bars during cutscenes.

### Graphics
- **Renderer** - Choose between DirectX 12, DirectX 11 and Vulkan, which can be switched while the game is running.
- **Shader Compilation** - Compiles the shaders and pipelines on the loading screens so gameplay never stutters, or asynchronously in the background.
- **Anti Aliasing** - Enables 2x, 4x or 8x MSAA to smooth jagged edges while preserving a sharp image, TAA or AMD FSR 3. TAA and AMD FSR 3 are only available in single player.
- **Subpixel Morphological Antialiasing (SMAA)** - Enables SMAA to smooth jagged edges across the whole frame with a softer image. SMAA also smooths alpha-tested edges such as fences and foliage, and can be combined with MSAA.
- **Anisotropic Filtering** - Forces the selected anisotropic filtering level on all textures.
- **Ambient Occlusion** - Adds screen space ambient occlusion, creating soft contact shadows where surfaces meet. Choose between SSAO and GTAO.
- **Draw Distance** - Keeps the world, characters, props, trees and grass at full detail and in view from further away, by up to 8x.
- **Objective Glow** - Shows the pulsing gold glow on objectives such as weapons, explosives and radios.
- **Shadows** - Enables or disables the shadows cast by characters and objects.
- **Number of Dynamic Lights** - Limits how many muzzle flashes, explosions and fires can light up the scene at once.
- **Soften Smoke Edges** - Smooths out the hard lines where smoke meets walls, characters and weapons.
- **Number of Corpses** - Sets how many bodies stay on the ground, from 3 up to 64.
- **Grass** - Enables or disables the fields of grass.
- **Depth of Field** - Adjusts the intensity of depth of field while aiming down the sights and in cutscenes from 0% (off) to 100% (original) in single player. Multiplayer retains its on/off option.

### Field of View
- **Field of View** - Sets the horizontal field of view during gameplay from 1 to 160 degrees, with 65 being the game's default. Cutscenes keep the original.
- **Viewmodel Field of View** - Adjusts the first-person weapon and arms field of view.
<div align="center">
  <table>
    <tr>
      <td width="50%"><img style="width:100%" src="https://github.com/user-attachments/assets/f5f909c3-66de-4ac0-af83-f21de8391aab"></td>
      <td width="50%"><img style="width:100%" src="https://github.com/user-attachments/assets/ad0eff72-df86-45db-933d-9fd88e4bbf81"></td>
    </tr>
    <tr>
      <td align="center">65°</td>
      <td align="center">90°</td>
    </tr>
  </table>
</div>

### Input
- **Mouse and Keyboard** - Full keyboard and mouse support with raw input, adjustable sensitivity, inverted look and rebindable controls.
- **Controller** - Controller with SDL3 support.
- **Vibration Strength** - Scales the controller's vibration from 10% to 200%.
- **Look Acceleration** - Speeds up the turn while the right stick is held at full tilt, and eases it in while aiming down the sights.
- **Gyro Aiming** - Adds gyro aiming for controllers with motion sensors, such as the DualSense, DualShock 4 and Switch Pro Controller. Works together with the right stick.

### General
- **Show Blood** - Shows blood when someone gets hit.
- **Enable Console** - Restores the console and its commands, opened with the tilde key by default.
- **Achievement Notification** - Enables or disables the popup shown when an achievement is unlocked. Achievements are listed in Recomp Settings and can be reset from there.
- **Skip Intros** - Skips the legal screen, the logos and the intro movie.
- **Sprint** - Restores the sprint cut from single player, bound to Alt by default.
- **Screenshots** - Saves a screenshot into the `screenshots` folder beside the exe, bound to F12 by default.
- **Pause On Focus Loss** - Pauses the game and its sound while the window is in the background or minimized.
- **Language** - On the European release, choose between Automatic, which follows the Windows display language, French, Spanish and Italian.
- **Audio Output** - Choose between Automatic, which follows the speakers set up in Windows, Mono, 2.0 Stereo and 5.1 Surround.
- **Music Volume** - Adjusts the volume of the music.
- **System Link Support** - System Link can be played online by directly connecting to a friend's IP address, or over LAN.

### Textures
- **Texture Replacement** - Replaces the game's textures with the `.dds` or `.png` images in the `textures\replacement` folder beside the exe.
- **Texture Dumping** - Saves every texture the game uses into the `textures\dumps` folder beside the exe as you play.
- **Dump Format** - Choose between PNG or DDS, which keeps the original compression and mipmaps.

### Miscellaneous
- **Custom Menu Cursor** - Place a `cursor.png` (or `cursor.dds`) beside the exe to replace the Windows arrow in the game's menus.
- **Boot Splash** - Place a `splash.png` (or `.bmp`) beside the exe to display a splash screen at launch.

## Playing Online
System Link can be played online by connecting directly to the host's IP address. No third-party programs are needed.
- Press F10 by default to open the Settings overlay.
- On the **Dashboard** page, enter the host's IP address in **Friend's IP**.
- From the System Link menu, join the host's session from the list.

### Hosting a Game Session
As the host, you must port forward the following ports on your router so other players can connect to you:

| Protocol | Port  |
|----------|-------|
| UDP      | 3074  |
| UDP      | 50000 |

> [!TIP]
> If you're unable to port forward, such as when your connection is behind CGNAT, or would like to keep your IP address private, you can use a virtual LAN service to play together instead.

## System Requirements

### Minimum
- **OS**
  - Windows 10 64-bit
- **CPU** with support for SSE4.2 and POPCNT
  - Intel Nehalem (Intel Core 1st Generation)
  - AMD Bulldozer (AMD FX series)
- **GPU** with support for Direct3D 11, Direct3D 12 or Vulkan 1.3
  - NVIDIA GeForce GT 630 (Kepler)
  - AMD Radeon HD 7750
  - Intel HD Graphics 510 (Skylake)

## Building

### 1. Clone the Repository
Clone this repository using [Git](https://git-scm.com/).

### 2. Add the Required Game Files
Place your extracted game data files in the `assets` folder. `default.xex` and `codmp_xenonf.xex` must be there, with the game's folders beside them.

### 3. Install Dependencies
Install Visual Studio 2022 with **Desktop development with C++**, **C++ Clang tools for Windows** and **C++ CMake tools for Windows** (`build.bat` offers to add the last two).

### 4. Build the Project
Run `build.bat`. The first build recompiles the game and takes a while. The exe is written to `out\build\release`.

## Credits

- AMD FSR 3, built from the open source [AMD FSR SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) under the MIT license. AMD, FSR and FidelityFX are trademarks of Advanced Micro Devices, Inc.
