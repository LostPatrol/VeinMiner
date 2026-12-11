<!-- Explain how to install, configure and build Vein Miner. -->
# Vein Miner

A Deep Rock Galactic mod that lets the host chain-mine connected ore with the pickaxe. Hold the grave/tilde key and use the left mouse button. The chain starts when the pickaxe first removes ore from the deposit. On a fresh deposit this normally happens on the first swing for Nitra and Morkite and the second swing for Gold, Hollomite, Bismor, Croppa, Magnite and Dystrum.

## Install

Extract `VeinMiner_P.pak` from the release ZIP and install it with MINT. In multiplayer, every player needs the same version of the Pak. The host can enable the feature in a private lobby after confirming everyone has it. Only the host can start a chain.

## Configure

With the game closed, add this section to `FSD/Saved/Config/WindowsNoEditor/Engine.ini` under the game's user profile. For a default Steam installation, the profile is under `%LOCALAPPDATA%`.

```ini
[/Game/VeinMiner/InitCave.InitCave_C]
ActivationKey=Tilde
ToggleActivation=false
MaxChainCells=320
AllowMatchedGuests=false
```

Set `ActivationKey` to an Unreal key name such as `F7`. Set `ToggleActivation=true` to switch mining mode on and off with a tap. `MaxChainCells` limits each chain to 1–1024 terrain sample points. The host sets `AllowMatchedGuests=true` for a private multiplayer lobby with the same Pak on every seat.

## Build

Run `pwsh -File scripts/Build-Probe.ps1 -Gameplay` on Windows with PowerShell 7.4, Unreal Engine 4.27.2 and the UE4 C++ toolchain installed. Pass `-EngineRoot` or `-BuildRoot` to use a different engine installation or scratch directory. The script prints the Pak path and SHA-256.

Source is available under the MIT License. Deep Rock Galactic and its game assets belong to their respective owners.
