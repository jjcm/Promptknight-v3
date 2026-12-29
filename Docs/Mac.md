# Signing PromptKnight for direct Mac downloads

Players receive a ZIP with an Apple silicon app. A local build can boot on the developer’s Mac even when Gatekeeper refuses the download elsewhere. For public distribution use a Developer ID Application certificate, Apple notarization and a stapled ticket.

## Game sign-in at launch

The item **PromptKnight game session** stores the scoped browser link token in the player's default file-based keychain. It has no role in release signing or notarization. An older build may have created the item under a different signing identity. Starting in 0.7.5, a locked keychain or an item requiring approval leaves the game in the guest lobby. A new browser sign-in uses a fresh item and leaves the old access rules in place. The game stores only a slot number in preferences. Explicit sign-out disables automatic restoration even if Keychain cannot erase the item.

Run the isolated [session tests](../Tools/check_session.mm) on macOS. They create two disposable keychains with synthetic data and remove them on exit. The tests exercise an item requiring confirmation, an accessible older token, a locked keychain, subsequent sign-in, sign-out and restoration of the original interaction setting. The packaged offscreen tests use a temporary guest profile, so run both checks.

```sh
mkdir -p Saved/Tests
xcrun clang++ -std=c++20 -fobjc-arc -Wall -Wextra -Werror Tools/check_session.mm \
  -framework Foundation -framework Security -o Saved/Tests/PromptKnightSessionTest
Saved/Tests/PromptKnightSessionTest
```

## Set up once

1. Join the [Apple Developer Program](https://developer.apple.com/programs/) or use your existing team. Add the Apple Account under **Xcode → Settings → Apple Accounts** and select the team.
2. If the team already signs from another Mac, securely transfer its Developer ID Application identity including the private key into the login keychain. Otherwise the Account Holder can use **Manage Certificates → + → Developer ID Application** or [Apple’s certificate portal](https://developer.apple.com/help/account/certificates/create-developer-id-certificates/).
3. Run `xcrun notarytool store-credentials PromptKnight`. Follow the interactive prompts for the Apple Account, team ID and an [app-specific password](https://support.apple.com/en-us/102654). An existing App Store Connect API key profile also works. Keep passwords, signing keys and credentials in Keychain or the team’s private credential store.
4. Run `.venv/bin/python Tools/sign_mac.py doctor --check-profile`. This reads certificate types and authenticates with Apple without submitting a build or printing previous submissions. Use `--team` or `--profile` to select a particular team or profile. Omit `--check-profile` for an offline check.

Look for one **Developer ID Application** identity and an authenticated profile. [Apple Distribution](https://developer.apple.com/help/account/certificates/certificates-overview/) covers App Store Connect. Apple Development covers local testing. Keep both if you use those workflows.

If the team uses a dedicated signing keychain, pass `--keychain "$HOME/Library/Keychains/PromptKnight Signing.keychain-db"` to `doctor`, `probe` and `submit`. This selects that file for key lookup without changing the default keychain. The notarization profile stays in its original keychain. A password prompt from `codesign` names the local keychain whose key it needs. Use the password of that keychain in the macOS dialog. Apple’s [signing guide](https://developer.apple.com/forums/thread/712005) explains the difference between one-time and persistent approval.

The Mac can relock the signing keychain when the screen sleeps. A valid certificate may still appear in the identity list. Run `doctor` with `--keychain` to read the lock state before starting another build. If it reports `locked`, unlock the Mac and run the command below from an interactive desktop. The password goes directly into the macOS dialog. Then run the checks again. The login keychain and notarization profile stay in place.

```sh
security unlock-keychain -u "$HOME/Library/Keychains/PromptKnight Signing.keychain-db"
```

## Build and rehearse locally

Install Go 1.26.5 or newer to package the [desktop updater](Updates.md). Test the helper before publishing with a Developer ID signature.

```sh
bash Tools/ue.sh shipping
bash Tools/archive.sh Shipping
.venv/bin/python Tools/sign_mac.py rehearse
```

The archive step removes the debugger entitlement from Shipping. The rehearsal signs the embedded libraries and then the app on a disposable copy. It verifies the resulting code without submitting anything. Keep the build’s original bundle identifier so existing installations can find their saved data.

To keep your previous game installed while testing a release, pass `--candidate` to `archive.sh Shipping`, `check_app.py` and the `rehearse`, `probe` and `submit` commands in `sign_mac.py`. After submission, `verify` and `resume` always use the copy in `Builds/DeveloperID`.

## Verify the distribution key

Run `.venv/bin/python Tools/sign_mac.py probe` to sign a temporary copy with the Developer ID Application key. This requests secure timestamps, verifies the hardened runtime and the team on the game, updater and every library, then discards the copy. It leaves the playtest build in place and sends no ZIP to Apple.

## Sign and notarize

Choose a version higher than the last published Mac release. Review the Shipping build before submitting. This step sends the game ZIP to Apple for automated checks.

```sh
.venv/bin/python Tools/sign_mac.py submit
.venv/bin/python Tools/sign_mac.py verify
```

The [signing tool](../Tools/sign_mac.py) signs each Mach-O library with the selected team, signs the outer app with hardened runtime and a secure timestamp, then submits a ZIP with the named Keychain profile. The signed app and submission receipt stay in the ignored `Builds/DeveloperID/` directory. Run `resume` in place of `submit` if the wait is interrupted. The tool staples the accepted ticket and checks it with Apple’s command-line tools. If Apple returns an invalid result, review the local log, correct the issue and move the old submission directory aside before the next build.

See Apple’s [code signing instructions](https://developer.apple.com/documentation/xcode/creating-distribution-signed-code-for-the-mac) and [notarization workflow](https://developer.apple.com/documentation/security/customizing-the-notarization-workflow).

## Test the signed game and distribute

For a multiplayer protocol change, run the first two commands, then [publish the three platforms together](Updates.md#coordinated-multiplayer-releases). The last command publishes a compatible Mac-only update.

```sh
.venv/bin/python Tools/check_app.py --developer-id --assets --publish --upgrade-from 0.7.0
.venv/bin/python Server/ops/publish.py stage --developer-id
.venv/bin/python Server/ops/publish.py publish --developer-id
```

Use the previous tested version for the upgrade fixture. The staging command expands the archive, verifies the executable against the playtest receipt, checks the signing chain and verifies the stapled ticket again. The website reads the verified signing status from the release. To check the deployed download, run `.venv/bin/python Server/ops/publish.py verify --developer-id`.

For an internal preview, omit the submission steps and `--developer-id` from all three commands. This selects the locally signed app. The website warns players that macOS may block it.
