# Guest vehicle prediction and delivery

**Recommendation for `cffda28`** — Keep stock replay. In the
[16 matched games](#matched-two-mac-comparison-on-cffda28), some runs
looked smoother with the generated option, but identical input histories
produced identical replay decisions and maintaining two histories cost more.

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
  history for the local vehicle.

Delivery is separate. Normal controls repeat a change after 16 ms and
send a steady heartbeat after 50 ms. At a stable 60 Hz the next poll
already passes the 16 ms threshold. At 120 Hz the opt-in brake poll
can move a repeat from the second tick to the first, about 16.7 to
8.3 ms. This is time to resend. The host still queues inputs on its
steering timeline. Flushing can shorten a wait for dispatch, while a
second send can recover a loss. Neither addresses a stall before the
first input poll.

## Matched two-Mac comparison on `cffda28`

The earlier gains against `86ae4b1` came from a different comparison.
Main now tracks how far the server has simulated along the input timeline,
replays changes and repeats transitions promptly. The generated option
uses the same timestamp and keeps the original replay for fallback.

### What changed on screen and on the host

Each row pools two matches. Compare Stock to Predict with ordinary delivery,
then Flush to Predict + flush with immediate delivery. Brake refresh stayed
off. Command is send to host queue for an accepted wheel sequence. Brake
queue starts at the **first** brake send, including retries. Onset starts
at that same send and ends when the host steering buffer switches to brake.
XY compares the visible guest car to the time-aligned host. This includes
the intended lead from local prediction. Correction estimates the unexpected
part of the car's displacement between guest frames using
[`driving.py`](../Tools/Network/driving.py). A smooth car can be far ahead
of the host. Columns are nearest-rank p95 except for the stall counts.

| Link | Mode | Command ms | Brake queue ms | Onset ms | XY cm | Correction cm | Guest >50 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Remote | Stock | 143.7 | 148.9 | 193.0 | 214.7 | 0.118 | 43 / 2868 |
| Remote | Predict | 89.6 | 89.3 | 153.3 | 203.9 | 0.065 | 4 / 3099 |
| Remote | Flush | 81.8 | 79.7 | 150.4 | 275.5 | 0.092 | 9 / 3099 |
| Remote | Predict + flush | 86.3 | 87.9 | 136.3 | 217.9 | 0.071 | 31 / 2845 |
| Stress | Stock | 149.4 | 159.4 | 306.9 | 339.4 | 3.527 | 17 / 3078 |
| Stress | Predict | 151.3 | 153.7 | 178.5 | 543.3 | 1.988 | 12 / 3083 |
| Stress | Flush | 140.3 | 140.4 | 288.6 | 329.9 | 2.876 | 0 / 3167 |
| Stress | Predict + flush | 141.8 | 157.5 | 292.4 | 343.3 | 3.208 | 7 / 3136 |

* **Visible correction.** With ordinary delivery this was lower with
  prediction in all four pairs. The pooled difference on Remote was about
  half a millimetre. On Stress it was 1.54 cm, but XY separation grew
  by 204 cm. Neither mode showed a jump above 25 cm. With flushing on,
  correction was higher with prediction in both Stress pairs. The identical
  replay decisions below give no evidence of a change in the physics inputs
  that would explain the smoother runs.
* **Remote.** In the first pair, stock had 42 guest frame intervals over
  50 ms and 20.64% timeouts on separate LAN probes. Predict had one and
  0.76%. In reversed order, command p95s were 89.8 and 89.4 ms. Stock
  had earlier braking (144.6 vs 153.9 ms) and smaller XY separation
  (194.6 vs 207.4 cm). The pooled command gap overstates what repeated.
* **Stress.** On the first pair's second ride, the median wait **after**
  queueing a brake was 150.9 ms on stock and 50.8 ms on Predict. In
  reversed order, p95 brake onset was 177.0 vs 178.5 ms and XY was
  547.4 vs 553.6 cm. Both runs had complete LAN probe replies. Investigate
  when the host anchors its steering clock and how long changes wait in
  [`FNightSteeringBuffer`](../Source/PromptsNight/NightMotorPrediction.h).
  The guest history has no direct control over that wait.
* **Immediate flush.** With flushing fixed on, adding prediction lowered
  Stress p95 brake onset by 96 ms in one pair and raised it by 118 ms
  in the other. In the latter run, the generated code handled 38 of 317
  callbacks. The server cursor was outside the 0–300 ms window on 268.
  These runs give no reason to enable either switch by default. They do
  not evaluate brake refresh.

All 352 brake requests reached the host and had a subsequent brake-on
transition. We observed absolute speed at or below 72 cm/s under braking
in 340 cases before release, seat exit or the next request. In the other
12, the first ride's host trace ended while the car was still braking
above that threshold. The trace stops when the driver leaves.
An onset has no sequence ID, so it is a temporal match. The host can
also brake on timeout. Each pooled onset p95 is just the third highest
of 44 observations. The two matches per setting cannot establish a
reliable latency gain.

### Same inputs, both predictors

We replayed all 5,916 recorded callbacks through both C++ paths offline,
including the histories captured on stock. The generated path covered
4,580 callbacks. Its other 1,336 attempts emitted no steps before
fallback. **Zero differences** in replay success or the 8,599 ordered
control spans, comparing all button bits and exact float32 durations.
Decisions agreed with the logged live flags. In the eight enabled games,
2,479 of 2,997 callbacks actually used generated replay. These are
comparisons of the inputs passed to the physics callback.

The portable CPU test measured 5.01 ns per history event on stock and
7.34 ns with prediction enabled (medians across 11 alternating pairs).
Each pass included recording, clock and held time, replay, fallback and
resets. The enabled path also maintained the ring. The harness compiled
the original history functions and the PR header with an adapter using
`std::vector` for Unreal arrays, and hashed the outputs. It excluded
physics, networking, rendering, logging and console settings. A separate
test using prebuilt copies measured 8.46 vs 8.61 ns per replay. Neither
measurement shows a CPU gain or measures end-to-end frame cost.

### What was matched

* Separate UE 5.9 Mac Development builds of `cffda28` and the merge of
  `fef4baf` into it, with equivalent trace hooks and an extended driving
  relay. Stock used the main executable. The other three used the PR
  executable. Only the guest received switch overrides. One unscored pilot
  verified the setup. All 64 owner and authority lane checks
  passed across 16 scored matches.
* A listen host on one M2 Max Mac and a guest on another both rendered
  Metal offscreen at 1280 × 720 with a 60 fps cap. Seed 36, 30 bots,
  two entries, steering, boost, reverse, two initial brakes and 20 more
  acceleration and brake cycles. Each pair ran in both orders, with 1,037
  and 959 ms between the extra brake requests.
* A UDP relay added Remote (55 ± 15 ms, 2% target loss) or Stress
  (100 ± 35 ms, 5%) each way. It assigned the same delay and drop decision
  by profile, cadence, change index within brake or other controls, and
  repeat index. Background traffic used a separate ordinal per direction.
  The two initial brakes were protected. First-send losses were fixed
  at zero-based slot 18 for Remote at 1,037 ms and slots 9 and 20 for
  Stress at 1,037 and 959 ms respectively. Extra repeats never advanced
  another input's schedule. We verified all 118,859 assignments and all
  50 first sends per run. Frame timing, packet counts, LAN delays
  and the order the host accepted packets could still differ.
* Independent 20 Hz probes aligned Mach clocks. Timeouts mean no matching
  reply within the 50 ms probe period. XY uses confirmed seats and linear
  interpolation across host gaps of at most 50 ms. The CSV gives excluded
  counts, a 60 Hz hold-last-pose check and XY bounds for clock uncertainty
  assuming relative drift within 250 ppm. These bounds exclude run variance.
* Both executables linked and ran with the same existing cook and plain
  road fallback. Xcode did not finalize the apps. The license check now
  passes, but the build toolchain could not load a simulator plug-in.
  These were locally staged Development runs. A clean cook, packaging
  and Shipping remain unverified.

[Per-match and pooled results](../Proof/Validation/Online/WheelMatched.csv)
include commands accepted in both members of a pair (`common_*`, matched
by change and repeat), guest and host frame gaps and live replay timings
including physics. The latter compare different workloads. Stock and
Predict took 96 and 92 µs p95 on Remote, 159 and 177 µs on Stress.
[Schedule and replay checks](../Proof/Validation/Online/WheelMatched.json)
include code revisions, shared packet counts and offline CPU results.
These aggregates come from the instrumented two-Mac run. The loopback
script below runs a shorter smoke test with Unreal packet emulation.

## Smoke checks on the current protocol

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
