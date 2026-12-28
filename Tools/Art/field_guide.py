"""Make the local field guide from Unreal's own survey and gameplay captures."""
import argparse
import json
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'Proof/Excursion'


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    for key in ('album', 'ride', 'locker', 'party', 'combat'):
        cli.add_argument('--' + key, type=Path, required=True)
    args = cli.parse_args()
    shots = []
    OUT.mkdir(exist_ok=True)

    def add(key, title, region, scene, note, folder=None):
        source = folder or args.album
        pattern = f'{scene:03}_*.png' if isinstance(scene, int) else scene + '.png'
        [path] = source.glob(pattern)
        if any(s['key'] == key for s in shots):
            raise ValueError(f'Duplicate frame {key}')
        with Image.open(path) as original:
            w, h = original.size
            if w < 1152 or abs(w / h - 16/9) > .015:
                raise ValueError(f'Check {path}, {w} × {h}')
            original.convert('RGB').save(OUT / (key + '.jpg'), quality=90, optimize=True, progressive=True)
        shots.append(dict(group=group, key=key, title=title, region=region, note=note))

    group = 'Railway'
    add('express', 'All aboard', 'Lantern Shoals', 'Ride369',
        'Glide onto the train or take a zipline up to the platform. When the train stops, you have 12 seconds to board before it rolls on.', args.ride)
    add('engine', 'The locomotive', 'Front of the train', 0,
        'Watch the cyan train on your map. The locomotive sets the pace along nearly five kilometres of raised track, with eight stops on the way around.')
    add('carriage', 'First class', 'Passenger car', 2,
        'Go inside for a chest and solid cover. The openings on both sides let a second squad board from the roof or platform.')
    add('flatcar', 'Mind the gap', 'Freight car', 3,
        'The middle wagon trades walls for a long view down the line. The chest rides with the car as the train rounds a corner.')
    add('tail', 'The last car', 'Observation car', 5,
        'Each of the three cars behind the locomotive carries a chest. Check the rear car before you leave the train.')
    add('snow', 'Above the ice', 'Snowcap Ridge', 8,
        'The viaduct takes you above the frozen lowlands. A squad watching from a ridge can see the roof before you see them.')
    add('cable', 'Catch a lift', 'Station approach', 'Zip',
        'Press E at either end of a zipline. Ride to the other side or jump off early with Space. Follow the cable down to find its return station.', args.ride)
    add('spring', 'Launch pad', 'Wayside', 38,
        'Stand beside the marked disc and press E to launch over the approach. Check where you will land before you jump.')

    group = 'Roads'
    add('caravan', 'Follow the gold', 'Roaming caravan', 22,
        'Track the red marker on the map. The caravan has an armed escort in a live match. Draw the guards away or defeat them to unlock its chest.')
    add('dune', 'Dune Buggy', 'One seat', 24,
        'A solo ride with quick steering. Hold Shift for a burst of speed. Release it to let the boost meter refill.')
    add('devil', 'Dust Devil', 'One seat', 31,
        'This little racer puts the power down quickly and bites into dirt. Take the short way through a field.')
    add('runner', 'Tide Runner', 'Two seats', 26,
        'One drives, one fires. Stay in the passenger seat when your driver jumps out, or leave and take the empty wheel.')
    add('sunset', 'Sunset GT', 'Two seats', 33,
        'Stay on the main roads for the best top speed. The GT loses grip on loose ground, so brake early for the turn off the highway.')
    add('rover', 'Reef Rover', 'Four seats', 28,
        'Carry the whole party in one car. Keep an eye on the hull and use the boost before the storm reaches your back seats.')
    add('hauler', 'Ridge Hauler', 'Four seats', 35,
        'Take the rough route with more bite on loose ground. The long body turns slowly, so set up your approach before the bend.')
    add('service', 'Service stop', 'Maple Vale', 45,
        'Stop over the painted cross and stay in the driving seat while the hull repairs. Open the shutter with E to leave from the other side.')

    group = 'Caverns'
    add('tea','Emerald arch', 'Tea Terraces', 62,
        'A green glow under the overhang points to a chest. A launch pad sits just outside the entrance, handy if someone corners you in the vault.')
    add('ridge','Ice vault', 'Snowcap Ridge', 66,
        'Watch for the glint of a chest near the wall. The opposite opening is visible from the entrance, so a straight run exposes you to distant shots.')
    add('blossom','Petal curtain', 'Blossom Wood', 68,
        'Follow the pink branches over the mouth of the tunnel. The lip of the arch gives you a view of the approach.')
    add('maple','Amber chamber', 'Maple Vale', 71,
        'Watch the shadow line at the far end. The warm light of the crystals can make an unopened chest hard to distinguish by colour alone.')
    add('dunes','Sunbaked stone', 'Saffron Dunes', 72,
        'Sand-coloured ledges rise on both sides of the passage. Keep the pillars between you and an opponent firing from outside.')
    add('goldwind','Shelter in the downs', 'Goldwind Downs', 74,
        'Slip under the grassy ridge to break sightlines across the fields. Listen for the change in footsteps as another squad reaches the vault.')
    add('mirror','Salt crown', 'Mirror Flats', 76,
        'The salt formations catch the light above the entrance. Check the high approach before you leave the shade.')
    add('marsh','Violet lanterns', 'Moonlit Marsh', 79,
        'Violet crystals light both sides of the tunnel. The bright opening at the far end can silhouette someone coming in.')

    group = 'Combat'
    add('shield','Shield contact', 'Lantern Plaza', 'Ward',
        'An incoming shot lights up the shield on the side it hit. Check the blue bar before trading another volley.', args.combat)
    add('break','Glass break', 'Lantern Plaza', 'Crack',
        'The shield fractures when it runs out. Any damage left in the same hit goes straight to health.', args.combat)
    add('wound','Health damage', 'Lantern Plaza', 'Wound',
        'Red marks a health hit. Watch your green bar and move behind cover before healing.', args.combat)
    add('shot','Return fire', 'Lantern Plaza', 'Shatter',
        'Follow the real path of a shot. A moving opponent can cross your sight before the round reaches them. Watch for the blue break indicator.', args.combat)
    add('scatter','Last hit', 'Lantern Plaza', 'Scatter',
        'The breakup follows the defeated character’s posed surface. The fragments are visual effects and cannot block the next bullet.', args.combat)
    add('loot','Claim the spoils', 'Lantern Plaza', 'Spoils',
        'A defeated player drops their gear. Run over an exact weapon match to upgrade it. Hold E to swap for a different model when that slot is full.', args.combat)

    group = 'Skins'
    add('fit','First look', 'Skin Studio', 'Fitting',
        'Follow a new skin through production. The first sketch gives way to a fitted portrait as the character takes shape. This screen uses a sample job.', args.locker)
    add('crew','Party lineup', 'Multiplayer', 'Party4',
        'Each player stands on a separate disc with the skin they have selected. Wait for the party to be ready before finding a match.', args.party)
    add('blender','Into the Blender', 'Match report', 'Whirl',
        'Lose a trial and the skin returns to the Blender. A kept character stays in your locker, even after a loss.', args.locker)
    add('rival','Another chance', 'Locker', 'Lost',
        'Look for Back in Play. When a bot brings back a lost skin, eliminate that rival yourself to earn another trial.', args.locker)
    add('keeper','A skin’s history', 'Locker', 'Keeper',
        'See your best finish, matches, eliminations and wins for this design. Keepers counts the players who have won with it.', args.locker)
    add('sunfire','Ten victories', 'Play', 'Sunfire',
        'Win once to earn Tide, three times for Twilight and ten times for Sunfire. The crest, podium and glider celebrate that character. Every tier has the same combat stats.', args.locker)

    (OUT / 'Frames.js').write_text('const shots = ' + json.dumps(shots, ensure_ascii=False, indent=2) + ';\n')
    print(len(shots), 'views')


if __name__ == '__main__':
    main()
