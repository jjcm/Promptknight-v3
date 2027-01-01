# Desktop updates

**If you’re still on 0.6.0 or earlier, download the latest release once** from [Mac](https://promptknight.fun/download/mac) or [Linux](https://promptknight.fun/download/linux). In 0.7.0 and later, go to Play to get the next update. Keep the extracted app or game folder in a location you can write to. On Mac, move the app out of the download preview before launching it.

## In the lobby

Starting with 0.7.4, the version in the bottom-right corner of the lobby identifies the game that’s running. The Restart button shows the version you’ll get after updating.

The game checks for updates on the Play screen. If there’s a newer version it downloads a binary patch in the background. You can keep playing. An interrupted download resumes from its last contiguous byte when the server supports the range. There’s no automatic application restart during a match.

Choose **Restart for** and the version number when you’re ready. Wait for locker sync to finish. Starting in 0.8.4, confirming the restart leaves your party automatically. If you are still on 0.8.3 or earlier, leave the party once before updating. Allow enough space beside the game for another copy and in your cache for the download. The installation stays in the same place. Account data, locally saved preferences and downloaded skins stay outside the installation.

If you missed a few releases, the service can offer one patch that skips intermediate restarts. When a direct patch is unavailable, the game offers the next verified step. A patch you already have ready still works. Players on different game protocols need compatible builds to queue together.

**Update from site** opens the [download page](https://promptknight.fun/). Choose this option if your copy has been modified or the helper has restored the previous version. Extract the new release into its own location. Avoid merging the contents of two versions.

A restart preserves explicit window mode, resolution and graphics options. Linux players using Vulkan feature-level or CPU-device overrides can keep them across the swap. The launcher also preserves explicit silent and splash-screen options.

## What the player verifies

The Shipping client launches the bundled `PromptKnightUpdate` helper. The helper checks a per-platform, per-version manifest from `/v1/updates/{platform}/{from}`. A 204 response means the installed version has no available next step. The manifest uses a pinned Ed25519 verification key and includes the source and destination versions, file tree hashes, patch digest, byte counts and Mac notarization status. The helper uses a fixed host, download route and executable path.

1. The publisher compares installed files, including cooked game containers. It encodes reusable byte ranges, differences from the old bytes and literal data, then compresses that stream. A changed game archive can still reuse most of the existing installation.
2. The helper checks the signature and download hash. When the player confirms, it rebuilds a complete sibling directory and verifies the result including executable permissions. Files that have changed since publication can prevent an update. macOS also checks the rebuilt app signature and enforces the distribution channel.
3. The game saves and exits. The helper rechecks both trees. It swaps the folders atomically. The platform and filesystem have to support directory exchange.
4. The new build acknowledges startup from its lobby using a unique receipt. The previous build remains in place as a hidden sibling until that happens. If the new executable fails to start or exits before confirming startup, the helper swaps the verified backup back and reopens it. A frozen game must exit before recovery can proceed. The helper records the failed patch to avoid downloading it again. It removes the failed copy only if its contents still match the signed release. If the helper itself is interrupted during restart, check the installed version before cleaning up any sibling folders.

## Public 0.9.1 update

**Update everyone before queuing.** [Protocol 15](Online.md#multiplayer-compatibility) keeps 0.9.1 separate from earlier matches. The new supply controls and midair boosts require a compatible host.

Board moving cars from the roof, swap weapons during the draw, and drag the zoomed map with the left mouse button. Use the middle button to ping even after elimination. Escape closes the map. DJ Dipstick has six new intros. Distant gunfire sounds more muffled and its direction cues shrink with distance.

All three [full downloads and 24 direct updates](../Proof/Validation/Online/Updates091.json) passed HTTPS checks. Each patch restored the old build after a simulated failed start. Archived Mac and [Linux](../Proof/Validation/Online/Linux091.json) updaters also installed the public patches and opened the lobby. The [Windows launch tests](../Proof/Validation/Online/Windows091.json) used signed copies of those patches in Wine with DXVK. If an older Windows install rolls back and offers **Update on the site**, extract the [full ZIP](https://promptknight.fun/download/windows) into a fresh folder and launch **PromptKnight.exe**.

| Installed | Mac | Linux | Windows |
|---|---:|---:|---:|
| 0.8.2 | 81.62 MB | 64.82 MB | — |
| 0.8.3 | 81.39 MB | 64.48 MB | 64.23 MB |
| 0.8.4 | 81.77 MB | 65.84 MB | 63.47 MB |
| 0.8.5 | 80.90 MB | 65.47 MB | 63.43 MB |
| 0.8.6 | — | — | 63.42 MB |
| 0.8.7 | 80.63 MB | 64.86 MB | 62.89 MB |
| 0.8.8 | 74.39 MB | 59.40 MB | 57.86 MB |
| 0.8.9 | 67.12 MB | 56.80 MB | 56.05 MB |
| 0.9.0 | 53.57 MB | 46.98 MB | 47.74 MB |

## Public 0.9.0 update

**Update everyone in the party before queuing.** [Protocol 14](Online.md#multiplayer-compatibility) keeps 0.9.0 matches separate from 0.8.9. If a connection drops during a match, keep the game open while it tries to reclaim your seat.

Try one of the [46 cliff ziplines](../Proof/Validation/Island/090/Lifts.html) or stand on a launch pad and jump. Hold **T** to zoom or ping on the minimap. Drivers toggle the six-song Slop Radio with **R**. Passengers still reload with **R**. The mashup contains explicit lyrics.

The [update checks](../Proof/Validation/Online/Updates090.json) cover full downloads, resume, signed patches and recovery after a failed launch. On Mac and Linux the archived helpers fetched the patches from the public service and opened the new lobby. The Linux rollback test applied the Linux file manifests and patches in a disposable folder on macOS. The Windows tests used the signed patch files in Wine with DXVK. The two [release clients](../Proof/Validation/Online/Windows090.json) played a private match at Sunwash with 98 bots, exchanged pings and returned to the same party.

| Installed | Mac | Linux | Windows |
|---|---:|---:|---:|
| 0.8.1 | 81.84 MB | 66.08 MB | — |
| 0.8.2 | 81.77 MB | 64.74 MB | 63.70 MB |
| 0.8.3 | 81.32 MB | 64.37 MB | 64.04 MB |
| 0.8.4 | 81.45 MB | 64.74 MB | 63.15 MB |
| 0.8.5 | 81.44 MB | 65.19 MB | 63.14 MB |
| 0.8.6 | — | — | 63.12 MB |
| 0.8.7 | 80.93 MB | 64.41 MB | 62.86 MB |
| 0.8.8 | 74.84 MB | 59.07 MB | 57.82 MB |
| 0.8.9 | 68.08 MB | 57.75 MB | 56.73 MB |

## Public 0.8.9 update

**Update everyone in your party before queuing.** The [multiplayer service](Online.md#multiplayer-compatibility) groups 0.8.9 players on protocol 13. Parties on 0.8.8 can play in their own pool.

Try the new [cliff routes](Cliffs.md) or [compare the rock faces](../Proof/Validation/Island/089/Details.html). Press **Space** for a vertical jump from a cable. Hold **E** to catch a line in the air. Your motion along the cable sets your direction. Look for sparkles until you land. This build also includes Michael’s inventory and encounter changes, including Bounceberries.

[Download and recovery checks](../Proof/Validation/Online/Updates089.json) cover three complete downloads, 24 signed updates and recovery after a failed launch on each path. From 0.8.8 the public update reached the lobby in 14.4 seconds on Mac and 20.1 seconds on Linux in these tests. The archived Windows launcher used the signed patch in a local cache and reached the lobby in 11.8 seconds under Wine with DXVK. We played a private match with the [Linux](../Proof/Validation/Online/Linux089.json) and [Windows](../Proof/Validation/Online/Windows089.json) packages, jumped from the ravine line and returned to the same party.

| Installed | Mac | Linux | Windows |
| --- | ---: | ---: | ---: |
| 0.8.0 | 45.05 MB | 29.21 MB | — |
| 0.8.1 | 45.51 MB | 29.67 MB | 27.42 MB |
| 0.8.2 | 44.85 MB | 28.13 MB | 27.27 MB |
| 0.8.3 | 44.50 MB | 28.65 MB | 27.63 MB |
| 0.8.4 | 45.16 MB | 28.29 MB | 26.70 MB |
| 0.8.5 | 44.59 MB | 27.78 MB | 26.77 MB |
| 0.8.6 | — | — | 26.74 MB |
| 0.8.7 | 44.47 MB | 27.46 MB | 26.51 MB |
| 0.8.8 | 38.80 MB | 24.81 MB | 22.55 MB |

## Public 0.8.8 update

**Update the whole party before you queue.** [Protocol 12](Online.md#multiplayer-compatibility) keeps the new inventory, terrain, wildlife and rescue rules in sync. Players still on 0.8.7 can play together separately.

Try a rooftop drop at [Grand Sunspire](Sunspire.md) in Goldwind. Search 60 rooms, cross the gallery to the other tower or break through floors to reception. Listen for [footsteps](../Proof/Validation/Island/088/Footsteps.mp4) above you. Use **Tab** to share supplies, walk over compatible ammunition to collect it and hold **E** together to revive a teammate in 2.5 seconds. Compare the [new shotgun spreads and falloff](Combat.md#shotgun-damage-at-distance) before you jump.

On Windows, [sign in once more](Windows.md#keeping-a-game-login-from-088-onward). The game now uses Windows Credential Manager to remember that session.

[Download and recovery checks](../Proof/Validation/Online/Updates088.json) cover all three full downloads, resuming over HTTPS and 24 signed patches. Each update restored the original installation after a simulated startup failure. Sizes below are decimal MB. A dash means that platform skipped a release or starts its direct update window later.

| Running version | Mac | Linux | Windows |
|---|---:|---:|---:|
| 0.7.9 | 42.66 MB | 27.71 MB | — |
| 0.8.0 | 42.73 MB | 27.59 MB | 26.04 MB |
| 0.8.1 | 42.85 MB | 28.09 MB | 26.49 MB |
| 0.8.2 | 42.49 MB | 26.74 MB | 25.66 MB |
| 0.8.3 | 42.42 MB | 26.11 MB | 26.01 MB |
| 0.8.4 | 41.50 MB | 26.56 MB | 24.92 MB |
| 0.8.5 | 42.24 MB | 24.92 MB | 25.32 MB |
| 0.8.6 | — | — | 25.30 MB |
| 0.8.7 | 42.61 MB | 27.02 MB | 24.81 MB |

We tested the final game in a private match with a [Linux host](../Proof/Validation/Online/Linux088.json), a [Windows guest running under Wine with DXVK](../Proof/Validation/Online/Windows088.json) and 98 bots. Both clients saw the clock break, descended to reception, traded shells and a shotgun, finished 23rd and returned to the same party. They used separate profiles on one Linux machine and connected through the public relay. A native Windows playtest is still outstanding.

## Public 0.8.7 update

**Update everyone in the party.** The three desktop clients use [protocol 9](Online.md#multiplayer-compatibility). Mac and Linux advance from 0.8.5. Windows advances from 0.8.6. Friends on the previous protocol can still play with one another while they update.

Rounds travel 20% faster. Jumps reach their peak and land sooner. Your squad gets a shared results screen with an MVP. Eliminated players leave separate ammo piles. Each ammo type has a distinct shape. Run over nectar to pick it up when you have room.

[The release receipts](../Proof/Validation/Online/Updates087.json) include verified archive and patch sizes, SHA-256 checks, resumed downloads and a simulated failed first launch on every path. Sizes use decimal MB. A dash means that platform skipped that release or starts its direct update window later.

| Running version | Mac | Linux | Windows |
|---|---:|---:|---:|
| 0.7.8 | 52.91 MB | 41.09 MB | — |
| 0.7.9 | 26.39 MB | 20.11 MB | 20.67 MB |
| 0.8.0 | 25.75 MB | 19.12 MB | 19.86 MB |
| 0.8.1 | 25.78 MB | 19.22 MB | 19.55 MB |
| 0.8.2 | 24.38 MB | 17.75 MB | 18.98 MB |
| 0.8.3 | 24.07 MB | 16.81 MB | 18.95 MB |
| 0.8.4 | 22.61 MB | 16.97 MB | 18.81 MB |
| 0.8.5 | 24.59 MB | 17.67 MB | 18.46 MB |
| 0.8.6 | — | — | 19.75 MB |

A [Linux host](../Proof/Validation/Online/Linux087.json) and a [Windows guest under Wine](../Proof/Validation/Online/Windows087.json) dropped at Mirror Flats with 98 bots. Both minimaps showed 99 fighters with 58 seconds left and 88 fighters with 2 minutes 48 seconds after the first storm change. The clients used separate displays and the live relay on one GPU machine. A separate software-rendered host below one frame per second accumulated 11 seconds of timer drift. Both accelerated clients quit normally.

## Windows 0.8.6

[Windows 0.8.6](../Proof/Validation/Online/Windows086.json) adds timestamped publisher signatures on all three game programs. The [download tests](../Proof/Validation/Online/Updates086.json) verified the full archive, range resume and eight signed patches over HTTPS. An install on 0.8.5 downloads 15,212 bytes. All eight previous launchers rolled back after simulated failure and started the new lobby under Wine with DXVK.

Windows 0.8.6 and Mac and Linux 0.8.5 share protocol 8. A private Linux host and Windows guest landed in the same 100-fighter match and both recorded the first elimination.

## Public 0.8.5 update

[Mac, Linux and Windows 0.8.5](../Proof/Validation/Online/Updates085.json) use protocol 8 and remain compatible with 0.8.4. The lobby warns you before you play an imperfect trial. A win keeps it permanently. On a first loss the locker removes the trial from play and clears the local download once the server confirms the deletion. It never enters the Blender.

| Installed version | Mac patch | Linux patch | Windows patch |
| --- | ---: | ---: | ---: |
| 0.7.7 | 54.04 MB | 42.76 MB | 41.87 MB |
| 0.7.8 | 53.89 MB | 42.40 MB | 41.22 MB |
| 0.7.9 | 26.28 MB | 21.24 MB | 21.37 MB |
| 0.8.0 | 26.00 MB | 20.12 MB | 20.52 MB |
| 0.8.1 | 25.32 MB | 20.24 MB | 20.16 MB |
| 0.8.2 | 24.24 MB | 18.45 MB | 19.65 MB |
| 0.8.3 | 23.10 MB | 16.30 MB | 18.16 MB |
| 0.8.4 | 16.67 MB | 15.98 MB | 18.75 MB |

[Download and rollback tests](../Proof/Validation/Online/Updates085.json) cover all three public archives and 24 signed patches. The original Mac and Linux launchers completed real upgrades from 0.8.4 and 0.7.7 over HTTPS. [Windows tests](../Proof/Validation/Online/Windows085.json) applied all eight patches offline under Wine with DXVK and compared every file with the published game. Apple notarized the Mac app. The Windows 0.8.5 binaries shipped without an Authenticode signature.

## Public 0.8.4 update

[Mac, Linux and Windows 0.8.4](../Proof/Validation/Online/Updates084.json) use multiplayer protocol 8. This release records [weapon statistics](Online.md#weapon-balance) and leaves the party when you confirm a restart. Your currently installed game manages the restart, so leave the party manually when installing 0.8.4 for the first time.

| Installed version | Mac patch | Linux patch | Windows patch |
| --- | ---: | ---: | ---: |
| 0.7.6 | 72.62 MB | 55.45 MB | 53.46 MB |
| 0.7.7 | 54.04 MB | 42.80 MB | 41.57 MB |
| 0.7.8 | 53.90 MB | 42.38 MB | 41.02 MB |
| 0.7.9 | 27.10 MB | 22.54 MB | 21.22 MB |
| 0.8.0 | 25.94 MB | 20.19 MB | 19.34 MB |
| 0.8.1 | 25.27 MB | 20.48 MB | 17.64 MB |
| 0.8.2 | 24.11 MB | 18.43 MB | 18.71 MB |
| 0.8.3 | 23.90 MB | 15.68 MB | 20.89 MB |

The release checks verified all three downloads, byte-range resume and all 24 signed patches over HTTPS. Each launcher restored all eight prior versions after a simulated launch failure. [Windows tests](../Proof/Validation/Online/Windows084.json) ran under Wine with DXVK on Linux.

## Public 0.8.3 update

The 0.8.3 Mac, Linux and Windows releases use the same multiplayer protocol as 0.8.2. The signed updates from 0.8.2 are 22.5 MB, 18.4 MB and 19.0 MB respectively. All three were applied to the old game trees and verified against the new ones. We checked full HTTPS downloads, resume requests and the signed steps.

Two isolated Linux Shipping clients reached the same private 100-fighter countdown. One sent 233 packets and received 271, and the other received 233 and sent 271. Both restored login after restart. The test ended at countdown and used CPU rendering on the same Linux machine. Separate cross-platform development tests played matches with Linux as both guest and host. Windows launch verification used Wine and DXVK.

## Public 0.8.2 update

On the Play screen choose **Restart for 0.8.2**. This release [can play with 0.8.1](../Proof/Validation/Online/Relay082.json). Check your version in the lower right of the lobby. Use **F** for the hammer and **G** or **H** for nectar on 0.8.2. **V** is still quick strike. Listen for deeper footsteps from larger characters. If you already kept the skin, the match report shows your wins and losses with it.

| Installed version | Mac patch | Linux patch | Windows patch |
| --- | ---: | ---: | ---: |
| 0.7.4 | 71.18 MB | 54.49 MB | — |
| 0.7.5 | 71.86 MB | 54.91 MB | — |
| 0.7.6 | 71.96 MB | 54.43 MB | 53.32 MB |
| 0.7.7 | 52.99 MB | 42.00 MB | 41.70 MB |
| 0.7.8 | 53.83 MB | 42.44 MB | 41.08 MB |
| 0.7.9 | 26.88 MB | 20.80 MB | 20.83 MB |
| 0.8.0 | 25.88 MB | 18.97 MB | 19.18 MB |
| 0.8.1 | 24.88 MB | 18.82 MB | 16.88 MB |

If your version is older than the table, take the intermediate patch offered by Play and check again after restarting.

[All 22 patches](../Proof/Validation/Online/Updates082.json) passed public download and rollback checks. We verified the archives and byte-range downloads for each platform. The archived 0.8.1 launchers reached the lobby in 14.4 seconds on Mac, 10.7 on Linux and 11.9 under Wine, timed from patch application. [The Windows test](../Proof/Validation/Online/Windows082.json) used a local signed patch and Direct3D 11 with DXVK. A native Windows PC still needs testing.

## Public 0.8.1 update

Update the whole party in **Play**. This release moves matchmaking to [protocol 8](Online.md#multiplayer-compatibility). Fast cars launch an opponent and keep most of their momentum. Use **Z** to hand off your current weapon or **X** to share up to a magazine of spare ammo. **0** selects the hammer. See [controls and combat](Play.md).

| Installed version | Mac patch | Linux patch | Windows patch |
| --- | ---: | ---: | ---: |
| 0.7.3 | 72.25 MB | 53.97 MB | — |
| 0.7.4 | 71.77 MB | 53.68 MB | — |
| 0.7.5 | 70.64 MB | 54.17 MB | — |
| 0.7.6 | 71.50 MB | 53.90 MB | 52.74 MB |
| 0.7.7 | 53.53 MB | 41.44 MB | 41.15 MB |
| 0.7.8 | 53.34 MB | 40.69 MB | 39.91 MB |
| 0.7.9 | 26.61 MB | 19.64 MB | 20.37 MB |
| 0.8.0 | 25.39 MB | 18.31 MB | 18.81 MB |

Players on 0.7.0 through 0.7.2 can take the intermediate update offered in Play and check again after restarting. Look for **0.8.1** in the bottom-right corner of the lobby.

[All 21 patches](../Proof/Validation/Online/Updates081.json) passed public download and rollback checks. Each full download also passed checksum and range-resume checks. Archived 0.7.3 and 0.8.0 updaters on Mac and Linux reached the lobby over the public update path. On Windows the five archived launchers used [signed patches from a local cache under Wine](../Proof/Validation/Online/Windows081.json). These checks leave native Windows hardware untested.

## Public 0.8.0 update

**Update everyone in your party before queuing.** [Multiplayer protocol 7](Online.md#multiplayer-compatibility) supports matches with 100 fighters and parties of up to four. Open your profile by clicking your name to see your stats and owned skins. Try the [new firing rhythm and reticles](Combat.md) on the island. Look for the new nursery at Orchid, the snow shelves under the rail viaduct and the shaded market in Saffron Dunes.

| Installed version | Mac patch | Linux patch | Windows patch |
| --- | ---: | ---: | ---: |
| 0.7.2 | 70.90 MB | 53.63 MB | — |
| 0.7.3 | 71.45 MB | 53.67 MB | — |
| 0.7.4 | 70.75 MB | 53.68 MB | — |
| 0.7.5 | 69.73 MB | 53.85 MB | — |
| 0.7.6 | 70.53 MB | 53.43 MB | 52.35 MB |
| 0.7.7 | 52.26 MB | 40.99 MB | 40.90 MB |
| 0.7.8 | 52.18 MB | 40.72 MB | 40.10 MB |
| 0.7.9 | 24.71 MB | 18.99 MB | 19.94 MB |

On 0.7.0 or 0.7.1, accept the intermediate version in Play, then restart once more for 0.8.0. Check the version in the bottom right corner of the lobby.

[All 20 patches](../Proof/Validation/Online/Updates080.json) passed public HTTPS verification. Each updater restored its previous installation after a simulated launch failure. With the download complete, the archived 0.7.9 updaters installed 0.8.0 and reached the lobby in 15.68 seconds on Mac and 10.49 seconds on Linux. Apple notarized the Mac build. [Windows testing](../Proof/Validation/Online/Windows080.json) covered a fresh installation and four archived updaters using Wine with DXVK. Native Windows remains untested.

## Public 0.7.9 update

**Update everyone in your party before queuing.** This release uses [multiplayer protocol 6](Online.md#multiplayer-compatibility). It changes [weapon upgrades](Combat.md#weapon-finishes-and-upgrades) and the shape of the ground under [snowdrifts](../Proof/TeaTerraces.mp4). It also fixes a legacy rig that could miss [downed motion](SkinQA.md#checking-downed-motion-on-shipped-skins) in play.

If two copies are open, the [inactive offline lobby](Performance.md#what-affected-play) now runs at 15 FPS. Returning to that window restores the normal frame limit. If a match still stutters, [check the local frame timings](Play.md#reporting-a-slowdown).

| Installed version | Mac patch | Linux patch | Windows patch |
| --- | ---: | ---: | ---: |
| 0.7.1 | 71.06 MB | 53.60 MB | — |
| 0.7.2 | 71.19 MB | 53.33 MB | — |
| 0.7.3 | 71.42 MB | 53.02 MB | — |
| 0.7.4 | 70.75 MB | 52.97 MB | — |
| 0.7.5 | 70.58 MB | 54.74 MB | — |
| 0.7.6 | 70.76 MB | 53.04 MB | 51.86 MB |
| 0.7.7 | 52.61 MB | 39.66 MB | 40.05 MB |
| 0.7.8 | 52.81 MB | 39.56 MB | 38.83 MB |

On 0.7.0, install 0.7.8 first, then restart again for 0.7.9. Both patches are available from Play.

[All 19 patches](../Proof/Validation/Online/Updates079.json) passed HTTPS verification and restored the previous build after a simulated launch failure. The original Mac and Linux 0.7.8 updaters downloaded the public patch. Applying it and reaching the lobby took 14.33 seconds on Mac and 9.66 seconds on Linux, excluding the download. The Mac 0.7.7 updater reached the lobby directly in 14.12 seconds. The Mac archive passed Gatekeeper. The [Windows tests](../Proof/Validation/Online/Windows079.json) covered a fresh install and three updates from a local patch cache under Wine and DXVK. Native Windows remains untested.

## Public 0.7.8 update

This release fixed party departures and Linux relay startup, added playtest crash logs and returned rescued teammates to the air above the ambulance. It shares protocol 5 with 0.7.7.

| Installed version | Mac patch | Linux patch | Windows patch |
| --- | ---: | ---: | ---: |
| 0.7.0 | 40.03 MB | 31.89 MB | — |
| 0.7.1 | 49.11 MB | 34.00 MB | — |
| 0.7.2 | 48.80 MB | 35.20 MB | — |
| 0.7.3 | 49.61 MB | 35.51 MB | — |
| 0.7.4 | 48.57 MB | 35.39 MB | — |
| 0.7.5 | 48.85 MB | 33.93 MB | — |
| 0.7.6 | 48.63 MB | 34.82 MB | 30.52 MB |
| 0.7.7 | 24.24 MB | 17.27 MB | 16.94 MB |

[All 18 patches](../Proof/Validation/Online/Updates078.json) passed HTTPS verification. Each restored the previous installation after a simulated launch failure. Both Windows launchers also reached the lobby after applying a locally cached patch under Wine with DXVK. The Windows tests ran on Linux.

## Public 0.7.7 update

Update the whole party before queuing. The recovery token and the new exit rules use protocol 5. [Eight multiplayer checks](../Proof/Validation/Online/Relay077.json) covered cross-platform revives and ambulance returns, both exit orders and a four-player finish. The [player guide](Play.md) covers the new controls.

| Installed version | Mac patch | Linux patch | Windows patch |
| --- | ---: | ---: | ---: |
| [0.7.0](../Proof/Validation/Online/Direct070to077.json) | 40.65 MB | 31.82 MB | — |
| [0.7.1](../Proof/Validation/Online/Direct071to077.json) | 49.80 MB | 34.04 MB | — |
| [0.7.2](../Proof/Validation/Online/Direct072to077.json) | 49.61 MB | 33.92 MB | — |
| [0.7.3](../Proof/Validation/Online/Direct073to077.json) | 50.66 MB | 34.08 MB | — |
| [0.7.4](../Proof/Validation/Online/Direct074to077.json) | 49.99 MB | 33.92 MB | — |
| [0.7.5](../Proof/Validation/Online/Direct075to077.json) | 49.66 MB | 33.52 MB | — |
| [0.7.6](../Proof/Validation/Online/Direct076to077.json) | 49.40 MB | 33.65 MB | [30.16 MB](../Proof/Validation/Online/Windows077.json) |

Each original Mac and Linux helper fetched its signed update over HTTPS and reached the new lobby. The Windows 0.7.6 launcher installed the signed patch from a prefilled cache under Wine and DXVK, and every installed file matched the fresh 0.7.7 ZIP. Separate failed launch tests restored all 15 previous installations. The Mac archive passed Gatekeeper. Native Windows remains untested.

## Public 0.7.6 update

This release makes [bullet flight and impacts](../Proof/Combat/Flight076.mp4) easier to follow. Bullet speed, drop and damage are unchanged. [Four scripted matches](../Proof/Validation/Online/Relay076.json) covered Mac and Linux hosting and a mixed party on 0.7.5 and 0.7.6 in both directions.

| Installed version | Mac patch | Linux patch |
| --- | ---: | ---: |
| [0.7.0](../Proof/Validation/Online/Direct070to076.json) | 33.98 MB | 20.81 MB |
| [0.7.1](../Proof/Validation/Online/Direct071to076.json) | 24.74 MB | 18.55 MB |
| [0.7.2](../Proof/Validation/Online/Direct072to076.json) | 24.36 MB | 18.22 MB |
| [0.7.3](../Proof/Validation/Online/Direct073to076.json) | 24.91 MB | 17.53 MB |
| [0.7.4](../Proof/Validation/Online/Direct074to076.json) | 23.98 MB | 17.40 MB |
| [0.7.5](../Proof/Validation/Online/Direct075to076.json) | 21.00 MB | 17.68 MB |

All twelve original updaters reached the new lobby using the public signed patches. Simulated failed launches restored each previous build. The Mac tests checked the stapled ticket and Gatekeeper. The Linux games rendered with software Vulkan.

## Public 0.7.5 update

On Mac, an older Keychain entry that requires confirmation now opens the guest lobby. Use **Multiplayer → Sign in or create account** to link again. [How the Mac session works](Mac.md#game-sign-in-at-launch). Both platforms improve [weapon contact for broad sleeves](../Proof/Validation/Timing/GPU/WideGrips075.json).

| Installed version | Mac patch | Linux patch |
| --- | ---: | ---: |
| [0.7.0](../Proof/Validation/Online/Direct070to075.json) | 34.58 MB | 20.19 MB |
| [0.7.1](../Proof/Validation/Online/Direct071to075.json) | 24.21 MB | 18.33 MB |
| [0.7.2](../Proof/Validation/Online/Direct072to075.json) | 24.55 MB | 18.03 MB |
| [0.7.3](../Proof/Validation/Online/Direct073to075.json) | 19.49 MB | 17.07 MB |
| [0.7.4](../Proof/Validation/Online/Direct074to075.json) | 19.36 MB | 16.19 MB |

All ten original update helpers verified the public patch, applied it to a disposable copy and reached the new lobby. A separate failed-launch test on each route restored the older app.

## Public 0.7.4 update

All four earlier 0.7 builds can reach 0.7.4 with one restart. The tests used the updater in each released game, fetched the public signed patch and checked the resulting installation. The fresh downloads were 1,197.43 MB on Mac and 1,146.22 MB on Linux.

| Installed version | Mac patch | Linux patch |
| --- | ---: | ---: |
| [0.7.0](../Proof/Validation/Online/Direct070to074.json) | 34.63 MB | 20.67 MB |
| [0.7.1](../Proof/Validation/Online/Direct071to074.json) | 22.77 MB | 18.08 MB |
| [0.7.2](../Proof/Validation/Online/Direct072to074.json) | 22.76 MB | 17.94 MB |
| [0.7.3](../Proof/Validation/Online/Updates074.json) | 17.10 MB | 9.59 MB |

All eight installations reached the new lobby. Each route also restored the starting version in a separate failed-launch test. The Mac builds passed Apple’s distribution checks. Linux used software Vulkan. Sizes are decimal MB.

## First notarized Mac update

Version 0.7.3 moved Mac downloads to Developer ID signing with a stapled Apple ticket. The [0.7.2 updaters](../Proof/Validation/Online/Updates073.json) applied 22.44 MB on Mac and 17.83 MB on Linux. The new lobby appeared 14.78 s and 25.31 s after download respectively. The same helper checks passed for direct updates from [0.7.0](../Proof/Validation/Online/Direct070to073.json) and [0.7.1](../Proof/Validation/Online/Direct071to073.json). All six routes restored the previous version after a simulated startup failure. Linux used software Vulkan.

## Public 0.7.2 update

The patch steadies the transition into and out of a sniper scope near ledges. It improves hand placement when swapping guns and climbing, refines hammer contact for coiled characters and fixes a colored band on Linux software Vulkan. [Mixed-version parties](../Proof/Validation/Online/Relay072.json) and [cross-platform LAN matches](../Proof/Validation/Online/CrossPlay072.json) completed with either player hosting.

| Platform | Full 0.7.2 download | Patch from 0.7.1 | Fraction of download | Apply and reach lobby |
| --- | ---: | ---: | ---: | ---: |
| Apple silicon Mac | 1,197.5 MB | 16.45 MB | 1.37% | 14.90 s |
| Linux x86-64 | 1,146.2 MB | 16.74 MB | 1.46% | 20.31 s |

[The public updater tests](../Proof/Validation/Online/Updates072.json) used copies of the game on each platform. The original 0.7.1 helpers downloaded and verified both patches. Each updated installation matched the tested release and reached the lobby. The clock starts after download. The Mac app was locally signed and Linux used software Vulkan. After 0.7.2 went live we also tested the original 0.7.0 to 0.7.1 route.

[Direct upgrade tests](../Proof/Validation/Online/Direct072.json) then took both original 0.7.0 helpers to 0.7.2 with **one restart**. Installation hashes matched the two-step route. On disposable copies of both games we also forced a failed startup after the swap. Each platform restored the full original installation.

| From 0.7.0 to 0.7.2 | Two downloads | Direct download | Apply and reach lobby |
| --- | ---: | ---: | ---: |
| Apple silicon Mac | 42.79 MB | 25.68 MB | 14.61 s |
| Linux x86-64 | 35.92 MB | 19.62 MB | 20.41 s |

## Public 0.7.1 update

[The first public patch test](../Proof/Validation/Online/Updates071.json) used the original 0.7.0 helpers on disposable copies of the published game. Each verified the production signature, downloaded its patch over HTTPS and matched the staged client. The test then applied the update and verified that the new lobby acknowledged startup. Both new clients reported that they were current.

| Platform | Full 0.7.1 download | Patch from 0.7.0 | Fraction of download | Apply and reach lobby |
| --- | ---: | ---: | ---: | ---: |
| Apple silicon | 1,197.5 MB | 26.3 MB | 2.20% | 15.48 s |
| Linux x86-64 | 1,146.2 MB | 19.2 MB | 1.67% | 19.60 s |

Sizes use decimal MB. Timings start after download. Linux used software Vulkan. Separate Linux tests clicked **Restart** in a private desktop using a loopback server and a test key. The normal replacement opened the new lobby. When the new game exited before acknowledging startup, the helper restored the previous lobby and all 28 files matched the original installation.

**Parties can update one player at a time.** [Mixed-version parties](../Proof/Validation/Online/Relay071.json) played over the relay with each version hosting. Both use protocol 4 and the 0.7.0 Unreal network version. Keep the handshake aligned only for releases with compatible replication layouts, remote calls and serializers. A protocol change needs a new handshake and matchmaking gate.

## First release tests

The [0.7.0 rehearsal](../Proof/Validation/Online/Updates070.json) used copies of the previous release on the target platforms. Each reconstructed game confirmed its new lobby. Both published 0.7.0 helpers later recognized their installed version as current over HTTPS.

| Platform | Full download | Binary delta in test | Fraction of download |
| --- | ---: | ---: | ---: |
| Apple silicon | 1,197.5 MB | 40.6 MB | 3.39% |
| Linux x86-64 | 1,146.2 MB | 29.3 MB | 2.56% |

This measures the change between two particular releases. A large replacement of textures, music or character assets can increase the next download. The 0.6.0 player has no patch helper. The first public update starts from 0.7.0.

## Release checklist

Use the [Mac](Mac.md), [Linux](Linux.md) and [online release](Online.md) instructions. The desktop helper and build tools share the Go module in `Server`. The publisher needs its original, tested archive for each platform and version in the private archive directory. Keep the archives, the live release receipts, prior signed steps and their R2 objects.

The release signing seed belongs in a private 0600 file outside the repository, by default `~/.config/promptknight/release.ed25519` or the path in `PK_RELEASE_KEY`. Keep a secure offline backup. The game, relay and build agents only need the verification key. A different key cannot produce an update accepted by already installed clients.

```sh
(cd Server && go test -race -count=1 ./... && go run ./cmd/pkdelta -keycheck)
.venv/bin/python Server/ops/test_publish.py
.venv/bin/python Server/ops/test_release_set.py
.venv/bin/python Server/ops/test_direct.py
.venv/bin/python Server/ops/test_idle.py
node --test Server/ops/test_assets.mjs
```

### Coordinated multiplayer releases

When the multiplayer protocol changes, use one publish command for all three platforms. This lets someone who is waiting for Apple prepare Windows and Linux without moving any players to a different protocol.

Stage each tested archive on the release Mac. Substitute the previous public version and the new version in the example below. Use the same two versions throughout.

```sh
base=0.7.8
target=0.7.9
.venv/bin/python Server/ops/publish.py stage --developer-id
.venv/bin/python Server/ops/publish.py stage --platform linux
.venv/bin/python Server/ops/publish.py stage --platform windows
.venv/bin/python Server/ops/release_set.py prepare "$base" "$target"
.venv/bin/python Server/ops/release_set.py check "$base" "$target"
```

When the platforms have different starting versions, pass the same `--base-for` option to **prepare**, **check**, **publish** and **verify**. For example, `release_set.py check 0.8.5 0.8.7 --base-for windows=0.8.6` checks Mac and Linux from 0.8.5, Windows from 0.8.6 and all three targets at 0.8.7. Each step must still match its own live archive, checksum and signed index. An earlier update link stays intact for clients that need two steps.

To prepare a single staged archive early, append `--platform linux`, `--platform windows` or `--platform mac` to **prepare**. Preparation builds and signs the binary patch, verifies the reconstructed files and reads the archive and patch back from private storage. Keep the staged archives and receipts for the launch and rollback tests below. **Check** compares the files with those receipts, verifies the signed steps using the game’s public key and checks the current versions over HTTPS. It needs no signing key.

After testing, run the following command once.

```sh
.venv/bin/python Server/ops/release_set.py publish "$base" "$target"
```

The publisher checks every private download again before sending a single request to the server. The server locks out competing publishers and checks all three previous versions and checksums before changing any pointer. Each platform file is replaced atomically. A write error restores the files already replaced. The three replacements are separate filesystem operations, so a machine crash could still interrupt them. If interrupted, repeat **check** and **publish** with the same versions and files. Matching targets stay in place. A conflicting version, checksum or signed step stops the operation. Use **verify** in place of **publish** for a read-only repeat of the public download checks.

### Single-platform releases

For a compatible change to one platform, stage a tested release, then use the regular publish command for that platform. From 0.7.0 onwards, the publisher checks the previous archive against the live receipt, generates a patch, reconstructs and verifies the target in a scratch directory and signs the step. It uploads the full install for new players and the patch for existing ones. The public manifest only becomes available once its destination is promoted. The final check downloads the published patch and compares its length and SHA-256. Never reuse a live version number for a different build.

For an interrupted Linux upload, run the same publish command again. If a new cook advanced the project version, specify the original archive with `--staged-version 0.7.3`. The publisher rechecks the staged size and hash before resuming the upload.

### Optional direct updates

Once the normal route is public, list its versions in order. Keep both endpoint archives and each signed adjacent manifest. For 0.7.2 we used these commands on each platform, substituting `linux` for `mac` for the Linux test.

```sh
.venv/bin/python Server/ops/direct.py stage mac 0.7.0 0.7.1 0.7.2
(cd Server && PK_TEST_FROM=0.7.0 PK_TEST_BEFORE="$BEFORE" PK_TEST_DELTA="$PATCH" \
  go test ./cmd/pkupdate -run '^TestStagedRollback$' -v -count=1)
.venv/bin/python Server/ops/direct.py publish mac 0.7.0 0.7.1 0.7.2
```

Supply the absolute path to the old installation as `BEFORE` and the signed local .pkd as `PATCH`. Leave the .json sidecar beside it. The builder and the service verify two to eight adjacent signatures, matching installed trees at every step, distribution status and a smaller download. The service keeps the historical steps and can still serve an earlier patch by its signed digest during a promotion. A missing or invalid shortcut falls back to the best verified route. A client farther behind can install the newest verified patch within this window and check again from there.

`Server/ops/deploy.py service` deploys the companion binary independently of the web files and settings. This mode requires a healthy previous service. It uses a local HTTPS request to distinguish the proxy's HTTP connection from a busy relay, aborts when unable to establish a quiet interval and restores the previous binary if startup fails. This is a point-in-time check. Use a quiet deployment window since parties are held in memory.

### Test a candidate

To rehearse a real replacement without a live release, extract the previous and candidate archives into separate directories on the target platform. Supply the two absolute **application directory** paths and the old version. The opt-in test copies the old app to a temporary directory, builds a patch with a disposable key, serves it on loopback, installs it and starts the actual updated game in a fresh offscreen profile. Linux hosts with software Vulkan can set `PK_TEST_LVP` to the ICD file. Set `PK_TEST_NOTARIZED=1` when checking a notarized Mac candidate.

```sh
cd Server
PK_TEST_BEFORE="$BEFORE" PK_TEST_AFTER="$AFTER" PK_TEST_FROM="$OLD_VERSION" \
    go test ./cmd/pkupdate -run '^TestNativeGame$' -v -count=1 -timeout=9m
```

After publishing, run the same command with `PK_TEST_PUBLISHED=1` and the two consecutive release archives extracted. The older game's own helper fetches and verifies the public step over HTTPS. The test then checks the signed target against the newer archive, installs it in the temporary copy and waits for the new lobby. This mode requires both archives to contain an updater.

For a real lobby check on Linux, run this from the project root with a disposable workspace, the absolute path to an extracted Linux game folder and the version printed by its helper. The test requires the tools listed in [linux_update.sh](../Tools/Network/linux_update.sh). It uses a separate, network-isolated X display. Only the old test helper can talk to the loopback host or accept the temporary signature.

```sh
stage=$(mktemp -d)
(cd Server && PK_LOBBY_GAME="$GAME" PK_LOBBY_TO="$VERSION" PK_LOBBY_FIXTURE="$stage/test" \
  go test ./cmd/pkupdate -run '^TestLinuxLobbyFixture$' -v -count=1 -timeout=6m)
mkdir "$stage/run"
bash Tools/Network/linux_update.sh "$GAME" "$stage/run" "$stage/test"
```

The normal test clicks Restart, opens the new lobby, checks the window dimensions, receipt and removal of the previous tree, then compares every installed file and executable bit with the candidate. Repeat in another temporary directory with `PK_LOBBY_ABORT=1` on the Go test to simulate a new build that exits before reporting success. The previous game must return and skip re-downloading the failed patch. Neither test changes the supplied installation.
