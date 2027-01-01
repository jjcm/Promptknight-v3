# Windows x64

Extract the complete ZIP to a writable folder, then open `PromptKnight.exe`. Keep `Game` next to it. The outer launcher starts Unreal, waits for game exit and manages signed updates to the inner folder. Launching the inner executable directly skips this step. The signed update manifest and the Windows publisher identity are separate checks. Starting in 0.8.6, the ZIP contains three programs signed by Diffui, Inc. You can check each program in Properties → Digital Signatures. The launchers and Shipping executable have separate signatures and timestamps. [Microsoft SmartScreen](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/smartscreen-reputation) can still show “Windows protected your PC” while an unfamiliar file builds reputation. If the signature fails verification or the publisher differs, stop and check your download.

The [0.9.0 Windows checks](../Proof/Validation/Online/Windows090.json) cover signatures on the launcher and both game executables. The fresh ZIP reached the lobby in 4.13 seconds in Wine with DXVK. Each of the eight archived launchers from 0.8.2 through 0.8.9 recovered from a simulated launch failure and then opened 0.9.0. A Windows guest and Linux host finished a 100-fighter match together. SmartScreen and Credential Manager across reboots still need a native Windows check.

The [0.8.9 launch and update checks](../Proof/Validation/Online/Windows089.json) cover a fresh installation and all eight launchers from 0.8.1 through 0.8.8. The signed ZIP reached the lobby in 4.1 seconds under Wine with DXVK. In a private match with a Linux host, both players rode the ravine zipline, jumped, landed with full health and returned to the same party. We still need a native Windows playtest to check SmartScreen and sign-in across reboots.

## Keeping a game login from 0.8.8 onward

After a successful link, the client saves the game session in Windows Credential Manager for the current Windows user on this PC. Replacing the launcher or moving the game leaves the login intact. Pre-0.8.8 clients saved no Windows login, so the first launch after upgrading needs a fresh sign-in. Sign out on shared computers. A rejected session is removed. A network outage leaves it available for another attempt. If Windows refuses storage the login lasts for that run and the local crash log records the Windows error number.

The [test program](../Tools/Windows/session_smoke.cpp) uses the same storage implementation as the game with a separate synthetic name. Run this on the private Linux builder from the repository root. It launches fresh processes from read-only directories in a disposable Wine profile and checks persistence, replacement, sign-out, capacity validation and malformed data. A native Windows check should also include a reboot, switching Windows users and an update through the launcher.

```sh
tar -cf - Tools/Windows/session_smoke.cpp Source/PromptsNight/Windows/NightWindowsSession.h |
  docker run -i --rm --init --network none --cap-drop=ALL --security-opt=no-new-privileges \
    --cpus=2 --memory=3g promptknight/ue-autosdk:5.9-72777b0 xvfb-run -a bash -ec "$(cat Tools/Windows/session_check.sh)"
```

## Sign a Windows build

Use a private signing machine with Azure CLI signed into the authorized release profile. Keep all Azure credentials off the build host. Put Jsign 7.7 in `$PK_WINDOWS_SIGNING_TOOLS/jsign-7.7.jar`, Microsoft's Identity Verification Root CA 2020 in DER format at `microsoft.crt`, and osslsigncode at `verifier/osslsigncode` in the same directory. The tool checks the pinned JAR and root digests before use. Set `PK_SIGN_JAVA` to the Java executable if using a system runtime.

```sh
python3 Tools/Windows/authenticode.py --tools "$PK_WINDOWS_SIGNING_TOOLS" sign "$UNSIGNED_PROGRAMS" "$SIGNED_PROGRAMS"
# Package and test the signed programs on the builder, then check the final ZIP.
python3 Tools/Windows/authenticode.py --tools "$PK_WINDOWS_SIGNING_TOOLS" verify "$SIGNED_ZIP"
```

