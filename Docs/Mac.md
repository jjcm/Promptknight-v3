# Signing PromptKnight for direct Mac downloads

Players receive a ZIP with an Apple silicon app. A local build can boot on the developer’s Mac even when Gatekeeper refuses the download elsewhere. For public distribution use a Developer ID Application certificate, Apple notarization and a stapled ticket.

## Set up once

1. Join the [Apple Developer Program](https://developer.apple.com/programs/) or use your existing team. Add the Apple Account under **Xcode → Settings → Apple Accounts** and select the team.
2. If the team already signs from another Mac, securely transfer its Developer ID Application identity including the private key into the login keychain. Otherwise the Account Holder can use **Manage Certificates → + → Developer ID Application** or [Apple’s certificate portal](https://developer.apple.com/help/account/certificates/create-developer-id-certificates/).
3. Run `xcrun notarytool store-credentials PromptKnight`. Follow the interactive prompts for the Apple Account, team ID and an [app-specific password](https://support.apple.com/en-us/102654). An existing App Store Connect API key profile also works. Keep passwords, signing keys and credentials in Keychain or the team’s private credential store.
4. Run `.venv/bin/python Tools/sign_mac.py doctor`. It counts Apple Development identities for local testing separately from Developer ID Application identities for direct download. An Apple Development identity alone cannot sign a public release. Pass `--team` to choose a team when needed. A profile with a different name can be selected with `--profile`.

## Build and rehearse locally

Install Go 1.26.5 or newer to package the [desktop updater](Updates.md). Test the helper before publishing with a Developer ID signature.

```sh
bash Tools/ue.sh shipping
bash Tools/archive.sh Shipping
.venv/bin/python Tools/sign_mac.py rehearse
```

The archive step removes the debugger entitlement from Shipping. The rehearsal signs the embedded libraries and then the app on a disposable copy. It verifies the resulting code without submitting anything. Keep the build’s original bundle identifier so existing installations can find their saved data.

## Sign and notarize

Choose a version higher than the last published Mac release. Review the Shipping build before submitting. This step sends the game ZIP to Apple for automated checks.

```sh
.venv/bin/python Tools/sign_mac.py submit
.venv/bin/python Tools/sign_mac.py verify
```

The [signing tool](../Tools/sign_mac.py) signs each Mach-O library with the selected team, signs the outer app with hardened runtime and a secure timestamp, then submits a ZIP with the named Keychain profile. The signed app and submission receipt stay in the ignored `Builds/DeveloperID/` directory. Run `resume` in place of `submit` if the wait is interrupted. The tool staples the accepted ticket and checks it with Apple’s command-line tools. If Apple returns an invalid result, review the local log, correct the issue and move the old submission directory aside before the next build.

See Apple’s [code signing instructions](https://developer.apple.com/documentation/xcode/creating-distribution-signed-code-for-the-mac) and [notarization workflow](https://developer.apple.com/documentation/security/customizing-the-notarization-workflow).

## Test the signed game and distribute

```sh
.venv/bin/python Tools/check_app.py --developer-id --assets --publish --upgrade-from 0.7.0
.venv/bin/python Server/ops/publish.py stage --developer-id
.venv/bin/python Server/ops/publish.py publish --developer-id
```

Use the previous tested version for the upgrade fixture. The staging command expands the archive, verifies the executable against the playtest receipt, checks the signing chain and verifies the stapled ticket again. The website reads the verified signing status from the release. To check the deployed download, run `.venv/bin/python Server/ops/publish.py verify --developer-id`.

For an internal preview, omit the submission steps and `--developer-id` from all three commands. This selects the locally signed app. The website warns players that macOS may block it.
