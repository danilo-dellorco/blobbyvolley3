# CI / CD

Two GitHub Actions workflows in `.github/workflows/`:

| Workflow | When | What |
|---|---|---|
| `ci.yml` | every push, every pull request | **Linux**: game, server and the ability tests, headless (`tools/build/build_linux.sh --debug --test`). **Android**: the TEST app (`blobby3-test.apk`, downloadable from the run's artifacts). **Windows**: game and server with MSVC (pull requests and `main` only). No secrets. |
| `release.yml` | a pushed tag `v<VERSION>` | checks the tag against `VERSION` and that it is on `main`, builds the Windows zip, then, **after your approval**, the APK signed with the release key, the GitHub release and `update/latest.json` on `main` (`tools/build/publish_release.ps1`): the games out there offer the update. |

## Releasing

1. Bump `VERSION` (and `appVersionCode` in `android/app/build.gradle.kts`), add the `v<version>` section to `assets/changelog_en.txt` (the release notes), push to `main`.
2. Tag and push the tag:
   ```bash
   git tag v3.9.1
   git push origin v3.9.1
   ```
3. In the run of **Release** (Actions tab), approve the `release` environment when it asks. The release and the manifest go out a few minutes later.

The local way (`build_android.ps1`, `build_windows.ps1 -Package`, `publish_release.ps1`) still works, unchanged.

## One-time setup: the release key

The APK must always be signed with the **same** key: Android refuses an update signed with another one, and the installed games could never update again. So the key lives in GitHub's encrypted secrets, in an environment that only the release workflow, on a `v*` tag, after your approval, can open.

### 1. The environment

GitHub → the repository → **Settings → Environments → New environment** → `release`:

- **Required reviewers**: yourself (each release waits for your click).
- **Deployment branches and tags**: *Selected branches and tags* → add a **tag** rule `v*`.
- Optionally **Prevent self-review** off (you are the only reviewer).

### 2. The secrets (in that environment, not at the repository level)

Encode the keystore (it never goes in the repository: `keystore/` and `*.jks` are git-ignored):

```bash
base64 -w0 blobby3-release.jks > keystore.b64          # Linux / WSL
```
```powershell
[Convert]::ToBase64String([IO.File]::ReadAllBytes("C:\path\blobby3-release.jks")) | Set-Content keystore.b64   # Windows
```

**Settings → Environments → release → Environment secrets → Add secret**:

| Secret | Value |
|---|---|
| `RELEASE_KEYSTORE_BASE64` | the content of `keystore.b64` |
| `RELEASE_STORE_PASSWORD` | the keystore's password |
| `RELEASE_KEY_ALIAS` | the key's alias (`blobby` if left out) |
| `RELEASE_KEY_PASSWORD` | the key's password (the keystore's if left out) |

Then delete `keystore.b64`. GitHub never shows a secret again and masks it in the logs.

### 3. The certificate check (a variable, not secret)

The fingerprint of the release certificate, so a release signed with any other key fails before it reaches anyone:

```bash
keytool -list -v -keystore blobby3-release.jks -alias blobby | grep SHA256
```

**Settings → Environments → release → Environment variables → Add variable** `RELEASE_CERT_SHA256` = that value (with or without the colons).

### How the workflow uses them

- The keystore is decoded into the runner's temporary folder (readable by its owner only) and removed at the end of the job, whatever happens.
- The passwords reach Gradle as environment variables (`BLOBBY_KEYSTORE`, `BLOBBY_STORE_PASSWORD`, `BLOBBY_KEY_ALIAS`, `BLOBBY_KEY_PASSWORD`, read in `android/app/build.gradle.kts`): no file with a password is written.
- `ci.yml` never sees the key: the TEST app is signed with the debug key. Pull requests from forks never get secrets either.

### Keep a backup

Keep the `.jks` and its passwords **offline too** (a password manager, an encrypted USB stick). The GitHub secret cannot be read back: if the only copy is there, the key is lost the day it is deleted.

If the game ever goes to the Play Store, turn on **Play App Signing**: Google keeps the app's key, and the CI signs with an *upload key* that can be replaced if it leaks.

### If the key leaks

Remove the secrets at once (Settings → Environments → release) and check the Actions history for releases you did not make. A leaked key cannot be revoked for sideloaded APKs: whoever has it can sign an update that installs over the game. That is why the key stays in the protected environment only, and why every release waits for your approval.