Supply a directory containing the three freshly built programs named `PromptKnight.exe`, `PromptsNight.exe` and `PromptsNight-Win64-Shipping.exe`. The output directory must be empty. Transfer only the signed programs back to the builder. The signing step uses a short-lived delegated Azure token. The verifier checks the publisher, signing chain, timestamp and each executable digest. It rejects extra executable entry points. Unchanged launcher files may be carried forward from the latest signed archive after comparison and verification. Use `--previous-release` to name a specific verified ZIP. Stage the signed ZIP before creating the delta patches and run the lobby, update and rollback tests against those exact bytes. Existing updaters replace the game directory and keep the outer launcher. A fresh ZIP also updates that launcher.

## Check a stutter on a Windows PC

1. Play the route that stutters, finish the match and open **Settings → Show logs**. Keep the raw log on that PC.
2. Save [Frame check](../Tools/Windows/hitches.html) as a single HTML file and open it locally in Edge or Chrome. Choose `PromptKnight-Crash.log`. If the game rotated the log, try `PromptKnight-Crash.previous.log` separately.
3. Pick the launch with the matching play time. **Select summary** and Ctrl+C copy the phase totals and five worst periods without dates, process IDs, paths or raw log lines. The page makes no network requests.

Each peak time is measured from game startup to the end of the longest frame in that period. A player state describes the last nearby snapshot before that frame. A phase can include multiple rounds. No timing is recorded for the lobby. A low frame limit can explain many frames over 25 ms.

