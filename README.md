<!-- Explain how to install, configure and build Vein Miner. -->
# Vein Miner

![Vein Miner cover with a pickaxe and a Nitra vein](docs/media/cover.png)

Hold the grave/tilde key and use your normal pickaxe control to mine connected ore in Deep Rock Galactic. A chain begins when your pickaxe first breaks ore. A single power attack can start a chain on hard ore such as Gold. Follow-up strikes leave the power attack cooldown alone. On a fresh vein, that usually takes one swing for Nitra and Morkite or two for Gold, Hollomite, Bismor, Croppa, Magnite, Dystrum, Umanite and Phazyonite.

![One pickaxe swing starts a Nitra chain in an ice cave](docs/media/chain-mining.gif)

*An earlier build mining a test vein in game with the HUD hidden. One swing put 8.31 Nitra in the backpack and left no loose Nitra on the ground.*

## Install

Download a ZIP from [GitHub releases](https://github.com/LostPatrol/VeinMiner/releases) and install `VeinMinerCoop_P.pak` with MINT. Load one Vein Miner Pak at a time.

**The host must install the Pak. Guest installation is optional.** Guests with the same Pak can start chains. Guests using the original game can join, mine normally, and see the synchronized terrain.

Vein Miner recognizes the gold left by a Crassus Detonator. By default each chain stops after 36 additional strikes or 4.5 seconds, whichever comes first. To mine more of a large connected vein or gold shell in one chain, the host can enable **Extra-large veins**.

The host follows the connected vein with a short series of automatic pickaxe strikes. Once the main vein is mined, the chain can use up to two strikes to clear isolated patches of the same ore. Like ordinary mining, it can break nearby rock, clip neighboring ore, or leave small patches behind. Your Bosco stays on its current task.

The game credits each strike to the miner who started the chain. Mining continues when their backpack fills up. Overflow drops along the vein for anyone to collect. Small fragments can also fall loose when rock breaks away, even with room in the backpack.

## Configure

### Mod Hub

With [Mod Hub](https://mod.io/g/drg/m/mod-hub) installed, press **H** in the Space Rig or a mission and open **Vein Miner → Settings**.

Open **Minerals** to choose which ores can start a chain. Click a card, or use **Enable all** or **Disable all**, then select **Apply**. All 11 options start enabled on a fresh install. Updates preserve your choices and enable newly supported minerals by default. Gold and **Melted Gold** (the Crassus shell) have separate switches. Disabling a mineral leaves normal mining available.

The host's choices set the team permissions. Guests with the Pak can turn off additional minerals for themselves. Both players must enable a mineral for a guest to start a chain. The same rules apply to standard and extra-large veins.

Open **General** to configure the controls and limits.

- **Activation key** defaults to the grave/tilde key. Click the binding and press the key you want. **Reset key** restores just this binding.
- **Activation mode** defaults to **Hold**. Hold the key until your pickaxe breaks ore. In **Toggle** mode, tap once to arm chain mining and again to disarm it. Your fire and pickaxe controls stay unchanged.
- **Crosshair indicator** shows **VEIN MINER** while armed. Choose **Hide** to turn off the label in both modes.
- **Standard sample limit** under **Host settings** defaults to 1024 and accepts 1–2048 terrain sample points per chain. Use the arrows, drag the value or enter a number.
- **Extra-large veins** is off by default. Turning it on overrides the standard limit for the whole team. Scans run across frames and each chain allows up to 16,384 sample points, 900 additional strikes and 150 seconds. This applies to every enabled ore. Large chains can increase CPU load and leave fragments behind. To stop an extended chain, turn this setting off and select **Apply**.

Select **Apply** to save changes, including resets, on this machine and use them in the current mission. **Restore defaults** resets all settings you can edit. Mod Hub is optional for gameplay.

### Engine.ini

With the game closed, add this section to `FSD/Saved/Config/WindowsNoEditor/Engine.ini` under the game's user profile. For a default Steam installation, the profile is under `%LOCALAPPDATA%`. If the game finds `VeinMinerSettings.sav` in `FSD/Saved/SaveGames`, it uses those saved preferences first.

```ini
[/Game/VeinMiner/InitCave.InitCave_C]
ActivationKey=Tilde
ToggleActivation=false
MaxChainCells=1024
LargeVeins=false
```

Set `ActivationKey` to an Unreal key name such as `F7`. Set `ToggleActivation=true` to switch mining mode on and off with a tap. The host can set `LargeVeins=true` to override `MaxChainCells` without losing the standard limit.

## Build

Run `pwsh -File scripts/Build-Probe.ps1 -Coop` on Windows with PowerShell 7.4, Unreal Engine 4.27.2 and the UE4 C++ toolchain installed. The build fetches the pinned Mod Hub editor interfaces on first use. For a local copy, pass `-ModHubInterfaces <directory>`. Use `-EngineRoot` or `-BuildRoot` to change the engine installation or scratch directory. The script prints the Pak path and SHA-256.

The source also includes `-HostOnly` for the experimental host-only variant and `-Gameplay` for the original material-specific cuts. Use `-Gameplay` only when everyone has the matching Pak. Unmodified clients cannot load its custom terrain models.

Source is available under the MIT License. Deep Rock Galactic and its game assets belong to their respective owners.
