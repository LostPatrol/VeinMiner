<!-- Explain how to install, configure and build Vein Miner. -->
# Vein Miner

![Vein Miner cover with a pickaxe and a Nitra vein](docs/media/cover.png)

Hold the grave/tilde key and use your normal pickaxe control to mine connected ore in Deep Rock Galactic. A chain begins when your pickaxe first breaks ore. On a fresh vein, that usually takes one swing for Nitra and Morkite or two for Gold, Hollomite, Bismor, Croppa, Magnite and Dystrum.

![One pickaxe swing starts a Nitra chain in an ice cave](docs/media/chain-mining.gif)

*An earlier build mining a test vein in game with the HUD hidden. One swing put 8.31 Nitra in the backpack and left no loose Nitra on the ground. The current build uses rounded cuts.*

## Install

Download a ZIP from [GitHub releases](https://github.com/LostPatrol/VeinMiner/releases) and install `VeinMinerCoop_P.pak` with MINT. Load one Vein Miner Pak at a time.

**The host must install the Pak. Guest installation is optional.** Guests with the same Pak can start chains. Guests using the original game can join, mine normally, and see the synchronized terrain.

The host runs each chain. Rounded cuts can also remove nearby rock or neighboring ore. The chain follows only the original ore type.

The swing that breaks the ore works as usual. After that, the chain puts all supported ore it removes directly into the triggering miner's backpack, including any clipped from a neighboring vein. This works in solo play and for both hosts and guests. The chain keeps going with a full backpack. Only overflow drops where the chain started, so anyone can pick it up.

## Configure

### Mod Hub

With [Mod Hub](https://mod.io/g/drg/m/mod-hub) installed, press **H** in the Space Rig or a mission and open **Vein Miner → Settings**.

- **Activation key** defaults to the grave/tilde key. Click the binding and press the key you want.
- **Toggle mode** is off by default. Turn it on to arm or disarm chain mining with a tap. A **VEIN MINER** label below the crosshair shows when it’s armed. In both modes your fire and pickaxe controls stay unchanged.
- **Max chain cells** under **Host settings** defaults to 640 and accepts 1–1024 terrain sample points per chain. The host's limit applies to all chains in the lobby.

Select **Apply** to save your preferences on this machine. Changes also apply in the current mission. Each player with the Pak can choose their own key and activation mode. Mod Hub is optional for gameplay.

### Engine.ini

With the game closed, add this section to `FSD/Saved/Config/WindowsNoEditor/Engine.ini` under the game's user profile. For a default Steam installation, the profile is under `%LOCALAPPDATA%`. If the game finds `VeinMinerSettings.sav` in `FSD/Saved/SaveGames`, it uses those saved preferences first.

```ini
[/Game/VeinMiner/InitCave.InitCave_C]
ActivationKey=Tilde
ToggleActivation=false
MaxChainCells=640
```

Set `ActivationKey` to an Unreal key name such as `F7`. Set `ToggleActivation=true` to switch mining mode on and off with a tap. The host's `MaxChainCells` limits each chain to 1–1024 terrain sample points.

## Build

Run `pwsh -File scripts/Build-Probe.ps1 -Coop` on Windows with PowerShell 7.4, Unreal Engine 4.27.2 and the UE4 C++ toolchain installed. The build fetches the pinned Mod Hub editor interfaces on first use. For a local copy, pass `-ModHubInterfaces <directory>`. Use `-EngineRoot` or `-BuildRoot` to change the engine installation or scratch directory. The script prints the Pak path and SHA-256.

The source also includes `-HostOnly` for the experimental host-only variant and `-Gameplay` for the original material-specific cuts. Use `-Gameplay` only when everyone has the matching Pak. Unmodified clients cannot load its custom terrain models.

Source is available under the MIT License. Deep Rock Galactic and its game assets belong to their respective owners.