Repeat the same drop after relaunch with the same cap, resolution and display mode. Leave shader caches intact. For a separate Alt+Tab check, switch to another Windows app and back, then check recovery before clicking. Note the switch time yourself. The existing log does not record focus changes, driver versions, graphics API or GPU costs. The [Wine cache and focus tests](Performance.md#windows-under-wine) describe the Linux builder. They cannot establish the cause of a hitch on a Windows PC.

Run `node --test Tools/Windows/test_hitches.mjs` with Node 20 or newer for synthetic reader tests.

## Private Linux builder

The 0.7.6 build used the Win64 installed engine (UE 5.9, CL 61469031), Epic's Wine fork, VS 2022 and Windows SDK 26100. Keep Epic accounts, Legendary authorization, toolchains, caches, images, and engine binaries private. Use a trusted x86-64 host with Docker and a case-preserving writable disk. Allow roughly 28 GiB RAM for each concurrent cook. Never run unreviewed changes on a builder with access to signing or publication credentials.

1. Set `work` to an absolute, private directory. Obtain the licensed Windows installation using the owner's Epic account. Verify the installation against its manifest. Set `UE_ROOT=$work/engine`, the directory containing `Engine`.
2. Check out [Epic's WineResources](https://github.com/EpicGames/WineResources) under `$work/wine-resources` at the revision in `Tools/Windows/prepare_sdk.py`. Install its build requirements in a Python virtual environment, then run `python build/build.py --layout --no-sudo` in that checkout. Build the generated `build/context` with Docker Buildx as `promptknight/ue-wine:11.7-72777b0` using `--load --platform linux/amd64`. Limit the generated make job count on shared hosts.
3. Put the pinned [msvc-wine](https://github.com/mstorsjo/msvc-wine) downloader in `$work/msvc/vsdownload.py`. The helper checks its digest and chooses the SDK components from the engine manifest. Run the following from the PromptKnight repository once the owner has accepted the Microsoft terms.

```sh
python3 -I Tools/Windows/prepare_sdk.py "$work" "$UE_ROOT" --accept-microsoft-license
docker buildx build --load --platform linux/amd64 -t promptknight/ue-msvc:5.9-vs2022 "$work/sdk-source"
docker buildx build --load --platform linux/amd64 -t promptknight/ue-autosdk:5.9-72777b0 "$work/sdk"
```

## Build and check

Use separate working trees and engine directories for simultaneous Development and Shipping builds. The game tree contains only the project, source, configuration, Windows icon and packaged content. Copy generated assets before cooking. The build container runs with networking disabled. It needs write access to both trees. Set `PK_DOCKER_SUDO=1` for a host configured for passwordless Docker through sudo.

```sh
export UE_ROOT="$work/engine" NIGHT_GAME_ROOT="$work/game" NIGHT_BUILD_JOBS=8
mkdir -p "$NIGHT_GAME_ROOT"
rsync -aR --exclude='.*' --exclude='Content/Forge/' PromptsNight.uproject Config Source Content Build/Windows "$NIGHT_GAME_ROOT/"
Tools/Windows/build.sh development
python3 -I Tools/Windows/check.py --development --engine "$UE_ROOT" --project "$NIGHT_GAME_ROOT" --output "$work/Builds"
Tools/Windows/build.sh shipping
python3 -I Tools/Windows/launcher.py "$work/PromptKnight.exe"
python3 -I Tools/Windows/check.py --engine "$UE_ROOT" --project "$NIGHT_GAME_ROOT" --output "$work/Builds" --launcher "$work/PromptKnight.exe" --signed-programs "$SIGNED_PROGRAMS"
```

The launcher build uses Go, llvm-rc and llvm-cvtres. Keep its bytes stable between differential updates. The Shipping check reads the staged containers, restricts the archive to redistributable runtime files, extracts into a path with spaces and runs the actual launcher with Direct3D through DXVK. Supply `--dxvk` if the Proton Hotfix libraries are elsewhere. This check uses the host GPU. A native Windows smoke test remains useful for driver, installer and publisher prompts.

Use `python3 -B Tools/Windows/test_lobby.py` to exercise the launch checks without a GPU. The initial launch and the patch rehearsal both open a real window in a private Xvfb session. They check that DXVK selected a hardware display mode and that the game still has its assets open ten seconds after acknowledgment. They reject a stale file list, an Unreal crash report or a failure to present the test window. A receipt alone can arrive before the display driver fails. For windowed results, see the [Proton tests](Performance.md#switching-between-windows-apps).

On the 0.7.9 builder, the old container could acknowledge a window and then quit with a D3D11 viewport error. DXVK reported `Failed to query present modes`. Enabling the NVIDIA container runtime’s `display` capability fixed presentation in the isolated desktop. The [0.7.9 launch report](../Proof/Validation/Online/Windows079.json) covers a clean ZIP extraction and all three signed upgrades. Its update times end when the previous launcher completes the swap. The ten-second observation follows that measurement.

For multiplayer QA use `Server/ops/playtest.py --windows-stage PATH --windows-client 0` and repeat with slot 1 for the guest. Use the Development Windows stage and two private QA accounts. The [initial QA record](../Proof/Validation/Online/Windows076.json) covers both roles. The scripted match forces eliminations to test revives, ambulance returns and placement.

## Release

For a multiplayer protocol change, [prepare the ZIP privately and publish the three platforms together](Updates.md#coordinated-multiplayer-releases). The independent publish command below is for compatible changes.

Copy the ZIP, corresponding .sha256 and .json launch receipt to `Builds/` on the release machine. Stage with `Server/ops/publish.py stage --platform windows` using the project Python. Publish with `publish --platform windows --staged-version VERSION`. Keep the original archives in the private release store for binary deltas. Verify with `verify --platform windows --staged-version VERSION`. The public endpoint is [the Windows download](https://promptknight.fun/download/windows).

### Test the signed Windows patch

Place both verified release ZIPs and their checksum sidecars in a private directory on the Linux builder. Compile the test executable from the Server folder on the build machine and transfer it with the signed patch and its JSON sidecar. Run the second command from the project root on the builder.

```sh
GOOS=windows GOARCH=amd64 CGO_ENABLED=0 go test -c ./cmd/pkupdate -o "$VERIFIER"
python3 -B Tools/Windows/update.py "$ARCHIVES" "$PATCH" "$VERIFIER"
```

The network-isolated Wine test uses the original launcher and signed update. It rehearses a failed start on a copy, then checks the exit handshake, real Shipping lobby receipt, archive equality, backup cleanup and a second check that the game is still running at least ten seconds after the update finishes. The cache is filled offline. Verify the public download separately with the release publisher.
