# Guest vehicle prediction and delivery

All three console variables default to **0**. Leaving them there keeps
the existing steering history, replay and send timing. They are guest
settings. The host still validates the driver, ticket and sequence and
simulates movement, collision, boost and damage. The wheel RPC and
replication layout are unchanged.

| Guest setting | Effect of 1 |
| --- | --- |
| `Night.WheelPrediction` | Try the generated, bounded replay for the locally driven car. |
| `Night.WheelFlush` | Flush the connection immediately after a wheel RPC, including the focus-loss safety brake. This can send unrelated queued data and change packet grouping. |
| `Night.BrakeRefresh` | After a brake press in driving controls, sample **current** controls again on the next poll. A release wins. Holding the brake does not schedule a refresh every tick. |

For example, launch a Development guest with the following argument to
try generated replay with immediate flushing. Set all three values to 0
to return to normal behavior.

```text
-ExecCmds="Night.WheelPrediction 1,Night.WheelFlush 1,Night.BrakeRefresh 0"
```

## Why the predictor uses the host cursor

The earlier prototype estimated snapshot age from a separate receipt
and round-trip time. Current PromptKnight already publishes the driver's
ticket and the point the server has simulated through, in wrapping
milliseconds. We can use that information directly without another
acknowledgement or a clock estimate.

[The standalone C++ header](../Source/PromptsNight/NightWheelHistory.h)
was generated from Janus rules specialized to this protocol. It is
ordinary game source. Building, testing and running the game require
no Janus installation, library, service or generation step.

* Record the last 32 **changes** of control on the same local physics
  timeline used for the RPC. Retain all six bits, including boost.
  Heartbeats do not shift the start of a turn.
* Decode the signed difference between that clock and `Motor.Through`.
  For a covered interval of 0–300 ms, find the last change at or before
  the cursor. Replay the remaining spans in order through the existing
  physics callback. The intended result on these spans is the same as
  [current replay](../Source/PromptsNight/NightMotorPrediction.h).
* Reject wrong or unconfirmed seats, gaps, negative ages and long
  hitches **before** advancing the car. The regular history stays live
  for the original RPC clock, held time and fallback. A driver change
  clears both histories. Enabling this option adds a second small
  history for the local vehicle. Its CPU benefit is unproven.

Delivery is separate. Normal controls repeat a change after 16 ms and
send a steady heartbeat after 50 ms. At a stable 60 Hz the next poll
already passes the 16 ms threshold. At 120 Hz the opt-in brake poll
can move a repeat from the second tick to the first, about 16.7 to
8.3 ms. This is time to resend. The host still queues inputs on its
steering timeline. Flushing can shorten a wait for dispatch, while a
second send can recover a loss. Neither addresses a stall before the
first input poll.

## Checks on the current protocol

Run the portable regression test from the project root. It covers
ticket and clock resets, missing history, ring wrap, boost, replay
boundaries, 2,560 comparisons against the control-span rule and all
16 cases of the brake decision.

```sh
mkdir -p Saved
c++ -std=c++17 -O2 -I Source/PromptsNight Tools/Network/test_wheel.cpp -o Saved/test-wheel
Saved/test-wheel
```

For the rendered test use a Mac Development app, Python 3 and a free
loopback port. Each argument after the bundle selects prediction,
flush and refresh in that order. The host keeps the defaults.
`000` passes no overrides. The runner uses temporary sandbox profiles
under `Saved/Tests` and stops both processes after the driving relay.
It uses Sol and needs no private QA character fixtures.

```sh
python3 Tools/Network/wheel_relay.py /path/to/PromptKnight.app 100 000 110 101 111 011
```

Each run exercises two entries and exits, steering, boost, braking and
reverse. Check both local owners and both host lane results. The
[driving metric](../Tools/Network/driving.py) estimates the difference
between the car's displayed displacement and the displacement expected
from its wheels on adjacent guest frames. It measures visible corrections.
It cannot measure absolute distance to the host or input latency.

### Rendered checks on d79526c with this change

Each case ran once with a listen host and guest sharing one M2 Max Mac.
Both rendered offscreen at 1280 × 720 with a 120 fps cap, seed 36 and
30 bots. Unreal's configured outgoing delay was 55 ± 15 ms with 2%
loss per direction. The random packet schedules and frame loads varied
between cases. The counts below include only guest replay attempts
when the option was active. Compare these as smoke checks. One match
per setting cannot rank the options.

