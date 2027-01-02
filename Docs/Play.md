# Play PromptKnight

[Back to the game](../README.md) · [Character studio](Studio.md) · [Hit zones](Combat.md)

**Play Solo** starts a 100-player round with 99 bots. You may see multiple rivals wearing the same skin. **Multiplayer** also starts with 100 fighters. Parties can have up to four people. Any combination of people and bots can fill the field, including 100 people. **Island practice** keeps the island to yourself.

Three [bosses](Encounters.md) guard unmarked locations in each solo or multiplayer match. After the first storm contraction, two satellite dishes light up on the map. Stay 10 m clear of the landing or ride the shockwave. Supervisors become vulnerable on impact.

Press **E** at a defeated boss to collect the signature weapon and medallion together. The gun replaces its matching model or needs a free slot. You keep one passive at a time. Ordinary medallions reveal your approximate location on the map every ten seconds. A satellite supervisor grants Stealth, which keeps your location private and shows the following storm destination in gold.

Watch nearby gliders. Bots favor entrances with fewer rivals, but several can still meet in the same house. [See the results from four paired rounds](../Proof/Validation/Island/Bots.json).

[Follow Coral Pearl across four biomes](../Proof/Outing.html) in an earlier Solo recording against 31 bots. The automated pilot opens a chest 30 seconds in, wins eight fights and keeps the skin. Use a chapter or a point on the map to jump into the full recording. Follow the shrinking circle and the next safe area as the ground changes underfoot. [Storm Seeker’s trial](../Proof/Match.html) ends in second place with four eliminations. Choose Highlights to skip the six minutes spent waiting in the circle and watch the skin enter the Blender after the last fight. Both replays use automated controls and temporary profiles. Your locker stays separate.

