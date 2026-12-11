<!-- Explain how to install, configure and build Vein Miner. -->
# Vein Miner

![Vein Miner cover with a pickaxe and a Nitra vein](docs/media/cover.jpg)

A Deep Rock Galactic mod for chain-mining connected ore with the pickaxe. Hold the grave/tilde key and use the left mouse button. The chain starts when the pickaxe first removes ore from the deposit. On a fresh deposit this normally happens on the first swing for Nitra and Morkite and the second swing for Gold, Hollomite, Bismor, Croppa, Magnite and Dystrum.

## Install

Download `VeinMiner-1.1.0.zip` and install `VeinMinerCoop_P.pak` with MINT. Load one Vein Miner Pak at a time. [GitHub releases](https://github.com/LostPatrol/VeinMiner/releases)

**The host must install the Pak. Guest installation is optional.** Guests with the same Pak can start chains. Guests using the original game can join, mine normally, and see the synchronized terrain.

The host applies guest chains and credits each chain to the triggering guest's backpack. Concurrent normal swings retain their own payout. A guest chain pauses when its backpack fills and resumes once there is space.

## Configure

With the game closed, add this section to `FSD/Saved/Config/WindowsNoEditor/Engine.ini` under the game's user profile. For a default Steam installation, the profile is under `%LOCALAPPDATA%`.

```ini
[/Game/VeinMiner/InitCave.InitCave_C]
ActivationKey=Tilde
ToggleActivation=false
MaxChainCells=640
```

Set `ActivationKey` to an Unreal key name such as `F7`. Set `ToggleActivation=true` to switch mining mode on and off with a tap. The host's `MaxChainCells` limits each chain to 1–1024 terrain sample points.

## Build

Run `pwsh -File scripts/Build-Probe.ps1 -Coop` on Windows with PowerShell 7.4, Unreal Engine 4.27.2 and the UE4 C++ toolchain installed. Pass `-EngineRoot` or `-BuildRoot` to use a different engine installation or scratch directory. The script prints the Pak path and SHA-256.

The release uses stock terrain cuts that can remove a narrow layer of nearby rock or adjacent ore. The source also includes `-HostOnly` for the experimental host-only variant and `-Gameplay` for the original matched-install variant.

Source is available under the MIT License. Deep Rock Galactic and its game assets belong to their respective owners.

Cover captures from the [Official Deep Rock Galactic Wiki](https://deeprockgalactic.wiki.gg/wiki/File:Nitra.jpg) and the [Steam Community Scout guide](https://steamcommunity.com/sharedfiles/filedetails/?id=3017311661).