The UE 5.9 Development executable compiled and linked. Xcode stopped
during app finalization pending license acceptance. These tests used
a locally staged executable with an existing cook. The newer paving
material was missing, so roads used the plain fallback. Packaging,
a fresh cook and Shipping remain unverified.

| Flags | Frames sampled | Generated | Fallback | Correction p95 cm | Frame p95 ms | Jumps >25 cm |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `000` | 314 | 0 | 0 | 0.116 | 23.408 | 0 |
| `100` | 260 | 99 | 6 | 0.166 | 29.332 | 0 |
| `110` | 319 | 96 | 6 | 0.109 | 22.443 | 0 |
| `101` | 330 | 96 | 5 | 0.128 | 21.226 | 0 |
| `111` | 319 | 94 | 10 | 0.125 | 23.147 | 0 |
| `011` | 282 | 0 | 0 | 0.114 | 26.415 | 0 |

All 24 lane checks passed. Generated replay handled 385 attempts and
fell back 27 times across the four enabled runs.
See the [aggregate guest results](../Proof/Validation/Online/WheelReplay.json).

## Earlier measurements that motivated the options

These numbers apply to **86ae4b1**, before the current steering buffer,
timestamped replay and faster transition repeats. The historical experiment
compared its original behavior with a generated, receipt-based predictor.
The current PR uses the existing host cursor. **The historical gains do
not establish a speedup over 0.7.4.**

[Per-match and pooled measurements](../Proof/Validation/Online/WheelBaseline.csv)
cover 20 scored Unreal Development matches on two M2 Max Macs with
offscreen Metal clients, capped at 60 fps. Two scripted drivers and 30
bots ran seed 36. Remote imposed 55 ± 15 ms and 2% target loss each
way. Stress used 100 ± 35 ms and 5%. A relay assigned the same delay
and loss to corresponding control changes and repeat indices in each
five-way comparison. The two brake intervals were 1,037 and 959 ms,
with the second pass in reverse order. The physical network, CPU load
and frame timing still varied.

Each row pools two matches. Prediction is on for every row except
Stock. All columns are p95. Command times an exact wheel sequence from
send to host application. Brake starts at first send and includes
retries. Intent starts at the scripted brake request, before polling.
Error compares the smoothed guest position to the time-aligned host
position in the horizontal plane.

| Profile | Mode | Command ms | Brake ms | Intent ms | Error cm |
| --- | --- | ---: | ---: | ---: | ---: |
| Remote | Stock | 116.0 | 117.2 | 133.9 | 68.2 |
| Remote | Predict | 131.9 | 141.9 | 182.6 | 13.9 |
| Remote | Flush | 84.4 | 86.6 | 125.3 | 19.5 |
| Remote | Refresh | 109.7 | 91.2 | 143.7 | 16.1 |
| Remote | Both | 87.5 | 90.7 | 108.8 | 16.2 |
| Stress | Stock | 157.4 | 207.4 | 282.8 | 104.1 |
| Stress | Predict | 171.6 | 196.5 | 217.1 | 33.0 |
| Stress | Flush | 142.7 | 200.6 | 221.9 | 22.0 |
| Stress | Refresh | 152.5 | 149.2 | 165.8 | 21.0 |
| Stress | Both | 166.8 | 193.2 | 212.3 | 30.2 |

* The host applied 7,278 of 8,166 exact sequences and all 440 brake
  requests. A later input interrupted one stop. Each row has just 44
  brake requests, so its nearest-rank p95 is the third largest.
* Refresh alone recovered all three planned first-send brake losses
  fastest. Combining both options made the Stress command tail worse
  than stock. Flush alone reduced both pooled command and brake tails,
  but it lost the Remote advantage when all five modes had complete
  nearby LAN probe replies. That comparison selects a subset after the
  fact.
* One Remote stock run omitted the opening neutral input. Its replacement
  matched the full schedule and had 12.08% missing probe replies. Remote
  Flush also had 109 of 2,272 driving frames over 50 ms versus 1 of 3,133
  for stock. On Stress the ordering reversed. The CSV includes stalls,
  probe gaps, brakes still pending after 150 ms and position error when
  holding the last guest pose on a 60 Hz grid.

Before changing defaults, repeat matched schedules on the current
protocol with controlled load, and separately time input polling,
dispatch, host queuing, simulated brake onset and low speed. Require
stable frame pacing and completed stops as well as good latency tails.