[Ride along with Spike Cap in Solo 100](../Proof/Spike.html). Jump between fights on the map, or follow the full 13m 57s match. This run used a test profile with automated controls and motion from the [parallel video trial](Production.md#spike-cap-on-fal-and-sabin). [The second round](../Proof/Encore.html) follows the same skin from the salt flats to a final duel in the orchard. The [54-second cut](../Proof/Play/Encore/Roving.mp4) keeps the camera in third person.

[Follow a bot through its first doorway](../Proof/Solo.html#8179/319/23/10). Choose **Street view** to track a different bot or return to the whole island with **Esc**. The yellow box marks its planned chest. In eight recorded pairs, 719 of 792 bots armed themselves within 15 seconds of landing, up from 438 before the timer fix. These are automated matches on the same eight seeds. [Read the results](../Proof/Validation/Island/SoloOpening.json).

[Frame times in Solo](../Proof/Validation/Island/Solo321.json) cover the first 20 seconds of fighting across six runs on an M2 Ultra. In 7,179 of 7,206 frames, Unreal stayed within 16.67 ms. The median was 10.41 ms, the 99th percentile was 14.45 ms and the slowest frame took 34.27 ms. These are offscreen development runs at 1600 × 900 with audio and VSync off. The measurements exclude startup, the drop and display presentation.

Bots in Solo and Multiplayer split up over the island’s 18 towns and forts. Steer toward the other gliders for a quick fight or peel away to a quieter house. [Follow a 32-player opening](../Proof/Flights.html).

### What to try in 0.7

[Browse the island field guide](../Proof/Excursion.html) with the arrow keys or swipe on a phone.

* **Climb the ridges.** [Find a cliff zipline](../Proof/Validation/Island/090/Lifts.html) or look for gold cables and lanterns on cliff ledges. Ride up, explore the shelf on foot and look for the next landing. Some shelves have a chest. You can use the same line in either direction.
* **Ride the express.** Watch for the cyan train on the map. Glide onto a roof or ride a zipline to a platform. The train pauses for 12 seconds at each of eight stations. The three cars behind the locomotive carry chests. You can walk, fight and loot while the train moves.
* **Chase the caravan.** Follow the red marker and look for guards wearing a crest. Fight them or pull them away. After the opening grace period, the chest unlocks when there are no standing guards within 40 m. In practice you can board the wagon without fighting the escort.
* **Race a supply drop.** Gold on the map marks a parachute descending for 23 seconds. The smoke also tells nearby squads where to look. Find cover before it touches down.
* **Go underground.** Each biome has a rock vault to explore. In the open, watch for explosive barrels and bridges you can shoot apart. At workshops, broken glass and open shutters can give away a recent visit.
* **Read the sky.** Light and weather vary by time and location. Look for cold mist between snowy ridges, green haze deep in Blossom Wood and low violet haze in Moonlit Marsh. Low sun breaks through the canopy in shafts. Listen for thunder, blowing snow and wind on exposed ground. A change in local weather can affect a bot’s sight and hearing. The damaging storm around the safe circle has its own warning.

[Hear the express leave the platform](../Proof/Excursion.html#express) and [compare the six engines](../Proof/Excursion.html#dune) with the play buttons in the field guide. Use headphones to follow [incoming rounds from the right and left](../Proof/Excursion.html#shot).

Read how [rivals choose their routes](Bots.md), [what each sound means](Sound.md) and [how to get a binary update](Updates.md).

### Pick a drop

When the island is ready, the map opens for eight seconds. In solo, click to choose your landing or right-click to return to the assigned location. In a squad, the first player listed chooses. Everyone in that squad sees the same destination. Your squad lands nearby with room to move, and you can steer during the glide. The landing point clears automatically, leaving your personal marker free.

Middle-click in the world to mark what you’re looking at. To ping a distant point, open the map with **M** or hold **T** to use the minimap. Scroll to zoom. When zoomed in, hold the left mouse button and drag to pan. Middle-click to ping without moving the map. **Esc** closes the map or releases the minimap cursor. Releasing **T** also returns to aiming. If you’re eliminated, you can still mark the map or middle-click while watching a surviving squadmate. Your pings keep your own colour and squad number. The terrain hides the bottom of a distant beam, so look above the skyline if your teammate marked a spot behind a hill.

Each squad member gets one [marker](../Proof/Validation/Online/SquadSignals.png). Within 50 metres, its colour and squad number move from the compass and minimap to a ring on the ground. Open the [full map](../Proof/Validation/Online/SquadsSharedMap.png) to see every marker at any distance. Only your squad sees these signals. Squadmates’ names stay above them even at arm’s length. Friends on opposing teams stay hidden.

Sound continues when you switch apps. Turn on **Mute when unfocused** in sound settings if you want the game to go quiet in the background.

### Video settings

[Explore the latest frame times](../Proof/FramePacing.html) or [read the test conditions](Performance.md). If two copies are open, the inactive solo lobby slows to 15 FPS after loading. The game restores your previous frame cap when you switch back.

**[Graphics preset](../Proof/Validation/Online/Display.png)** starts on **Quality**. Try **Balanced** to reduce shadow resolution, lighting and reflection costs. **Performance** also turns off screen-space reflections, ambient occlusion and depth of field. Render scale stays independent. On an M2 Ultra, Performance reduced median GPU time from 16.37 to 13.37 ms on one 1080p opening and from 18.37 to 13.69 ms on a second. A faster GPU pass can leave the CPU as the limit. [Per-pass measurements and conditions](../Proof/Validation/Timing/GPU/Metal.json) · [Frame comparison](../Proof/Validation/Timing/GPU/Comparison.csv)


In **Video settings → Atmosphere**, switch off **Volumetric fog** to keep low mist without the 3D lighting pass. Balanced and Performance already do this and remember your choice for Quality. **Sun shafts** controls glare around the sun. Turn off **Lantern light** to stop local lights from lanterns and fires, or **Airborne detail** to hide drifting petals, spores, snow crystals, chaff and wisps of steam and smoke. The storm boundary and gold wind ribbons stay visible.

**Scenery details** adds moving cloth and signs, warm windows at dusk, petals caught against walls, startled birds and visible breath in the cold. **Deep tracks** keeps your own tracks around longer in snow and sand. Other players see the ordinary trail duration.

Turn on **Speed trails** for streaks at the edges of the screen as you pick up speed. They disappear when you aim. **Biome color** blends local shades as you move from one region to the next, from warm wheat fields to blue snow shadows. Switch either effect off independently.

Under **Settings → Video settings**, choose [Fullscreen](../Proof/Island/Play/Display.png), [Borderless](../Proof/Island/Play/Borderless.png) or [Windowed](../Proof/Island/Play/Windowed.png). Borderless uses the desktop resolution. Try a lower render scale for smoother play without shrinking the window. The **3D target** shows the approximate number of pixels drawn for the scene. The menus stay at full resolution. Set a frame cap, toggle vertical sync or turn on [Show FPS](../Proof/Island/Play/Counter.png) for a small frame counter beside the minimap. Press **Apply**. When the [display confirmation](../Proof/Island/Play/Confirm.png) appears, choose **Keep** within 15 seconds or the previous settings will return.

[Five launches in an isolated profile](../Proof/Validation/Island/Display322.json) passed 44 checks, including saving each mode, reloading the frame counter preference, manual undo and automatic reversion after 15.03 seconds. The test intercepted the physical mode switch. It leaves the Mac’s display untouched, so the monitor transition itself still needs a desktop playtest.

For a 5120 × 1440 screen on an M2 Ultra, start at **90%**. Try **80%** to keep the 99th percentile under the 16.67 ms budget for 60 frames per second.

| Render scale | 3D target | Median | 95th percentile | 99th percentile | Frames within 16.67 ms |
|---:|---:|---:|---:|---:|---:|
| 100% | 5120 × 1440 | 14.95 ms | 17.29 ms | 19.76 ms | 91.55% |
| 90% | 4608 × 1296 | 13.64 ms | 15.20 ms | 16.93 ms | 98.96% |
| 80% | 4096 × 1152 | 12.46 ms | 13.98 ms | 15.95 ms | 99.21% |
| 70% | 3584 × 1008 | 11.27 ms | 13.08 ms | 15.30 ms | 99.29% |
| 60% | 3072 × 864 | 10.90 ms | 12.56 ms | 14.60 ms | 99.46% |

[All ten runs](../Proof/Validation/Island/Ultrawide322.json) use the same two Solo openings at each scale with Sol and 99 bots. Each row includes 2,402 measured frame intervals from the first 20 seconds of combat. The offscreen Unreal development build runs its simulation at a fixed 60 Hz. The table uses elapsed wall time and includes stalls. Audio and VSync were off. Startup, the drop and physical display presentation are excluded.

In [24 more runs with rain and 100 fighters](../Proof/Validation/Timing/GPU/Island070.json), the game spent most of its time on the CPU. Simplifying distant weapon mounts reduced their average CPU cost from 1.20 to 0.27 ms per frame. In six paired openings at 1080p the combined rate rose from 89.65 to 94.54 FPS. The 95th percentile stayed at 13.0 ms, with 7,159 of 7,206 frames inside 16.67 ms on the newer code. These are offscreen results on an M2 Ultra across three presets. They exclude startup and the drop.

A separate [pose check](../Proof/Validation/Timing/GPU/PoseSync.json) compares the intended pose of each distant body with the joint transforms handed to the renderer. The new timing keeps the visible body and its weapon on the same frame.

## In a match

| Input | Action |
| --- | --- |
| WASD | Steer during the drop, then move on foot |
| Mouse | Look around |
| Left mouse button | Honk while driving. Fire, swing Tidebreaker or use one selected supply on foot. Hold for an automatic weapon or repeated swings. |
| Right mouse button | Aim. The sniper has a tighter zoom. |
| Hold either Shift while scoped on foot | Steady a sniper after a quarter second standing still or crouched. Moving brings the sway back. |
| Left Shift / Left Option | Sprint or boost while driving / walk |
| Space | Jump, including during a slide. Keep holding while running at a ledge to pull yourself over it. Brake while driving. Jump off a zipline or jump on a launch pad to take off. |
| C or Left Control | Crouch. You can still aim and fire, including with Control and left click on Mac. Tap while running to slide. A steep descent sustains the slide until the slope flattens. Steer with A and D or hold back to brake. |
| E | Open a chest or shutter, take a zipline, pick up an item, or enter or leave a vehicle. You can board a moving car from beside it or on its roof. |
| B near a supply | Eat green or blue fruit on the bush, drink Nectar or apply a Shell shield even with a full bag. Pick purple berries first. |
| Hold right mouse with a supply equipped | Preview the arc and splash radius. Left-click to throw. Release right mouse to cancel aiming. |
| Hold E | Revive a downed teammate, bring back a teammate at an ambulance or upgrade an exact match or replace the selected gun when all five slots are full. |
| F | Equip or put away Tidebreaker |
| Z | Drop your current gun with its upgrades and loaded rounds, or one selected supply |
| X | Drop up to one magazine of spare rounds for your current weapon class |
| V | Take one quick swing, even with a gun equipped |
| 1–5 | Select the gun or supply in that slot. Left-click to use it. |
| Q or mouse wheel | Cycle equipped guns and supplies |
| R | Toggle Slop Radio while driving. Reload on foot or as a passenger. |
| G or H | Use the first health item in slot order, or the first shield item at full health |
| Middle mouse button | Place a squad marker in the world or on either map |
| Hold T | Move the pointer over the minimap. Scroll to zoom. |
| Hold Tab | Drag to reorder. Hover to use or drop items, inspect guns or share ammo. Release Tab to return to play. |
| M | Toggle the map. While spectating, you can also hold Tab to check the map briefly. |
| F1 / Esc | Open help / go back or open the match menu |

Look for a small ring of blue and gold sparkles on a lake. In about one match in four, one of the four lakes hides a **sunken chest**. Wade up and press **E**. A Rare weapon and supplies float to the surface.

Everyone lands with **Tidebreaker**. Every building has at least one chest at the start of a match. Look for gold light and listen for the [sustained choir](../Proof/Choir.mp4). [See the lock open up close](../Proof/Coffer.mp4) in a preview mixed with the two game cues. Press **E** to open one. Most chests roll Common or Uncommon guns. About one chest in twenty is gold and guarantees an Epic or Legendary gun. Each contains a gun and one of three supplies — ammunition, a tonic or armour. When several items land together, point the crosshair at the one you want. The small arrow marks the selected item. Press **E** to pick up a weapon, Shell shield or bottle of Nectar. Only ammunition is collected automatically. Press **E** to take more ammo. In Blossom Wood and Goldwind Downs, [lone jade chests](Combat.md#room-chest-odds) favour pistols and SMGs. Even the Saltpop pistol comes from a chest. Mako fires fast at short range. Sunstreak is an automatic rifle. [Conch](../Proof/Damage.html#standard/shotgun/common/conch/15) fires twelve pellets per shell. Nightglass hits hard at long range. Each pellet travels independently and drops under gravity. Lead moving targets and aim a little high at long range.

[Watch six shots in slow motion](../Proof/Combat/Flight076.mp4). Follow the bright streak to see where a round went. Dust kicks up from the ground, walls shed chips and a strike on a vehicle throws blue-white sparks. The brief mark left on a wall or the ground helps you correct your aim.

Armour adds 50 shield. Outside the circle the air turns violet and rain starts falling. Roofs shelter you from the rain, but the storm still damages health directly. It bypasses shields and ignores the character-size adjustment. Check **M** for the next safe area.

After elimination, use **Space** to spectate. Switch players with **A** and **D**, the arrow keys or the mouse wheel. Leaving a match early counts as a loss for a committed trial. A normal trial goes to the Blender. An [imperfect trial](Studio.md#what-happens-after-a-trial) is deleted. Backing out of the pre-match room leaves either trial available. Once you win a skin, you keep it.

## Field supplies

Five numbered slots are shared between guns and supplies. Each slot holds one weapon, two Nectar bottles, two health fruit, two shield fruit, two Shell shields or three Bounceberries. Different varieties stack only if they restore the same meter. Each restorative type can fill two slots. A matching pickup tops up a half-full stack even when all five slots are occupied. Bounceberries have one slot of three. Ammo and Tidebreaker use no slots. New stacks start at the highest free number. Move either a stack or a gun to set your preferred order. Each effect consolidates separately as you use or drop items. Use or drop the last item in a stack to free a slot.

Press **E** to pack ripe fruit, Nectar or Shell shields, even at full health or shield. Press **B** to eat green or blue fruit straight from the bush, drink Nectar or apply a Shell shield without a free slot. Green fruit restores up to 25 health, blue fruit restores up to 25 shield and a Shell shield restores up to 50 shield. Starting Nectar from the ground still takes 2.05 seconds. Moving out of reach interrupts the drink and leaves the bottle. Hold **Tab** to use it later or drop it for another player. **E** on dropped fruit puts it in your bag. Each plant grows another fruit after 75 seconds. Break a glazed nectar jar to restore up to 35 health to standing players within 4.75 metres. Anyone nearby can benefit, including opponents.

**Throw a supply.** Equip any consumable, hold right mouse and left-click to throw along the dotted arc. Release right mouse without clicking to cancel. Fruit restores up to 15 health or shield on impact. Nectar restores up to 25 health and a Shell up to 25 shield. Anyone standing within 4.75 m and in sight of the splash can benefit, even an opponent. You can throw to a teammate with your own meters full.

**Drive through a ripe bush.** A car bursts a green or blue berry on contact. Everyone within 4.75 m who has line of sight can recover up to 15 health or shield, including the driver, passengers and nearby opponents. The berry regrows after 75 seconds. Driving through a purple bush leaves its berries in place.

Each purple bush grows **three Bounceberries**. Press **E** to fill your stack. Spare berries stay on the bush. Pick them before throwing. **B** still works on a loose berry dropped on the ground. Select the stack with its number, **Q** or the wheel. Left-click to throw one where you aim. For distance, run, jump, aim down and click **without holding right mouse**. Keep moving and click again on the descent to chain boosts before touching down. With no movement, a throw at your feet launches you straight up. Within 6.5 m, the pulse pushes you, allies and opponents away from the impact. Solid cover blocks the pulse. The pulse does no damage. Sparkles mean your next landing is protected, even over a cliff. Later falls hurt as usual. **G** and **H** leave this stack alone.

**Ride the wind in Goldwind Downs.** Watch for pale seeds skimming the grass between gusts. Follow the higher gold streaks to catch a gust. A tailwind adds up to 68% to a Bounceberry’s forward launch. A full headwind can take all the forward kick out of it. You still get the height, steering and safe landing. Cross the wind for a regular jump. Each throw catches the gust where you are, so look again before chaining.

After 12 seconds without damage, your shield gains one point per second up to 25. Shield fruit and Shell shields can take you to 100.

Press **G** or **H** to use the first health item in slots 1–5. At full health this looks for shield fruit or a Shell shield instead. Move fruit ahead of Nectar for an instant heal. To restore shield while wounded, select its slot and left-click. The portraits show the fruit in the stack. **Eat** and **Drop** each take one fruit, starting with the first portrait in the summary. Every variety in that stack restores the same amount to the same meter.

Hold **Tab** and use **Up / Down** to browse. **Enter** draws the highlighted gun or uses the highlighted stack. **Left / Right** moves the selection one slot, swapping with any occupant. While holding **Tab**, **6** drinks Nectar and **7–9** use restorative fruit in collection order.

Press **1–5** to equip a gun or supply, including while holding **Tab**. The last occupied slot you choose stays equipped when you release **Tab**. Press another number, tap **Q** or scroll during a draw to switch immediately. Only the final weapon needs to finish its draw before you can fire. Selecting a supply spends nothing. Release **Tab** and left-click to use one. Each gun shows its loaded rounds at the top right and its ammo type at the bottom right, even when empty. Match that symbol to the reserves under **Tab**. The HUD and **Tab** use the same rarity color. It fills the bottom edge of a holstered gun and outlines the whole slot when equipped. A white outline marks an equipped supply. Supply slots show the next fruit in each stack, a green cross for Nectar or a blue shield for Shells. **Q** cycles guns and supplies and **F** selects Tidebreaker.

Drag any gun or stack onto a numbered row to move it or swap places. Release outside the rack, right-click or press **Escape** to cancel. Different models of the same class can occupy separate slots. The ammo panel shows all five reserves and lets you drop rounds for teammates. Hover a row or select it with the arrow keys to see actions and a summary on the right. Click the row, select **Details** or press **I** to toggle a full comparison on the left. Each time you open the inventory the left side starts clear. Hover an ammo class to share rounds. Click **Drop gun** to share a weapon. Dropping a holstered gun leaves your current weapon in hand. Tidebreaker stays with you. **Drink** restores up to 55 HP after 2.05 seconds. Restorative fruit gives up to 25 HP or shield instantly. The summary shows what one use would restore now. **Details** shows consecutive uses in order, capped at 100. For example, two Shell shields take 30 shield to 80, then to 100. **Drop** puts one fruit, bottle or shell on the ground. You can pick your dropped bottle back up with **E** if you have space.

Give a teammate spare rounds with **X**. A drop contains at most one magazine from your reserves. Your loaded rounds stay in the gun. Walk over a parcel to reload your reserves for any gun of the same class. Extra rounds stay on the ground. You can retrieve your own drop with **E** or walk away and come back. **Z** drops a single supply when you have one in hand. With a gun in hand, **Z** drops the gun with its loaded magazine and upgrades. The shared reserve goes with the last gun of that class. You switch to the next gun you own or to Tidebreaker when your rack is empty.

## Rescue and results

In a party, look at the upper left for your squad’s health, shields and status. When you go down, your skin collapses, puts its weapon away and stays low while you move. You have a separate **100 HP** pool that loses one point every two seconds. A standing teammate within **2.25 m** and in clear sight can hold **E** to get you back up with **35 HP**.

One rescuer needs **5 seconds**. Two who start together need **2.5 seconds**. A third teammate can also help. Releasing the key, losing sight of the patient or taking enemy damage stops that rescuer’s contribution. Progress holds as long as one teammate keeps working. Enemies can finish a downed player. When the last member goes down, the entire team is out.

An eliminated teammate drops a recovery token. Only a surviving teammate can collect it. Approach the token after it lands to recover it for your whole squad. Find an ambulance on the map and hold **E** beside it for **10 seconds**. Stay there until the bar fills. A column of light reveals the rescue to other players and can attract nearby bots. Breaking off cancels the attempt. Your teammate glides down from above the ambulance with **100 HP**, a hammer and no shield. The doors can be blocked. That ambulance needs **60 seconds** to recharge.

Listen for *Last Ferry* when two opponents remain. With one left, the music switches to one of two versions of *The Last Lantern* made with Suno. Downed opponents still count. An ambulance rescue can bring the earlier music back.

Once fully eliminated, press **Esc** while watching your squad to leave early. Confirming gives up revival and your share of any later team win. If you host the match, you can leave the fight and see your round summary. Keep the application running for your teammates. The server closes the match once everyone leaves.

Your first victory in a trial shows **Yours to keep**. After that, the match report shows your wins and losses in that skin, including the round you just played. At two wins and one loss, for example, the card reads **2W / 1L · 2.00 W/L**. If you have never lost with that skin, it reads **Undefeated**.

At the end of a squad match, the whole squad lines up with the MVP up front. Damage earns one point per HP, each elimination earns 100 points and each revive or ambulance return earns 150 points. Ties go to more rescues, then higher damage, then alphabetical order by username.

Press **Tab** for the full breakdown. The first row is yours. The squad total combines damage dealt and taken, eliminations, knockdowns, accuracy, revives, ambulance returns and chests opened. Accuracy uses the total shots and hits across the squad.

## Getting around

**Slop Radio** plays six tracks with breaks from DJ Dipstick. The mix includes *Siren Stabs* and *Bless the Foil x Quantum Hologram 6000 (Mashup)*, which contains explicit lyrics. The driver controls the radio with **R**. Everyone in the car hears the same part of the show. People nearby can hear it too, but the sound fades out within ten metres of the car. It stops when the driver gets out.

**Launch pads** have a bright ring and floating arrows. Stand on the pad and jump with **Space** to launch.

Look around freely on a zipline. Press **Space** or **E** to jump off with momentum, or ride to the end for a short forward hop. Cyan and gold sparkles mean your next landing is safe from any height. They disappear when you touch down. On foot, landings from up to **8 m** are safe. A flat landing from 12 m costs 25 HP and one from 18 m costs 50 HP, even with full shields. Landing on a slope reduces the impact, especially when you move downhill. Glider landings and the launch pad’s own lift are safe.

**Watch the cross above the service bay.** Drive into the marked lane and stop over the floor marking with a driver in the car. The workshop repairs the hull automatically. Follow the HUD until it says **Hull restored**. The rear shutter opens with **E**. Use the painted number on the side when giving directions to a teammate.

| Seats | Standard car | Alternate car | Where the alternate works best |
| --- | --- | --- | --- |
| 1 | Dune Buggy | Dust Devil | Quick acceleration and steering on rough ground |
| 2 | Tide Runner | Sunset GT | Fast highway runs. Dirt costs speed and grip |
| 4 | Reef Rover | Ridge Hauler | Pulling a full squad across uneven ground. Allow more room to turn |


* On foot, run at 3.85 m/s. Hold **Shift** for up to 6.82 seconds at 6.95 m/s. The stamina bar appears above your shields. Take a breather on the ground to refill it. If you empty it, wait for the halfway mark before sprinting again.
* Tap **C** or **Left Control** on a run to slide. [Try a recorded descent](../Proof/Hills.html#slide). Tap crouch in midair after jumping to slide on landing. A sprint jump adds a small burst of speed. From a jog, aim downhill for a boost that grows with the slope. A downhill slide carries you as long as you keep descending at about 11° or steeper. Heading across a hill slows you down. Keep holding to stay crouched at the end. On steep ground the camera tips down during a slide and can start earlier if you sprint with the hammer out. If you stand up on the same steep slope, the camera eases back toward level as the ground flattens. It lifts around trees and closes in across rock ledges. [Watch the camera over a crest and through the landing](../Proof/Hills/Snowcap/ShoulderCam.mp4). Adjust your vertical look, aim or fire to take over. Switch off **Settings → Follow steep slopes** to keep full pitch control. [Watch the camera at three obstacles](../Proof/Hills/Snowcap/Outcrops.mp4). [Compare the two runs](../Proof/Chutes.html) or [see the camera on Sumi](../Proof/Chutes.html#sumi).
* Run toward the wall and hold **Space**. The pull starts when your character finds a reachable edge with enough space to land. A wall extending above a balcony can block the grab. Try the open side or knock out a railing.
* Press **E** to take a free seat in a [Dune Buggy](../Proof/Motors/Buggy.png) (one), [Tide Runner](../Proof/Motors/Runner.png) (two) or [Reef Rover](../Proof/Motors/Rover.png) (four). [Look inside a full Rover](../Proof/Motors/Cabin.png) or [compare the lighting before and after boarding](../Proof/Boarding.html#0/2). The first person drives. If the driver gets out, passengers keep their seats. Board from outside to take the open driver’s seat. Use **W** and **S** for forward and reverse, **A** and **D** to steer, **Space** to brake and **E** to get out. Passengers can aim, fire, change guns and reload. Check the vehicle's health beside the speedometer. After you stop on open ground, you can get right back in with **E**. Look for paired tire marks on soft ground. They fade after a few seconds. [Ride along from the chalet](../Proof/Hills.html#chalet) or [see how the driving camera handles low branches](../Proof/Canopy.mp4).
* In [tight stairways and doorways](../Proof/Lookouts/Stairways.mp4), the view tucks around the hammer and under low ceilings. Watch for the balcony chest behind Paw Bell or the short headroom above Pixel Jet at 15 seconds.
* [Amber pulses around the reticle](../Proof/Motors/Bearing.png) point to gunfire between roughly 26 and 600 metres away. Farther shots sound more muffled and show a smaller, fainter arrow and arc. A burst from one direction produces one marker. Up to four directions can show at once.
* If the magazine runs dry, press **R** to reload. [Out of ammo](../Proof/Combat/Ammo.png) means the magazine and reserve are both empty. Switch weapons or press **F** to draw Tidebreaker.
* Watch for a cyan flash on a shield hit and flying glass on a shield break. Red droplets mean a loss of health. When a bullet breaks through, the blue damage number shows what the shield absorbed and the second number shows health lost. An eliminated player drops each gun with its loaded magazine. Spare ammunition lands in separate piles by weapon class. Walk over a pile to pick up the rounds that fit your weapons. Press **E** to start a new stack of Nectar in a free slot.
* Hold **E** over a second copy of the same [weapon model](../Proof/Arsenal.png) to gain [one tier above the better copy](Combat.md), even with a full ammo reserve. Each upgrade adds 8% of base damage and a new part. The pickup card explains what changed. Hold aim to use a new sight or check the distance with a sniper’s rangefinder. [Count the lit bars](../Proof/Combat/Ammo.png) below its icon or check the name above the ammo count. Legendary guns accept extra rounds when you have room. [Compare all five tiers on Sumi](../Proof/Balance.html#sumi/rifle/legendary).
* Footsteps change with the surface. Listen for a transition from turf to timber or tile to hear someone coming indoors.

In [1,365 identical walks to upstairs chests](../Proof/Validation/Island/Indoor316.json), each character reached and opened every chest. In 0.3.15 the camera hid the character or lost all body samples on 248 walks. In 0.3.16 neither occurred. Of 684,567 frames, 72 still showed less than 10% of the sampled surface. This test measures framing at 30 fps in a 16∶9 view. Furniture can still block the view.

[Watch Kiko cross a shield and wooden rail](../Proof/Motors/Kiko.mp4). Run at a ledge and hold **Space** to pull yourself up. A broad skin like [Buoy Bolt](../Proof/Grip.html#bolt) reaches around its torso and plants its gloves further apart. The adjustment only moves the visible skin and gear. It leaves the timing, jump height and ledge requirements alone. [Watch the five comparisons](../Proof/Grip/Grip.mp4).

[Compare two landings at quarter speed](../Proof/Motors/Shoulder.mp4). The camera eases back after clearing the wall. Across [1,673 approaches](../Proof/Validation/Island/Rails318.json) in 0.3.18 it never asked to hide the player. These checks cover the player’s position inside the camera frame. Scenery can still block your view.

[Compare the six crews](../Proof/Cabin.html#twins/both/162) in the Tide Runner and Reef Rover. Use **1–6** to switch groups and **←** or **→** to move a frame. The two pictures share a camera and steering input. Both cars are stationary. Watch how the inside wings fold, how Sumi gathers her tentacles, and where the dogs place their rear paws.

[The cabin test](../Proof/Validation/Island/Cabin321.json) puts all 34 playable trials and five Meshy comparison rigs in each pair of seats, including two copies of the same skin. Of 10,647 seating combinations, 3,483 showed intersections on the earlier 52-frame test. The revised cabins passed the same test and a longer six-turn test with the riders at independent points in their animations. Thirty skins steer with their hands, paws, pincers or tentacles. The other nine use [two articulated arms](../Proof/Validation/Island/Clamps321.json) that follow the wheel. Their clamps and elbows also cleared the other riders.

In the expanded [driver check](../Proof/Validation/Island/DriverFit073.json), the seat moves on a runner to accommodate short arms and long muzzles. The seat also adjusts the backrest, cushion and upper body angle. Across 50 rigs and 20,450 steering frames at 30 Hz, contact with the critical region fell from 848 vertex samples to zero. Some fur and cuffs still touch the rim. The largest compression of the cushion was 1.96 cm. The driver check also covers single seats at 60 Hz.

The [passenger check](../Proof/Validation/Island/Seatmates073.json) found a mantis reaching across the next seat with its front legs. Folding the nearest pair forward and adjusting how far back the tall masks sit cleared all 51 affected combinations. The longer run checks all 17,500 ordered placements, including duplicate outfits, across 409 frames of the same six turns. No unarmed rider meshes crossed. This check measures the deformed skins separately from hardware and weapons.

Giving each seat [its own animation clock](../Proof/Validation/Island/Passengers073.json) exposed two more ways for riders to touch. Moving the back row six centimetres farther aft cleared those contacts. Passengers can turn independently with a gun equipped. Across 330,000 seat, outfit and weapon combinations the animated bodies stayed separate. The weapon check covers the shooter’s own face. It does not measure the barrel against adjacent riders.

[Check the weapon mounts](../Proof/Mounts.html#dash_rifle_rear). The cuff moves with each character’s skin. Try [Spike Cap’s hammer](../Proof/Mounts.html#spike_hammer_rear) or [the beetle’s rifle](../Proof/Mounts.html#scarab_rifle_rear).

[Step through a climb](../Proof/Climb.html#sumi) or [watch all nine clips](../Proof/Sections/Grip.mp4). The side-by-side viewer starts at the marked grip or landing. Use **←** and **→** to move a frame, **C** to return to contact, and **Space** to play. The two sides use the same skin, camera and clock. Try [Curl Crusher’s hands](../Proof/Climb.html#atlas) and [Dash’s first step](../Proof/Climb.html#dash).

[Compare the old and new poses](../Proof/Sections.html#sumi/0/0/15/area). Select a skin and look at the same part of the arm or leg as it moves. The colored rings track how much of the original cross-section remains in projection. A small reading can point to pinching as the limb twists. A folded ring can overlap itself and give a small reading too. Check the silhouette in the [recorded course](../Proof/Travel.html#sumi/dash/119).

## Exploring Lantern Shoals

Follow the meltwater from the snowline through the rapids, or look for lilies under the mushrooms in Moonlit Marsh. These are shallow crossings. You can walk or drive straight through them. Turn off **Scenery details** to switch to still water with the same banks and crossings.

Listen for the surf and gulls by the coast, an occasional high call on the ridges, and insects and rustling grass on the downs. **Music** controls the new instrumental layer. Its phrases follow the region and your pace. Nearby rival footsteps and gunfire bring in a low pulse, and the melody recedes in a fight. A playing car radio takes over, even when you can hear it from outside. The final showdown keeps its own cues.

[Follow the snowline](../Proof/Validation/Island/060/Snowline.mp4) from scattered drifts to continuous cover. Compare [the edge of the snow](../Proof/Validation/Island/060/Edge.jpg) with [the pines](../Proof/Validation/Island/060/Pine.jpg). In the warmer regions, look for [Maple Quarry](../Proof/Validation/Island/060/Quarry.jpg), [the trees on its rim](../Proof/Validation/Island/060/Crown.jpg) and [Wrung Arch](../Proof/Validation/Island/060/Arch.jpg). [The sandstone close-up](../Proof/Validation/Island/060/Sandstone.jpg) shows the mineral bands around the arch.

[Look under the Citadel clock](../Proof/Details.html#hour_gear), [inside the Drowned Coil](../Proof/Details.html#coil_jaws) and [through the Playhouse mask](../Proof/Details.html#mask_face).

[Climb Barley Abbey](../Proof/Details.html#barley_waist) for a close look at the bell, or follow its rope down to the ground floor. Look up from the balcony at [Emberhall](../Proof/Details.html#fire_skirt) to see its corner lanterns. On the coast, the faceted beacon above [Opalguard](../Proof/Details.html#opal_approach) catches the light over the bridge.

[Visit the orchid baths](../Proof/Details.html#spa_crown), [air mail hangar](../Proof/Details.html#flight_parcel) and [Nocturne hall](../Proof/Details.html#moonhall_gallery). Use **2** and **3** to zoom in on the metalwork, then drag the divider. Each panel still breaks away with its attached ornaments.

At [Grand Sunspire](Sunspire.md) in Goldwind, look for the stacked HOTEL sign. Pass the taxi shelter or the winged sun sculpture to reach the two stairwells. Search 60 rooms on 11 floors, cut across a gallery or climb to the pool for a view over the ridge.

[Explore 16 landmarks up close](../Proof/Landmarks.html#rain_brow). Drag to compare the two builds. Start with [the feathers at Rainspire](../Proof/Landmarks.html#rain_rays), [the Petal Warden](../Proof/Landmarks.html#petal_face) or [the telescope](../Proof/Landmarks.html#optic_scale).

Choose **Island practice** in the solo lobby to explore with your selected skin. You start on foot with a melee tool. The island has real chests, breakable buildings and buggies. Practice has no rivals, wins or losses. Leaving keeps your trial intact.

In practice, press **M** to open the map. Press **1–8** or click a fort to travel there. You can also click the map and choose **Travel to mark**. Under **Vehicles** on the [practice map](../Proof/Island/Play/Practice.png), choose **Buggy** for one seat, **Runner** for two or **Rover** for four. Each button takes you next to a parked vehicle of that type. Press **E** to get in, then press **E** again to step out before using fast travel. Choose **Storm** to try the rain without taking damage. Open the map and select it again to clear the sky. Use **Esc** to leave practice.

For faster travel, follow the **paved roads**. Eight sections connect the coastal towns and six lead into Lantern Plaza. On level ground, top speed is about **112 km/h** on asphalt, **89 km/h** on the smaller dirt roads and **81 km/h** across open terrain. The tires grip better and stop sooner on pavement. Carry speed over a crest to [jump](../Proof/Motors/Crest.mp4). Brake before the lip or after landing. Turning the nose midair has little effect on the flight path.

[Drive test results](../Proof/Motors/Crests.json) cover 64 island routes in each vehicle at 24, 30, 60 and 120 FPS. The driver stays on a straight line even when a tree or building blocks the route. The stops at solid obstacles agree across frame rates. To replay all 768 drives after building the editor target, run `python3 Tools/Art/check_crests.py hills1 --report Saved/hills1.json`.

**Roof jump** puts a buggy in front of a tea mill ramp. Press **M**, then **J** or choose **Roof jump**. Press **E** to board and hold **W + Shift** through the crest. Swing back for the prizes after you land. To try again, step out with **E** and use **M**, **J**. The course uses intact roofs on this island, starting with those that have a sealed chest. Previous damage and loot stay where you left them.

[**Wall run**](../Proof/Motors/WallRun.mp4) lets you try a full Rover on your own. Press **M**, then **B** or choose **Wall run**. Three animated passengers have taken their seats. Press **E** and hold **W** straight ahead. The impact readout shows the speed into the wall, damage and whether the panel held. Brake with **Space**. Use the mouse to look around.

Step out with **E** and choose **Wall run** again. If the wall is still standing, you get another run at it with its remaining health. Otherwise you go to the next intact wall. The first of four runs starts at Beacon Hill. All four use the same structures and impact rules as a match. You can restart practice to restore the island. [See the speeds and damage on each run](../Proof/Validation/Island/WallRun323.json). [Compare the broken boards at Beacon Hill](../Proof/Motors/Timber.jpg) or [check the six practice sessions](../Proof/Validation/Island/Practice323.json).

[Frame times for the four wall runs](../Proof/Validation/Island/WallTime323.json) include the approach, impact and first 1.5 seconds after the wall breaks. At 5120 × 1440 on an M2 Ultra, 832 of 840 frames fit the 16.67 ms budget at native resolution. At 90% scale, 837 did. Both tests used the offscreen Unreal development build with sound and VSync off. They exclude map travel and display presentation.

**Snowcap Pass** has two [practice shortcuts](../Proof/Hills/Snowcap/Map.png). Press **M**, then **9** for **Drive up**. Get into the buggy with **E**, hold **W** and brake with **Space** as you reach the crest. Step out with **E**. Press **M**, then **0** for **Slide down**. Hold **W** for a few strides, then tap **C** once. [Watch the route with the controls on screen](../Proof/Pass.html).

Hold **W** and **Shift** for up to **3.2 seconds** of boost. It raises the speed limit by 32%, up to about **148 km/h** on pavement. The gauge starts recovering after 0.8 seconds and takes 6.4 seconds to refill from empty. The charge stays with the car when you get out.

**Jump a tea mill.** Line up with the wide sloping roof that reaches the ground. Leave about nine metres to accelerate, hold **W** and **Shift** and drive straight up. Aim for **40 km/h** by the foot of the ramp. Watch the terrain label beside the speedometer.

- **JUMP** means you have the run-up. Stay on line and hit the upper rail or canopy on the rise. You'll punch through at 60 km/h or more. You can still brake or steer away before contact.
- **SHORT** means the rail will stop you. Hold **S** to back down and make a fresh run. Holding the throttle against the rail won't wear it down.

The loft floor stays up. A sealed chest on it spills both items onto the deck. Swing back or have a teammate collect them. Someone who beats you to the lid keeps what they took. Ramming an ordinary unlocked chest directly also breaks it open.

A fast head-on hit sends an opponent farther and deals more damage than a glancing hit. Your car loses some speed and keeps moving, including in reverse. While bursting through the loft, hitting a player still deals damage but keeps your launch speed.

A car has **460 HP**. Gunfire, hammer blows and hard crashes can destroy it. Glance off a rock and the car can spin or roll. The harder you hit a solid object head-on, the more speed and health you lose. Everyone still aboard gets thrown clear when the vehicle breaks apart.

Vehicles shift down on steep climbs. Keep **W** held to let it pull uphill. On a bank, **E** checks for safe footing beside the doors and around the bumpers. The driver steps out upright. [A fast, square impact](../Proof/Motors/Wall.mp4) can punch through a timber wall. A glancing blow does less damage. Masonry takes more than one hit. [Watch Kiko drive the same three lines before and after the change](../Proof/Hills/Snowcap/Shoulders.mp4).

A bumper hit pushes an opponent in the direction the car travels, including in reverse. At walking speed it gives a harmless shove. A direct hit in a four-seat Rover at 54 km/h deals about 61 damage and leaves you moving at 46 km/h. At 110 km/h that rises to about 166 damage. Clip someone with the corner and they take less damage. A teammate takes none.

For a fresh **160 HP timber wall**, line up straight and aim for these speeds on the dashboard. The car’s capacity determines impact damage even if you drive alone. Hitting at an angle reduces the speed into the wall. At 70 km/h a Rover does 184 damage head-on but only 89 coming in at 45°.

| Vehicle | Seats | Speed to aim for | Damage at 81 km/h |
| --- | ---: | ---: | ---: |
| Dune Buggy | 1 | 73 km/h | 205 |
| Tide Runner | 2 | 70 km/h | 226 |
| Reef Rover | 4 | 66 km/h | 250 |

You can rotate the view as you drive. The camera [moves under low beams](../Proof/Motors/Lintel.jpg) when you break through a wall. When you look forward in a full Rover, it looks down the aisle so the front seats are easier to see. The [camera test](../Proof/Validation/Island/Eaves322.json) checks head and torso positions against the actual remaining building trim. Fellow riders and flying splinters can still cross your view.

[Explore the current island](../Proof/Lookouts.html) to plan a drop. A straight crossing takes roughly 13–15 minutes at a run. Looting and skirmishes take time, so check the closing tide before heading across the island.

[Walk the 14 biome boundaries](../Proof/Walks.html) to get a sense of the terrain. Choose **Equal mix** and move one frame at a time to watch the two ground surfaces blend. The map follows your character. Unmute to hear the footsteps change. [Open the room guide](../Proof/Rooms.html) for routes to individual chest locations.

For a first climb, go through the red gates at Pearl Keep. Turn past the painted screen, take the wooden stairs and follow the upper gallery. Each room has a fixed place for a chest. Every building starts with at least one chest. The server rolls a coin for each spot. If a building comes up empty, it chooses one of its rooms at random. Outdoor spots can be empty. Listen for the sustained choir near an unopened chest, even through a wall. Press **E** at an unopened chest.

[See the destruction tests](../Proof/Island.html#workshop) for examples with a knight, octopus, corgi and other builds.

To make a shortcut, walk up to a wall, aim at a panel and press **V**. A typical timber wall takes two swings. A window, frame, lantern and painting attached to that panel come down with it. Damage from gunfire counts toward the same total. Removing the last support can drop a floor and anything resting on it. Terrain and permanent paving stay in place.

## Play with friends

### Online

1. Create a [PromptKnight account](https://promptknight.fun/signup) with a unique username, email and a password of at least six characters. You can start immediately. From **Multiplayer**, select **Sign in or create account**. Approve the code that matches your game in the browser. Use a separate account on each machine.
2. Open **Multiplayer → Friends** to add by username, search or invite. In your party, choose **•••** beside a name or right-click a teammate on the lobby platform to add them or accept their request. Any party member can invite a friend. Choose **Join party** on an invitation or **Later** to leave it in Friends until it expires.
3. Choose **Squads**. Select **Join** to play alongside a friend, **New squad** to start your own team, or **Watch** on a squad to observe it without using a player slot. Squads hold up to four. The first person on each card chooses the drop. The party host and moderators can use **Auto group**, **Shuffle** or **Balance skill**. **Lock squads** lets only the host and moderators place players. Choose **Open squads** to let everyone pick again. Changing squads clears ready checks. A new party starts in auto mode, so five friends get a trio and a duo.
4. Pick a skin. Drag your character to turn it for your squad. Players and observers can signal **Ready up**. When everyone is ready, the party host selects **Find match**. If anyone has yet to ready up, the host sees a warning and can choose **Start anyway** once their games and skins are in sync. This starts the usual search. Anyone in the party can cancel it. A party enters one match together. There are 100 player seats and eight additional observer seats. Bots fill remaining player seats. When player seats are full, new arrivals join as observers.
5. [Pick a drop](#pick-a-drop). Friends in other squads are opponents. Pings, revivals, friendly-fire protection and results stay within your squad. Only a winning squad keeps its trial skins. Check [your stats](https://promptknight.fun/stats) for recorded results.
6. After elimination, you can watch your teammates until your squad is wiped. Before queuing, the party host or a moderator can choose **Squads → Allow screening** to include opposing friends from your party for the next match only. Changing screening clears ready checks. You can’t ping while watching a party opponent. After a wipe, **Watch** starts with surviving party members. **A** and **D** switch views. Observers follow the same viewing rules from the start. They can leave with **Esc**.
7. If you return while friends are still playing, stay in the lobby to wait or choose **Split off & regroup** to make a new party. Friends who choose it before you queue can join you. **Leave** lets you go solo. The player hosting the Unreal simulation must stay connected until the match closes. An observing party host can start the match while a playing member runs it.

**Taking over.** If a player on your squad leaves while alive, press **E** during the six-second offer to play their character. Ignore it to keep watching. For an immediate handoff, enable **Auto sub** under **Squads** before the match. It lasts one match and clears if you change squads. The fighter stays vulnerable while you decide. You keep their gear, health and position. The result and trial still belong to the original player. Watching another squad never lets you take over for them.

**Party roles.** The colored frame around each portrait shows the squad number. A pupil marks a player and an eye marks an observer. A gold crown marks the host and a blue shield marks a moderator. If either is watching, the eye appears on their portrait. The pin marks the player who picks the squad’s drop. The host can choose **••• → Make moderator** or **Remove moderator**. Use **Move to squad** to place a player or send them to observers. **Kick from party** asks for confirmation. Moderators can move or kick ordinary members. Only the host can do that to a moderator. The host role passes to the longest-standing remaining member when the host leaves. Moderator status ends when you leave, including when you split off.

On Mac, PromptKnight saves a game session token in Keychain after you approve your browser code. Starting with 0.7.5 the game restores it only if macOS can return it silently. If you arrive as a guest, choose **Multiplayer → Sign in or create account** to reconnect. If the keychain stays locked you can still play, then sign in again next time.

Linux 0.8.3 can remember sign-in in the desktop keyring. If Secret Service is unavailable, the kernel session keyring can keep your session until you log out of Linux. If neither service works, you’ll need to sign in next launch. **Sign out** clears the local link.

The guest locker and each account have separate saves. Use **Multiplayer → My skins** to check generation progress. Sign out after leaving the party and finishing any pending saves. Internet play is for casual matches. The relay authenticates the participants and passes messages between them. A host still runs the simulation and reports results.

Closing the application from the lobby also leaves your current party. Sign back in and have your friends invite you to rejoin.

### Local network

1. Use the same build on each Mac on a trusted local network. Open **Multiplayer → Local network**. One player chooses **Host a Match** and shares the IPv4 address on the crew screen.
2. The other players enter that address under **Join a Crew** and choose **Join**. The host uses Unreal's listen server on UDP port 7777. Allow local network access if macOS asks.
3. Choose a skin. Let custom skins finish transferring. Each guest presses **Ready Up** and the host presses **Start Match**.
4. The host and guests share 100 seats. Bots fill the rest of the field. Return to the room to play another round or draw from the Blender.

The host runs combat and resolves placements. A player's custom model, portrait and animation bundle travel to the other players in the room for rendering and hit detection. Only a machine creating a new skin needs the studio connection. Room play uses direct connections, with local profiles and no public account or matchmaking service. The host must stay connected.

The crew counter shows how many people have joined out of eight. The line below **Start match** shows the number of bots and the total field. If someone leaves before the drop, the crew can restart the countdown. In a [three-person test](../Proof/Validation/Island/Crew.json), two people returned to the room after the third left during boarding. The next launch filled the field with 30 bots. The departing player kept their unused trial.

[Watch the crew drive through Beacon Hill](../Proof/Convoy.html#1/all/201). Use **0** to see all four viewpoints, **1** to **4** to pick a rider, and the arrow keys to advance one frame. The Rover hits at 81 km/h and deals 250 damage to the outer timber panel. The speedometer drops when the panel breaks. Compare [the next round](../Proof/Convoy.html#2/all/201) after the winner keeps their skin and the other three players draw from the Blender.

[The two drives](../Proof/Validation/Island/Convoy322.json) use four game processes on one Mac, each with its own automated player, locker and custom skin, plus 28 bots per match. The test places the car and players on the snow. Their controllers then board, accelerate and brake. Each outgoing connection has 24 ms of simulated delay, 6 ms of variation and 1% packet loss. All four clients verified that the panel stopped blocking the car. The silent captures align at the first frame each player saw it break. Each video runs at half speed.

[The 0.3.25 multiplayer test](../Proof/Validation/Island/Crew325.json) passed all 783 checks across two matches using the packaged Development build on one Mac. Eight automated clients joined 24 bots. The host rendered the game and seven guests ran without graphics. Each match put four riders in a Rover and two in each Runner. All six driver handoffs succeeded. All eight clients agreed on the 2,839 panels destroyed in the first stress test and 2,858 in the second.

Each connection added 55 ms of delay in each direction, 15 ms of jitter and 2% packet loss. Eight new profiles exchanged 646 MB of custom skins and reached the first countdown after 87.68 seconds. The rematch reused every skin and reached countdown in 1.47 seconds. [The earlier editor test](../Proof/Validation/Island/Crew323.json) took 98.26 and 1.44 seconds respectively. These are loopback tests with simulated network conditions.

[Repeating the test without simulated delay or loss](../Proof/Validation/Island/CrewLocal322.json) took 47.01 seconds from the host entering the lobby to the first countdown. All eight clients reused the full set of skins on the rematch. It took 1.48 seconds to start the countdown again. These timings include scripted player joins on a single machine.

The included skins are already on each Mac. A first-time guest needs to exchange custom skins. In an [earlier Mac timing comparison](../Proof/Validation/Island/Crew.json), eight games on one Mac exchanged 646 MB across 56 transfers. With simulated lag and 2% packet loss, the first countdown began after 86.5 seconds, down from 147 seconds. The rematch took 1.5 seconds. The host and each guest request precise timing from macOS during transfers and multiplayer rounds. The request ends when the room is idle. Your loading time depends on the network, the machines and the skins already in the local cache.

## Lobby and locker

The bottom right of the solo and multiplayer lobbies shows your installed version. Compare it with a friend’s if you’re troubleshooting a party. It stays the same while an update downloads and changes when you start the new build.

The [red-plumed knight in the lobby](../Proof/Combat/Lobby.png) is Sol, the PromptKnight mascot. A new locker starts with a random trial. Joining again keeps your last available selection. The [36-point pointer](../Proof/Combat/Pointer.png) changes colour over a control and while you press or drag. It hides when you aim.

Press **A/D** or the arrows to change character. **L** opens the locker and **B** draws a random skin. **Enter** starts solo play or performs the current ready action in a room. The default guest name is Rookie. Click the name to change it. Signed-in players use their account name.

The locker distinguishes available trials from skins you have won. A random draw can bring a lost skin back to the island. Win the round to keep it.

**Back in play** marks a chance to recover a lost trial. If a bot is wearing that skin, look for the mark above it. Eliminate that specific rival yourself to queue one more trial. You still need a win to keep the skin. Finish any trial already waiting for you first.

Open **Locker** to see the skin’s origin, your best finish and your elimination and win counts with it. The signed-in view also shows how many players have kept that design and its worldwide totals. Milestones stay with the character. **Tide** appears at one win, **Twilight** at three and **Sunfire** at ten. The podium and glider reflect the crest. Every tier has the same combat stats.

While making a skin, **My skins** shows the private work in progress. The first preview is the concept. A fitted portrait replaces it when the model is ready. Watch the stage labels for motion and finishing work.

## Motion Lab

Press **Tab** or select **Motion Lab** in a local Editor, Debug or Development build. The public game hides this workspace unless the signed-in account has the developer grant. Everyone can still use Skin Studio to create a character.

In **All Skins**, select a thumbnail to load the character without changing your lobby selection. The authorized online account can preview every finished skin here, including skins belonging to other players. Use **B** to view the alternate Meshy model on a paired study. A preview never spends a trial or adds a win.

Choose **Acts → Elimination** to watch the current character break apart. **Cracks**, [**Split**](../Proof/Combat/Breakaway.png) and **Scatter** pause the effect at three points. Drag to orbit, use comma and period to step, or click the rate to slow playback. [**Compare**](../Proof/Combat/BreakawayPair.png) holds two versions at the same instant. Switching on hit zones temporarily restores the intact model. This preview leaves the locker and match record untouched. [Inspect the five original characters](../Proof/Combat.html#shatter).

Select **Travel → Down & revive** to check the fall, crawl, five-second assist and return to standing. Pause on **Down**, **Crawl** or **Revive** to inspect the pose. Your weapon comes back when you stand up.

**Travel** also includes two slides, three ledge heights and a buggy. Choose a motion, then use the three time marks to pause on a catch, pull or foot plant. Press **1–5** for the slide with a gun or **X** for the hammer. Switching loadouts during a slide preserves the current frame. Use **G** to inspect the wheel or ledge and **R** to reset the camera.

The [movement course](../Proof/Travel.html) shows the same actions in a match environment. Select two skins with **Compare** or choose **Match models** for the TRELLIS.2 and Meshy versions of one character. The reading switches from stamina to steering while driving. The cut at 5.3 seconds moves the test character from the deck to the parked buggy.

Select a movement, an action, Tidebreaker or one of the five guns. The gameplay rehearsal combines changes of speed, orientation and equipment. The individual clips show the fitted performances.

| Input | Action |
| --- | --- |
| A/D or arrows | Previous / next character |
| Drag / wheel | Orbit / zoom |
| Space | Pause or resume |
| Comma / period | Step back or forward by 1/60 second |
| 1–5 | Inspect a gun, retaining the selected action where available |
| X or 0 | Inspect Tidebreaker, including both swings and moving attacks |
| B | Compare local and Meshy models for the five original studies |
| H | Show body and critical regions. Point at the model to test a hit. |
| Q/E with zones on | Cycle the weapon used for the damage probe |
| J | Show joints |
| G | Cycle camera lenses in the single-character view |
| V on Tidebreaker | Cycle through a free swing, four wall approaches, a doorway and floorboards |
| V on Glide | Toggle the canopy |
| V on Gameplay test | Switch to the next of eight 12-second rehearsals |
| R | Reset camera |
| F | Toggle the expanded stage |
| Esc | Back |

Press **X** and choose **First impact**. Press **V** to place a practice surface in front of the same character. The camera stays put as the target changes. The dotted center marks your aim. The brackets show the wall or floor orientation. Follow the gold arc to see the hammer extend and come back. The distance reads from the striking face to the surface. A green flash marks the damage window when they touch. Try the moving strike, switch characters with the arrows, or use **B** on Sol to compare the two versions in the same stance.

In [**Motion Lab → Gear**](../Proof/Combat/MotionLab.png), select a weapon and use the five **Finish** swatches to compare factory paint, green enamel, blue steel, purple metalwork and polished gold. Drag to orbit it. Switch to **Reload** to see how the parts move. These choices apply only to the preview.

Choose **Gameplay test** at the bottom of Gear or Acts. Press **V** or click the routine at the lower left to cycle through Match, Steep aim, Hillside, Quick swap, Glide to win, Strafe, Last stand and Cancel reload. You can scrub the sequence and see the same in-between poses when you go back. Quick swap changes the weapon on screen as each grip takes over. Last stand includes the glider release and elimination.

Pick Sumi, choose the SMG and pause during a reload. Inspect the two working tentacles with the grip lens, advance a few frames, then turn on the hit regions. Switch to Dash to see how a harness replaces the hand grip. Open the [capture viewer](../Proof/Capture.html) to compare the rendered performance with the corresponding Sabin takes.

## Reporting a crash

Reopen the game and choose **Settings → Show logs**. Send the playtest organizer `PromptKnight-Crash.log` and the approximate time of the crash. The game appends new sessions, so the previous run should still be there. If it rotated, check `PromptKnight-Crash.previous.log` in the same folder.

This local file records the build, time in UTC, match phase, network role, player state and available crash addresses. It leaves out account names, prompts, chat, command lines and login credentials. A power loss, forced quit or severe fault can interrupt logging. In that case, include the last recorded state and any operating system crash report.

## Diagnosing a multiplayer join

Open [My log](../Proof/FramePacing.html#my-log) locally. Select `PromptKnight-Crash.log` from **Settings → Show logs**. Choose **Connections** if the file has both frame and connection data. Select an attempt by its UTC time. Compare the same attempt on both computers. A trace number connects these events with the service journal on updated clients.

The timeline shows when the game got a seat, reached the relay, exchanged gameplay packets and started a match. A missing event means that step wasn’t recorded. Linux 0.8.3 adds DNS, TCP, TLS and WebSocket upgrade timings. The viewer works offline and ignores raw error text.

## Reporting a slowdown

After a match, select **Settings → Show logs** and open `PromptKnight-Crash.log` in [My log](../Proof/FramePacing.html#my-log). Download the HTML report and open it in a browser if you are reading this on GitHub. Choose the session and select a point to see when the slowest frame occurred. Include the UTC time and what you were doing in your report.

Version 0.7.9 starts recording local timing summaries when you enter a match. The report also checks for other copies writing to the same log. An overlap can help diagnose a slowdown. It cannot show the cause on its own.
