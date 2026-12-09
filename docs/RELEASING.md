# Releasing DasSim

DasSim ships as a signed, notarised `DasSim.app` on GitHub Releases, installed
through a personal Homebrew tap:

```bash
brew tap probaldas/tap
brew trust probaldas/tap
brew install --cask dassim
```

Everything here is free. GitHub Actions and the tap cost nothing, and
notarisation uses the Apple Developer account that already exists.

## How the pieces fit

| Piece | Where | What it does |
|---|---|---|
| `release.yml` | this repo | On a `v*` tag: builds the app, signs, notarises, staples, zips, renders the cask, makes a **draft** release |
| `tap.yml` | this repo | When the draft is published: copies `dassim.rb` into the tap |
| `dassim.rb.tmpl` | `packaging/homebrew/` | The cask, with `@@VERSION@@` and `@@SHA256@@` filled in by `release.yml` |
| `probaldas/homebrew-tap` | its own public repo | Holds `Casks/dassim.rb`. Homebrew finds it by the `homebrew-` prefix |

A cask is Homebrew's recipe for a ready-built Mac app: where to download it,
its checksum, and which `.app` to copy into `/Applications` (or
`~/Applications` with `--appdir=~/Applications`).

## One-time setup

### 1. Developer ID certificate (Probal's own team, `LR25LTTCCK`)

DasSim is signed with Probal's account, not the DevQuiver one.

The existing `Developer ID Application: Probal Kumar Das (LR25LTTCCK)`
certificate was issued by Apple's G1 intermediate and **stops signing on
1 Feb 2027**. Make a new one now so releases don't break then:

1. developer.apple.com → Certificates → **+** → *Developer ID Application* →
   choose the **G2 Sub-CA** (valid to 2031).
2. Make the CSR in Keychain Access (Certificate Assistant → Request a
   Certificate From a Certificate Authority → Saved to disk), upload it,
   download the `.cer`, double-click to install.
3. In Keychain Access, find the new certificate under *My Certificates*,
   right-click → Export → `.p12`, with a strong password.
4. If two certificates end up with the same name, `codesign --sign "<name>"`
   becomes ambiguous. Remove the old one once the new one signs.

### 2. App-specific password

account.apple.com → Sign-In and Security → App-Specific Passwords → generate
one called "DasSim notarisation". This is what `notarytool` uses. Never use
the account password.

### 3. Repository secrets

From the DasSim folder (with `gh` signed in):

```bash
base64 -i DeveloperID.p12 | gh secret set APPLE_CERTIFICATE
gh secret set APPLE_CERTIFICATE_PASSWORD      # the .p12 export password
gh secret set APPLE_SIGNING_IDENTITY --body "Developer ID Application: Probal Kumar Das (LR25LTTCCK)"
gh secret set APPLE_ID                        # the Apple ID email of the account
gh secret set APPLE_PASSWORD                  # the app-specific password
gh secret set APPLE_TEAM_ID --body "LR25LTTCCK"
```

Delete the `.p12` from disk afterwards; it stays in the keychain.

### 4. The tap (only at public launch)

1. Make `probaldas/das-sim` public. Homebrew can't download from a private repo.
2. Create the public repo `probaldas/homebrew-tap` with an empty `Casks/` folder.
3. Create a fine-grained token with *Contents: read and write* on
   `homebrew-tap` only, and save it: `gh secret set TAP_GITHUB_TOKEN`.

## Cutting a release

1. `git tag v1.0.0 && git push origin v1.0.0`
2. Wait for **Release** to finish (it fails if notarisation or Gatekeeper's
   check fails, so green means the download opens).
3. Download the zip from the draft, open it on a Mac, check it launches.
4. Publish the draft. **Update Homebrew tap** commits the new cask.
5. Check: `brew update && brew upgrade --cask dassim`.

A test build without a tag: Actions → Release → *Run workflow*, with a
version like `0.0.1-test`. Delete the draft and its tag afterwards.

## Things learned from DevQuiver

- **The first notarisation on an account can take hours to a day.** Apple
  holds first submissions for review. Don't wait it out on a macOS runner
  (10x minutes while private): cancel the run, watch it locally with
  `xcrun notarytool wait <id> --apple-id … --team-id LR25LTTCCK`, then rerun.
  After that, submissions take seconds.
- **Verify the actual download, not the run.** A green pipeline once shipped
  a file Gatekeeper rejected. `release.yml` now runs `stapler validate` and
  `spctl` on the app, which fail on anything not notarised.
- Jobs are capped at 45 minutes so a stall can't eat the free minutes.

## While the repo is private

Only run a release by hand or on a tag. Private repos get 2,000 free Actions
minutes a month, and macOS minutes count 10x, so that's about 200 macOS
minutes, enough for roughly 15 release builds. Once the repo is public,
minutes are free and unlimited.
