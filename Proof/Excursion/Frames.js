const shots = [
  {
    "group": "Railway",
    "key": "express",
    "title": "All aboard",
    "region": "Lantern Shoals",
    "note": "Glide onto the train or take a zipline up to the platform. When the train stops, you have 12 seconds to board before it rolls on."
  },
  {
    "group": "Railway",
    "key": "engine",
    "title": "The locomotive",
    "region": "Front of the train",
    "note": "Watch the cyan train on your map. The locomotive sets the pace along nearly five kilometres of raised track, with eight stops on the way around."
  },
  {
    "group": "Railway",
    "key": "carriage",
    "title": "First class",
    "region": "Passenger car",
    "note": "Go inside for a chest and solid cover. The openings on both sides let a second squad board from the roof or platform."
  },
  {
    "group": "Railway",
    "key": "flatcar",
    "title": "Mind the gap",
    "region": "Freight car",
    "note": "The middle wagon trades walls for a long view down the line. The chest rides with the car as the train rounds a corner."
  },
  {
    "group": "Railway",
    "key": "tail",
    "title": "The last car",
    "region": "Observation car",
    "note": "Each of the three cars behind the locomotive carries a chest. Check the rear car before you leave the train."
  },
  {
    "group": "Railway",
    "key": "snow",
    "title": "Above the ice",
    "region": "Snowcap Ridge",
    "note": "The viaduct takes you above the frozen lowlands. A squad watching from a ridge can see the roof before you see them."
  },
  {
    "group": "Railway",
    "key": "cable",
    "title": "Catch a lift",
    "region": "Station approach",
    "note": "Press E at either end of a zipline. Ride to the other side or jump off early with Space. Follow the cable down to find its return station."
  },
  {
    "group": "Railway",
    "key": "spring",
    "title": "Launch pad",
    "region": "Wayside",
    "note": "Stand beside the marked disc and press E to launch over the approach. Check where you will land before you jump."
  },
  {
    "group": "Roads",
    "key": "caravan",
    "title": "Follow the gold",
    "region": "Roaming caravan",
    "note": "Track the red marker on the map. The caravan has an armed escort in a live match. Draw the guards away or defeat them to unlock its chest."
  },
  {
    "group": "Roads",
    "key": "dune",
    "title": "Dune Buggy",
    "region": "One seat",
    "note": "A solo ride with quick steering. Hold Shift for a burst of speed. Release it to let the boost meter refill."
  },
  {
    "group": "Roads",
    "key": "devil",
    "title": "Dust Devil",
    "region": "One seat",
    "note": "This little racer puts the power down quickly and bites into dirt. Take the short way through a field."
  },
  {
    "group": "Roads",
    "key": "runner",
    "title": "Tide Runner",
    "region": "Two seats",
    "note": "One drives, one fires. Stay in the passenger seat when your driver jumps out, or leave and take the empty wheel."
  },
  {
    "group": "Roads",
    "key": "sunset",
    "title": "Sunset GT",
    "region": "Two seats",
    "note": "Stay on the main roads for the best top speed. The GT loses grip on loose ground, so brake early for the turn off the highway."
  },
  {
    "group": "Roads",
    "key": "rover",
    "title": "Reef Rover",
    "region": "Four seats",
    "note": "Carry the whole party in one car. Keep an eye on the hull and use the boost before the storm reaches your back seats."
  },
  {
    "group": "Roads",
    "key": "hauler",
    "title": "Ridge Hauler",
    "region": "Four seats",
    "note": "Take the rough route with more bite on loose ground. The long body turns slowly, so set up your approach before the bend."
  },
  {
    "group": "Roads",
    "key": "service",
    "title": "Service stop",
    "region": "Maple Vale",
    "note": "Stop over the painted cross and stay in the driving seat while the hull repairs. Open the shutter with E to leave from the other side."
  },
  {
    "group": "Caverns",
    "key": "tea",
    "title": "Emerald arch",
    "region": "Tea Terraces",
    "note": "A green glow under the overhang points to a chest. A launch pad sits just outside the entrance, handy if someone corners you in the vault."
  },
  {
    "group": "Caverns",
    "key": "ridge",
    "title": "Ice vault",
    "region": "Snowcap Ridge",
    "note": "Watch for the glint of a chest near the wall. The opposite opening is visible from the entrance, so a straight run exposes you to distant shots."
  },
  {
    "group": "Caverns",
    "key": "blossom",
    "title": "Petal curtain",
    "region": "Blossom Wood",
    "note": "Follow the pink branches over the mouth of the tunnel. The lip of the arch gives you a view of the approach."
  },
  {
    "group": "Caverns",
    "key": "maple",
    "title": "Amber chamber",
    "region": "Maple Vale",
    "note": "Watch the shadow line at the far end. The warm light of the crystals can make an unopened chest hard to distinguish by colour alone."
  },
  {
    "group": "Caverns",
    "key": "dunes",
    "title": "Sunbaked stone",
    "region": "Saffron Dunes",
    "note": "Sand-coloured ledges rise on both sides of the passage. Keep the pillars between you and an opponent firing from outside."
  },
  {
    "group": "Caverns",
    "key": "goldwind",
    "title": "Shelter in the downs",
    "region": "Goldwind Downs",
    "note": "Slip under the grassy ridge to break sightlines across the fields. Listen for the change in footsteps as another squad reaches the vault."
  },
  {
    "group": "Caverns",
    "key": "mirror",
    "title": "Salt crown",
    "region": "Mirror Flats",
    "note": "The salt formations catch the light above the entrance. Check the high approach before you leave the shade."
  },
  {
    "group": "Caverns",
    "key": "marsh",
    "title": "Violet lanterns",
    "region": "Moonlit Marsh",
    "note": "Violet crystals light both sides of the tunnel. The bright opening at the far end can silhouette someone coming in."
  },
  {
    "group": "Combat",
    "key": "shield",
    "title": "Shield contact",
    "region": "Lantern Plaza",
    "note": "An incoming shot lights up the shield on the side it hit. Check the blue bar before trading another volley."
  },
  {
    "group": "Combat",
    "key": "break",
    "title": "Glass break",
    "region": "Lantern Plaza",
    "note": "The shield fractures when it runs out. Any damage left in the same hit goes straight to health."
  },
  {
    "group": "Combat",
    "key": "wound",
    "title": "Health damage",
    "region": "Lantern Plaza",
    "note": "Red marks a health hit. Watch your green bar and move behind cover before healing."
  },
  {
    "group": "Combat",
    "key": "shot",
    "title": "Return fire",
    "region": "Lantern Plaza",
    "note": "Follow the real path of a shot. A moving opponent can cross your sight before the round reaches them. Watch for the blue break indicator."
  },
  {
    "group": "Combat",
    "key": "scatter",
    "title": "Last hit",
    "region": "Lantern Plaza",
    "note": "The breakup follows the defeated character’s posed surface. The fragments are visual effects and cannot block the next bullet."
  },
  {
    "group": "Combat",
    "key": "loot",
    "title": "Claim the spoils",
    "region": "Lantern Plaza",
    "note": "A defeated player drops their gear. Run over an exact weapon match to upgrade it. Hold E to swap for a different model when that slot is full."
  },
  {
    "group": "Skins",
    "key": "fit",
    "title": "First look",
    "region": "Skin Studio",
    "note": "Follow a new skin through production. The first sketch gives way to a fitted portrait as the character takes shape. This screen uses a sample job."
  },
  {
    "group": "Skins",
    "key": "crew",
    "title": "Party lineup",
    "region": "Multiplayer",
    "note": "Each player stands on a separate disc with the skin they have selected. Wait for the party to be ready before finding a match."
  },
  {
    "group": "Skins",
    "key": "blender",
    "title": "Into the Blender",
    "region": "Match report",
    "note": "Lose a trial and the skin returns to the Blender. A kept character stays in your locker, even after a loss."
  },
  {
    "group": "Skins",
    "key": "rival",
    "title": "Another chance",
    "region": "Locker",
    "note": "Look for Back in Play. When a bot brings back a lost skin, eliminate that rival yourself to earn another trial."
  },
  {
    "group": "Skins",
    "key": "keeper",
    "title": "A skin’s history",
    "region": "Locker",
    "note": "See your best finish, matches, eliminations and wins for this design. Keepers counts the players who have won with it."
  },
  {
    "group": "Skins",
    "key": "sunfire",
    "title": "Ten victories",
    "region": "Play",
    "note": "Win once to earn Tide, three times for Twilight and ten times for Sunfire. The crest, podium and glider celebrate that character. Every tier has the same combat stats."
  }
];
