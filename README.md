# PromptKnight

Win the match and the character is yours. Lose a normal trial and the skin goes into the Blender, where another player can draw it. [Imperfect trials](Docs/Studio.md#what-happens-after-a-trial) disappear on a loss.

[Website](https://promptknight.fun) · [Mac download](https://promptknight.fun/download/mac) · [Windows download](https://promptknight.fun/download/windows) · [Linux download](https://promptknight.fun/download/linux) · [Skin studio](https://promptknight.fun/studio) · [Build from source](#build-from-source) · [Cricket study](Proof/Cricket.html)

[Explore the island in 36 views and 19 sound samples](Proof/Excursion.html) · [Sound design](Docs/Sound.md) · [Rival behavior](Docs/Bots.md) · [How updates work](Docs/Updates.md)

[Cliffs and ravines](Docs/Cliffs.md) · [Find a zipline](Proof/Validation/Island/090/Lifts.html) · [Watch three rides and a midair catch](Proof/Validation/Island/090/Traverse.mp4)

[Grand Sunspire](Docs/Sunspire.md) · [Watch the 2:06 tour](Proof/Validation/Island/088/Sunspire.mp4) · [Explore 60 rooms](Proof/Validation/Island/088/GrandSunspire.html) · [Compare 70 views](Proof/Validation/Island/088/Sunspire.html)

[From prompt to player](Docs/PromptToRig.md) · [Interactive rig comparison](https://promptknight.fun/rigging) · [Download the rigging skill](https://promptknight.fun/assets/rigging/prompt-to-rig.zip)

## First match

- **Apple silicon Mac.** Extract the ZIP, move **PromptKnight.app** to Applications and open it. The download is signed with Developer ID and notarized by Apple.
- **Windows x86-64.** Extract the whole ZIP to a writable folder. Open `PromptKnight.exe` next to the `Game` folder to get updates. [Windows builds](Docs/Windows.md) from 0.8.6 are signed by **Diffui, Inc.** SmartScreen can warn about a new download. Check the publisher under **More info**.
- **Linux x86-64.** [Verify and extract the archive](Docs/Linux.md#play), then run `./PromptKnight/PromptKnight.sh` with a Vulkan driver.

Check the installed version at the bottom right of the lobby. On 0.7.0 and later, choose **Restart for** when an [update](Docs/Updates.md) is ready. Earlier versions need one full download from the site. Everyone in your party should install the [same multiplayer version](Docs/Online.md#multiplayer-compatibility). [0.8.8](Docs/Updates.md#public-088-update) adds the Grand Sunspire hotel, shared revives, a supply backpack and saved Windows sign-in. [0.8.7](Docs/Updates.md#public-087-update) introduced faster rounds, shorter jumps, an end-of-match squad MVP and separate ammunition piles. [0.8.3](Docs/Updates.md#public-083-update) added a Friends shortcut, party invites from any member, Linux sign-in persistence and a [connection timeline](Docs/Play.md#diagnosing-a-multiplayer-join). **F** equips the hammer and **G** or **H** quick-uses a health or shield item. **V** makes a quick strike. Hand off your weapon with **Z** or spare ammunition with **X**. Big characters have deeper footsteps and small ones have higher footsteps. The match report shows your record with a skin you already won. See the [play guide](Docs/Play.md) and [gun handling notes](Docs/Combat.md). The island, sounds, weapons and **35 playable skins** are included for offline play. Local development builds also include five Meshy comparison rigs in the Motion Lab.

1. Your first skin is assigned at random. A new custom creation gets a one-match trial automatically. Practice on the island without spending the trial.
2. Select **Play Solo** or press **Enter**. You have eight seconds to click your landing spot on the map. Steer the glider with **WASD**. Listen for the choir near a chest. Every building starts with at least one chest. Press **E** to open it and again to take a weapon. Walk over ammo and press **E** to pack supplies. Keep moving toward the safe circle. You face 99 bots in Solo. Multiplayer has 100 seats for any mix of people and bots. Each party can have up to four people.
3. A win makes that skin permanent. A later loss leaves an owned skin in your locker. Use **A** and **D** to switch between earned skins and your current draw. **B** returns to the same draw until that match is settled.
4. Each weapon class has [three models](Proof/Damage.html#standard/shotgun/common/conch/15). Hold **Tab** and hover a weapon to [compare it with its peers](Docs/Combat.md#inspect-your-weapons). Click to drop a gun or spare ammo. Press **E** to pack a supply or **B** to use it immediately. Select a slot with **1–5** or the wheel, then left-click to use one item. Hold **Tab** to reorder and share supplies. Press **M** for the map. Hold **E** to upgrade an exact match or exchange a weapon when all five slots are full. The old gun drops with its rounds and rarity.

Tap **C** while running to slide. A steep descent carries you until the ground levels out. Press **Space** to jump out of the slide or hold it as you approach a ledge to pull yourself over. Hold **Shift** for a burst of speed. Use **E** beside a vehicle to take an open seat. Drivers can hold **Shift** while accelerating to boost and left-click to honk. Passengers can aim, fire and reload.

Hold **E** next to a downed teammate to [help them up](Proof/DownAndRevive.mp4). One rescuer needs five seconds. Two working together need 2.5 seconds. If they’re eliminated, collect their recovery token and hold **E** at an ambulance for ten seconds. The light column gives your position away. Your teammate glides back down from the sky. Press **Tab** on the results screen to see [squad stats](Docs/Play.md#rescue-and-results).

[Sol, the knight with the crimson plume](Proof/Combat/Lobby.png), is the PromptKnight mascot. In a development build, open [**Motion Lab → Gear**](Proof/Combat/MotionLab.png) and select any of the five swatches under **Finish**. Drag to orbit the character and watch the gold catch the light. Previewing a weapon leaves your locker and inventory unchanged.

Blue flashes mean the shield absorbed damage. Breaking the shield sends glass fragments outward. Red droplets mean the hit cost health. An eliminated player bursts into sparks and drops weapons, spare ammo, fruit, Shell shields and remaining Nectar. The ammo display shows the rounds in the magazine followed by the reserve.

Follow the [paved circuit](Proof/Motors/Highway.png) for the best steering and braking. Take dirt roads to cut across the island. Build up speed before a hill to [jump the crest](Proof/Motors/Crest.mp4). The suspension compresses on landing.

[Hear the same rifle from increasing distances](Proof/Motors/Distance.m4a). The recording moves from the player’s own gun to 6, 45, 75, 126, 274, 482 and 565 metres. The last firing position is beyond the 600 metre limit, so only the background is audible.

Watch the [amber marks](Proof/Motors/Bearing.png) around your crosshair for distant gunfire. Hold **E** over an exact duplicate to upgrade a gun. Each tier adds a [weapon perk](Docs/Combat.md), such as a larger magazine or a scope. Look for the upgrade card below the compass. It moves to the left edge when you aim. Open **Settings → Video settings** to choose a window mode, resolution, render scale, frame cap and vertical sync. Enable **Show FPS** to check performance while you play. For a 5120 × 1440 display on an M2 Ultra, [start at 90% render scale](Docs/Play.md#video-settings).

To jump through a tea mill, choose **Island practice**. Press **M**, then **J** for **Roof jump**. Press **E** to get in and hold **W + Shift** up the ramp. Look back for loot on the upper deck.

To try a full car by yourself, choose **Island practice**. Press **M**, then **B** to start a wall run. Press **E** to take the wheel, then hold **W**. The first run leads straight to a breakable wall at Beacon Hill. Three animated passengers ride along.

[Controls, multiplayer and the Motion Lab](Docs/Play.md) · [Make your own character](Docs/Studio.md) · [Production target](Docs/Production.md)

## Play together

Choose **Multiplayer → Sign in or create account**. Match the game code in your browser. Add friends by username or from **•••** beside a party member. A party can bring up to 100 players and eight observers into one match. Open **Squads** to join a friend’s team, start another squad or watch a squad. As an observer, enable **Auto sub** before the match or press **E** within six seconds when a player on your squad leaves mid-fight. The party host can appoint moderators. Both can lock squads, move players, kick members, auto-group, shuffle or balance the teams. Pick a skin and use **Ready up** to signal you’re set. The party host can choose **Start anyway** once everyone is in the game lobby with a valid skin. Bots fill unclaimed player slots. The first person in each squad picks [one landing site](Proof/Validation/Online/SquadDrop.png) for up to four players. Only your squad sees your pings. Friends on another team can fight you. [Online play and local rooms](Docs/Play.md#play-with-friends) · [Hosting and release checks](Docs/Online.md)

## Create a skin

Click **Describe a new skin**. Describe one original character and submit it. The studio detects anatomy automatically from the description and any reference image. For example, try “A lemon yellow pufferfish with teal spots, coral spines, green fins, one big tooth and a tilted sailor cap.” You can keep playing while the studio works.

Sign in for the free queue or start in the [web studio](https://promptknight.fun/studio). You can use a reference image. Sabin builds and rigs a new TRELLIS.2 character, then solves motion from its own camera takes. Check **Multiplayer → My skins** for queue position and an estimate. The blue six-legged cricket took 40 min 34 s through the free queue, including an extra sculpt. The [green cricket study](Proof/Validation/Timing/Cricket/Comparison.json) used 42 parallel 480p clips from fal. Rapid costs $5 USD including tax. The info button next to the queues explains where that money goes. [Timing and costs](Docs/Production.md)

## Inspect the work

Open [Six legs in motion](Proof/Cricket.html) locally after cloning. Step through two six-legged characters, compare every gun class and check tracker drift against a source take. The [production clock](Proof/Production.html) lets you adjust the camera schedule. [Compare the snow drifts](Proof/Drifts.html) or [explore the frame times](Proof/FramePacing.html) from the latest [performance tests](Docs/Performance.md). The [full film index](Docs/FilmRoom.md) also lists optional local captures that are excluded from Git.

| Check | Evidence |
| --- | --- |
| Is a short tracker fit repeatable? | [Matched runs](Proof/Validation/Timing/Cricket/Training.json) and [video](Proof/Validation/Timing/Cricket/Training.mp4) |
| How do different bodies take damage? | [Area measurements and damage multipliers](Proof/Validation/Balance.csv) |
| Where do frames slow down? | [Gliding over Night Market](Proof/FramePacing.html#glide), [touchdown on three platforms](Proof/FramePacing.html#drop), [the Linux launcher fix](Proof/FramePacing.html#cache), [hosting a party](Proof/FramePacing.html#duo), [joining a teammate](Proof/FramePacing.html#travel), [loading the drop map](Proof/FramePacing.html#guest) and [reading a playtest log](Proof/FramePacing.html#my-log) |
| Can leaving a second copy open affect FPS? | [Two games on one Mac](Proof/FramePacing.html#clients) and [switching windows on Linux](Proof/FramePacing.html#focus) |
| Does a Linux player hitch on first launch? | [Compare launches](Proof/FramePacing.html#shipping) in the [packaged game](Docs/Performance.md#the-linux-download) at [Tea Terraces](Proof/Validation/Timing/GPU/TeaTerraces.png) |
| Can the older skins go down and get back up? | [Watch eight different bodies](Proof/DownAndRevive.mp4), [review all 61](Proof/Validation/Timing/GPU/Recovery.json) or [repeat the checks](Docs/SkinQA.md#checking-downed-motion-on-shipped-skins) |
| What costs the most GPU time? | [Metal captures](Proof/Validation/Timing/GPU/Metal.json) |
| Do two four-player parties share a match? | [Eight-client run](Proof/Validation/Online/Squads.json) and [squad map](Proof/Validation/Online/SquadsSharedMap.png) |
| What happens when a car hits a rock or loses its driver? | [Impact, driving and passenger tests](Proof/Validation/Online/Driving.json) |
| Can Mac, Windows and Linux players join one party? | [Each platform hosting a four-player squad, ambulance checks and two compatible game versions](Proof/Validation/Online/Relay082.json) on the public relay. The Windows tests ran under Wine. |
| Can Mac and Linux players host each other? | [Both hosts and mixed builds on the live relay](Proof/Validation/Online/Relay071.json) and [both hosts on LAN](Proof/Validation/Online/CrossPlay071.json) |
| Can a squad bring a teammate back? | [Revive and ambulance run](Proof/Validation/Online/Rescue.json) and [two squads in the final fight](Proof/Validation/Online/FinalDuel.json) |
| How does snow cover change across biomes? | [Raised snow in the same three views](Proof/Drifts.html), [landing at Tea Terraces](Proof/TeaTerraces.mp4), [earlier snowline](Proof/Validation/Island/060/Snowline.mp4), [coverage samples](Proof/Validation/Island/060/Snow.json) and [GPU timings](Proof/Validation/Island/060/TerrainGPU.json) |
| Does an update preserve progress? | [In-game patches and rollback](Proof/Validation/Online/Updates071.json), [locker migration](Proof/Validation/Archive.json) and download checks for [Mac](Proof/Validation/Online/Release.json), [Windows](Proof/Validation/Online/ReleaseWindows.json) and [Linux](Proof/Validation/Online/ReleaseLinux.json) |

## Build from source

This is a new Unreal Engine 5.9 C++ project. The map starts on the engine Entry level. The game constructs Lantern Shoals at runtime. The Mac build uses the engine installation under `/Users/Shared/Epic Games/UE_5.9` or the directory given by `UE_ROOT`. Xcode and its Metal toolchain are needed to build. Install Go 1.26.5 or newer to bundle the desktop update helper when packaging Shipping builds.

```sh
bash Tools/ue.sh editor
bash Tools/ue.sh play
```

The project retains `PromptsNight` as its internal module name.

To package and verify the standalone app, run the following from the project root. Python 3 and Pillow are used by the archive checks.

```sh
python3 -m venv .venv
.venv/bin/python -m pip install Pillow
bash Tools/ue.sh shipping
bash Tools/archive.sh Shipping
.venv/bin/python Tools/check_app.py --assets
```

The archive step checks the arm64 executable, the game data, the absence of local generation credentials and the code signature. It keeps any previous archive in `Saved/PreviousBuilds`. Close the game before replacing the app. A fresh checkout contains the game content and production tools. The app itself is a local build output.

The backend has a separate test suite. With Go 1.26.5 or newer, run `(cd Server && go test ./...)`. The normal suite uses temporary accounts, simulated payments and isolated storage. See [Online operations](Docs/Online.md) before enabling deployment tools.

| Directory | Purpose |
| --- | --- |
| [Server](Server) | Go service, web studio, Sabin workers, Cloudflare delivery and operator utilities |
| [Source/PromptsNight](Source/PromptsNight) | Runtime animation, hit testing, game rules, island, networking, sound and UI |
| [Content/Wardrobe](Content/Wardrobe) | Playable bundles, sample registry, exposure profiles and comparison controls |
| [Content/Forge](Content/Forge) | Mac client for a single local production request |
| [Tools/Forge](Tools/Forge) | Studio tools for reconstruction, binding, two-view motion capture, fitting and export |
| [Art/Rigs](Art/Rigs) and [Art/Live](Art/Live) | Editable glTF skin, animation and expression exports |
| [Proof/Validation](Proof/Validation) | Machine-readable checks from the game, Blender and the production pipeline |

The woodland source meshes came from the supplied Petalwake project. The import list is in [botany.sh](Tools/Art/botany.sh). The island layout, structures, effects, custom materials and gameplay are built here. [Font credits](Content/Credits/Type.txt) ship with the app.
