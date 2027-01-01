# PromptKnight on Linux

## Play

Use a 64-bit x86 Linux desktop with glibc 2.28 or newer and a current
Vulkan driver. Save the
[archive](https://promptknight.fun/download/linux) and its matching
[SHA-256 file](https://promptknight.fun/download/linux.sha256) in an empty
directory. Open a terminal there as your regular user. Extract the archive
only if the checksum passes.

```sh
sha256sum -c PromptKnight-*-Linux-x86_64.tar.gz.sha256 &&
    tar -xzf PromptKnight-*-Linux-x86_64.tar.gz &&
    ./PromptKnight/PromptKnight.sh
```

Version 0.7.0 and later include [binary updates](Updates.md). Keep the extracted directory together. Extract a new version into an empty
directory to avoid mixing files. The game includes the engine runtime.
Start with `PromptKnight.sh` so the graphics driver can reuse shader pipelines on a fresh profile. The launcher creates the cache directory at `$XDG_CACHE_HOME` or `$HOME/.cache` if missing. Existing permissions are unchanged. A read-only cache does not prevent launch. See the [first-run measurements](Performance.md#first-launch-on-linux).

Starting with 0.7.9, switching away from a loaded, offline lobby lowers its frame limit to 15 FPS. Returning with **Alt+Tab** restores your chosen cap. The limit stays off during matches. See the [window focus tests](Performance.md#switching-windows-on-linux).

Choose **Island practice** to explore without opponents. For an online game,
choose **Multiplayer** and match the code in your browser. When your desktop provides an unlocked Secret Service keyring, the game can restore your sign-in across logins. Without it, the Linux session keyring can keep you signed in while you stay logged in to Linux. On systems that block both, the sign-in lasts until you quit.

**Settings → Show logs** opens the folder containing `PromptKnight-Crash.log`. Look for `keyring saved on desktop`, `keyring saved for Linux login` and `keyring restored`. A fresh OS login can report `keyring unavailable` after using the session fallback. See the [packaged client checks](../Proof/Validation/Online/Linux089.json) and [party controls](Play.md).

The [0.9.0 Linux checks](../Proof/Validation/Online/Linux090.json) cover a fresh start with software Vulkan, plus a match on NVIDIA hardware with a Windows guest in Wine. Both players saw the same result and returned to the same party. The [update checks](../Proof/Validation/Online/Updates090.json) include all eight archived Linux launchers back to 0.8.1.

## Build a native client

Start with a clean checkout on an x86-64 Linux host. Follow Epic’s
[Linux development quickstart](https://dev.epicgames.com/documentation/en-us/unreal-engine/linux-development-quickstart-for-unreal-engine)
to get the Linux Unreal Engine 5.9 installed build. Extract it onto an
executable filesystem that supports symbolic links. Set `UE_ROOT` to the
absolute path that contains the `Engine` directory. Use Python 3.11 or newer
and GNU tar. Install Go 1.26.5 or newer to build the desktop helper. If building on a separate host, use `python3 Tools/build_update.py linux /path/to/PromptKnightUpdate` there and point `PK_LINUX_UPDATER` at the matching Linux executable on the packaging host.

```sh
export UE_ROOT="$HOME/UE_5.9"
python3 Tools/test_linux.py
bash Tools/linux.sh shipping
bash Tools/linux.sh release
```

The first build compiles the project editor and Shipping game, cooks the
Entry map and game content, and stages the Vulkan client under
`Saved/StagedBuilds/Linux`. Set `NIGHT_BUILD_JOBS` to change the default of
four parallel compiler jobs. Cooking runs without rendering.

The release step checks the Shipping ELF architecture, runtime manifest,
loose credits and cursors, UnrealPak and IoStore contents, CA bundle and
cooked project version. It extracts a temporary archive and starts the
included launcher offscreen with a fresh profile. It checks the starting
character, trial roster, cache directory and open game containers, then stops only the test
process. Test logs are under `Saved/Tests/Linux`.

After a successful launch, `Builds/` contains the versioned
`PromptKnight-<version>-Linux-x86_64.tar.gz`, its `.sha256` checksum and
a `.json` test report. Existing releases are preserved. Only the archive
and its checksum are player downloads.

For a host with no available graphics device, `python3 Tools/check_linux.py
--null-rhi` checks startup without rendering and produces no release.
To render using Mesa’s software Vulkan driver, use
`python3 Tools/check_linux.py --software-vulkan /usr/share/vulkan/icd.d/lvp_icd.json`.
Adjust the ICD path for your distribution. The report records this choice.
Before distribution, also check the visible lobby, Island practice, input
and audio on the desktop hardware you intend to support.
