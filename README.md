# iAuth — Apple Account, iCloud & App Store Compatibility (HAKIOS-Pixel8 & iDroid)

Fork of [`tiann/iauth`](https://github.com/tiann/iauth) adapted for **HAKIOS-Pixel8** (`iPhone16,1`, `iOS 26.6.2` / `23G90`, rootless `/var/jb`) while preserving compatibility with **iDroid** (`iOS 27.2.1` on arm64 Android).

`dev.idroid.ext.appleauth` is an add-on `.deb` package providing standalone Apple Account, iCloud (with 2FA), and App Store support directly on device—with no tethered Mac required.

**Upstream guides and troubleshooting (iDroid):** [iauth.cc](https://iauth.cc/) · [中文教程](https://iauth.cc/zh/)

---

## HAKIOS-Pixel8 Fork Changes

In addition to upstream iAuth features below, this fork adds:

- **iOS 26.0+ & `pacstrip` Build Support**: Defaults `IOS_MIN_VER` to `26.0` on SDK 26+ and supports optional `PACSTRIP` rewriting on `arm64e` outputs for non-PAC kernels (while keeping `idroid-nacd` and `idroid-fairplayd` pure `arm64`).
- **Native iPhone ADI & Dynamic Client Info**: Upgrades `apple-auth` to `v0.1.6` with `ProfilePlatform::iphone` and dynamic `hw.machine` / `SystemVersion` reporting.
- **HAKIOS Boot Persistence**: Installs `hakios-iauth-boot.sh` in the rootless `iphoneos-arm64` package and wires it into `/var/jb/prep.sh` via `DEBIAN/postinst` / `DEBIAN/prerm` so all three LaunchDaemons start and `tweakset` refreshes on every boot.
- **HAKIOS Hook Compatibility**: Sets `Mode = Any` in `AuthCompat.plist` for `libhakios-tweaks.dylib` and uses `syscall(SYS_connect, ...)` in `accountsd` / `jetpackassetd` to bypass `libhakios-store.dylib`'s `connect()` interposition loop.
- **App Store Sign-In & Configurator Fallback**: Defaults `auth_native_mode` to `fast` (iOS UA on `/auth/v1/native/fast`) and adds `buylite.itunes.apple.com/buy/v1/confirmBuy` + `fail=2071` Configurator fallback handling.
- **Persistent Storage for Decrypted Apps (`v0.7.0-hakios2`)**: After offline FairPlay decryption, `idroid-fairplayd` refreshes mismatched main `CodeDirectory` code-slot hashes in place (`src/codesign_refresh.h`) while keeping file size, `flags`, `TeamID`, special slots, XML/DER entitlements, requirements, pre-encryption table, and CMS blob intact. Verified on Pixel 8 (YouTube Music) with `CS_VALID=1`, working `csops` entitlements, Keychain persistence, swipe-away persistence, and reboot persistence under `var_apfs=1`.
- **SSH Deploy Script**: Adds `./deploy-hakios.sh` for building and installing over SSH on a Pixel 8.

---

## Features

- **Apple Account & iCloud Sign-In (with 2FA)**: Sign in to your Apple Account in **Settings** directly on the device, including two-factor authentication and standalone on-device iCloud qualification.
- **Clean Sign-Out**: Sign out from **Settings → Apple Account** cleanly without hanging on unavailable hardware services.
- **App Store Browsing & Search**: Browse the App Store, search apps, view app icons, ratings, and account entitlements.
- **App Purchase, Download & Installation**: Acquire and install free or purchased universal `.ipa` apps directly from the App Store, including an automatic Apple Configurator fallback for iOS-only apps opted out of Apple Silicon Mac.
- **Encrypted App Store Apps (opt-in)**: After importing your own FairPlay authorization (`.fpauth` from an Apple Silicon Mac, or a 16-byte iPhone credential), `idroid-fairplayd` decrypts App Store IPAs offline and hands the decrypted IPA to the normal install path. Without an authorization, encrypted apps still install but cannot launch.
- **iAuth app**: A home-screen app with a built-in local file browser (auto-detects `.fpauth` and 16-byte credentials under **On My iPhone**, **iAuth Documents**, **iDroidShare**, **Downloads**, and the bootstrap's `/tmp`, plus manual path input and "Open in iAuth" from Files), status view, and erase button. No command line or root needed.
- **Standalone & Privacy-Minded**:
  - Works completely on device after initial setup—no Mac relay needed.
  - Bundles **zero** Apple binaries (required macOS `AppleAccount` components are fetched on demand directly from Apple's official CDN and SHA-256 verified on device).
  - Never logs account emails, passwords, raw cookies, or auth tokens.

### Known Limitations

- **Launching encrypted App Store apps (`cryptid=1`)**: Requires an authorization for the **same Apple Account** that downloaded the app. Import a `.fpauth` exported from an Apple Silicon Mac or a 16-byte credential from a jailbroken iPhone (see [Enable encrypted App Store apps](#3-enable-encrypted-app-store-apps-optional)); iDroid cannot generate these by itself. Without one, encrypted apps install but cannot be launched. Unencrypted IPAs (`cryptid=0`) launch normally.
- **iOS-Only Apps Opted Out of Apple Silicon Mac**: When Apple's Mac App Store endpoint rejects an iOS-only app (such as WeChat or Tiimo) with *"App Not Compatible"*, `AuthCompat.dylib` automatically falls back to `idroid-anisetted`'s Apple Configurator channel (`Configurator/2.21`). The Configurator session is bootstrapped automatically when signing in to the App Store (or via `POST http://127.0.0.1:6969/v1/configurator/auth` if Apple requires a 6-digit 2FA code).

---

## Requirements

### HAKIOS-Pixel8

- **HAKIOS-Pixel8** running `iOS 26.6.2` (`23G90`, `iPhone16,1`) with rootless `/var/jb` and `var_apfs=1` (for persistent `/private/var` and `/private/var/Keychains`).
- [ElleKit](https://github.com/owngoal-dev/ellekit) `>= 1.2` installed via **Sileo**.
- Internet access on the device (the first iCloud sign-in downloads ~55 MB from Apple's official CDN once to initialize on-device qualification and caches it locally).

### iDroid

- **iDroid** running `iOS 27.2.1` (`24B156`, `iPhone14,7`) on an arm64 Android device, version `0.13.0` or later (or beta `0.12.0-408`+). Earlier versions used Sileo and an environment that current iDroid no longer starts; see [After an iDroid update](https://iauth.cc/troubleshooting/#after-update).
- In iDroid's settings on the Android side (long-press the iDroid icon → **Settings** → **Device** → **Package environment**), a bootstrap installed with **Install Bootstrap…** and **Enable tweak injection** turned on. Without tweak injection the package installs but iOS never loads its hooks.
- [ElleKit](https://github.com/owngoal-dev/ellekit), which loads the hooks. `https://iauth.cc/` indexes the official upstream ElleKit builds (from `https://apt.owngoal.dev` for RootHide and `https://ellekit.space` for Rootless), so adding `https://iauth.cc/` in Irisin installs both together. If installing a `.deb` manually without the repo, add `https://apt.owngoal.dev` (RootHide) or `https://ellekit.space` (Rootless) in Irisin and install ElleKit first.
- Internet access on the device.

---

## Installation

### Option 1: HAKIOS-Pixel8 Release `.deb` (Recommended for Pixel 8)

1. Ensure **ElleKit (`>= 1.2`)** is installed in **Sileo**.
2. Download `dev.idroid.ext.appleauth_<version>_iphoneos-arm64.deb` (pre-built with `pacstrip`) from [this fork's GitHub Releases](https://github.com/BLightAdee/iauth/releases).
3. Install it in **Sileo** or as root via `dpkg -i` (`DEBIAN/postinst` registers `/var/jb/usr/libexec/hakios-iauth-boot.sh` in `/var/jb/prep.sh` and starts the daemons).
4. **Reboot** (or restart target auth/store daemons) so `AuthCompat.dylib` loads into system processes.

### Option 2: iDroid via Irisin or Upstream Releases

1. Open **Irisin** inside iDroid → **Repositories** → **`+`** and add:
   ```text
   https://iauth.cc/
   ```
   *(Or download the `.deb` for your bootstrap from [upstream `tiann/iauth` Releases](https://github.com/tiann/iauth/releases) — `iphoneos-arm64e.deb` for RootHide, `iphoneos-arm64.deb` for Rootless — and open it in Irisin or `dpkg -i` after installing ElleKit.)*
2. Search for **iDroid Apple Auth** (`dev.idroid.ext.appleauth`) and tap **Install**, then **Execute** in the queue.
3. **Restart iDroid** (iDroid settings → **Shut down all instances**, then open it again) so the background services and compatibility hooks start cleanly.

### Option 3: Build from Source & Deploy

Requires macOS with Xcode iOS SDK, `cmake`, `git`, `curl`, `python3` (plus `adb` for iDroid or `pacstrip` + SSH for HAKIOS-Pixel8):

```sh
# HAKIOS-Pixel8: compile pacstrip from HAKIOS-Pixel8/hakios/arch/arm64/tools/pacstrip.c, then:
PACSTRIP=/path/to/pacstrip HAKIOS_HOST=<pixel8-ip> ./deploy-hakios.sh --build --restart-daemons

# Build both .deb packages (automatically fetches verified dependencies)
./build.sh

# iDroid: build and deploy via adb (ElleKit must already be installed)
ANDROID_SERIAL=<device-serial> ./deploy.sh --build
```

The built packages are output to `out/dev.idroid.ext.appleauth_<version>_iphoneos-{arm64,arm64e}.deb`.

---

## How to Use

### 1. Sign In to Your Apple Account & iCloud

1. Restart iDroid after installation and open **Settings**.
2. Tap **Sign in to your iPhone** and enter your Apple Account **email address** and password (avoid using a phone number as the username, which can fail with *"Verification Failed"*).
3. Complete the **Two-Factor Authentication (2FA)** prompt when asked.
4. **First-time iCloud login note**: On the very first iCloud sign-in, the on-device qualification service automatically downloads and caches ~55 MB from Apple's official CDN (typically ~30 seconds). Subsequent sign-ins use the local cache and complete in under a second.

### 2. Browse & Install Apps from the App Store

1. Open the **App Store** (either while signed in or after signing in through App Store account settings).
2. Browse, search, and tap **Get** / **Install** on supported apps.
3. Enter your Apple Account password when prompted to authorize the download.

### 3. Enable Encrypted App Store Apps (Optional)

App Store IPAs are FairPlay-encrypted (`cryptid=1`) even when Apple delivers them with `dp=0`. To run them, import an authorization **for the Apple Account that owns the apps**:

1. Get one of these on a real Apple device signed in to the same Apple Account:
   - **Apple Silicon Mac**: Install at least one iPhone/iPad app from the Mac App Store, then export `authorization.fpauth` with [`WindySha/iOSStore`](https://github.com/WindySha/iOSStore)'s `ipadownload-fpauth` tool or `ipatool-rs fairplay-export-auth`. This is the portable `IPATFPA1` `.fpauth` format (the Mac's hardware binding + `SC Info.sidb`).
   - **Jailbroken iPhone**: Use `ipadecrypt` to export a 16-byte credential (or copy an existing `~/.ipadecrypt/credentials/*.bin`); the file is exactly 16 bytes.
2. Transfer the file into iDroid—for example into **Files → On My iPhone** (via iDroid's Android↔iOS file bridge or Safari Downloads), **Files → On My iPhone → iAuth** (`iAuth`'s `Documents` folder), `/var/mobile/Media/iDroidShare`, or the bootstrap's `/tmp`.
3. Open the **iAuth** app on the Home Screen and tap **选择授权文件…**:
   - The built-in local file browser automatically scans and lists `.fpauth` (`IPATFPA1`) and 16-byte credential files under **已发现的授权文件** for one-tap import.
   - You can also browse local directories (**我的 iPhone** / **iAuth 文稿** / **iDroid 共享目录** / **下载** / **越狱环境临时目录**), use **手动输入文件路径…**, or tap a `.fpauth` file directly in **Files** and open it in **iAuth**.
   - Confirm the status card shows **授权已导入**. Use **清除授权** to remove the imported authorization at any time.
   - CLI fallback (inside a guest shell): `idroid-fairplayd import /path/to/authorization.fpauth --replace`, then confirm `idroid-fairplayd status` reports `available=yes`.
4. Download or reinstall the app from the **App Store**. `AuthCompat.dylib` asks `idroid-fairplayd` to download the CDN IPA, inject store `SC_Info/*.sinf` when absent, decrypt encrypted Mach-O pages offline, and refresh mismatched main `CodeDirectory` code-slot hashes in place (preserving original Apple entitlements and `CS_VALID`), then points `appstored` at the decrypted local IPA while `AuthCompat.dylib` in `installd` verifies only those freshly decrypted executable SHA-256 digests. Any encrypted app installed before importing an authorization—or before upgrading to `v0.7.0-hakios2`—must be deleted and reinstalled so it gets valid `CodeDirectory` hashes for persistent storage.

Both files are account-level secrets. Do not share them. Use **清除授权** in the app (or `idroid-fairplayd erase`) when finished. The package contains neither. Decryption happens entirely offline: no Mac or iPhone is needed after the one-time export. See [docs/compatibility.md](docs/compatibility.md#5-offline-fairplay-decryption-opt-in-user-imported-authorization) for the mechanism and limits.

### 4. Sign Out

Open **Settings → [Your Name] → Sign Out** as usual.

### 5. Optional: Change Default Signed-Out Storefront

When signed out of the App Store, the default storefront is `143465-19,29`. To use a different storefront code, write it to `/var/db/idroid-auth/storefront.txt` in the bootstrap (see [paths](#troubleshooting--uninstall); for example, `143441-1,29` for the US storefront) and relaunch the App Store.

---

## Troubleshooting & Uninstall

The paths below are inside the bootstrap. On **RootHide** a terminal in the iOS guest uses them as they are; on **Rootless** put `/var/jb` in front.

- **Check service logs** (all logs rotate at 512 KB and contain no PII):
  - `/tmp/anisetted.log` — Apple Account & App Store signing daemon
  - `/tmp/nacd.log` — On-device iCloud qualification daemon
  - `/tmp/fairplayd.log` — Offline FairPlay decryption daemon
  - `/tmp/auth-compat.log` — Compatibility layer trace log
- **Run built-in self-test**: Create `/tmp/.run-auth-selftest` before booting iDroid; after startup, inspect `/tmp/auth-selftest.log`.
- **Reset local auth state**: Remove files under `/var/db/idroid-auth/` and restart iDroid to reprovision a fresh device identity.
- **Uninstall**: Remove `dev.idroid.ext.appleauth` via **Irisin** or `dpkg -r dev.idroid.ext.appleauth`, then restart iDroid.

---

## Technical Documentation

For architecture diagrams, internal compatibility mechanisms, local HTTP daemon APIs, build details, and developer notes, see `docs/`:

- [Architecture & Components](docs/architecture.md)
- [How Compatibility Works & Known Boundaries](docs/compatibility.md)
- [Local Daemon HTTP APIs, Runtime State & Diagnostics](docs/daemons-and-runtime.md)
- [Building & Deploying](docs/building-and-deploying.md)

For AI coding agents working in this repository, see [AGENTS.md](AGENTS.md).

---

## Credits

iAuth is built for [iDroid](https://github.com/tiann/iDroid) and links these open-source projects:

- [iOSStore](https://github.com/WindySha/iOSStore) by WindySha (MIT): on-device iCloud qualification (NAC) and the offline FairPlay decryption engine
- [apple-auth](https://github.com/apple-auth/apple-auth) (MIT): Anisette provisioning and Apple Account / App Store request signing
- [Unicorn](https://github.com/unicorn-engine/unicorn) (GPL-2.0-or-later): ARM64 CPU emulation for on-device NAC
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) (Apache-2.0): cryptography

iOSStore's FairPlay support in turn builds on work from [ipatool-rs](https://github.com/everettjf/ipatool-rs), [ipatool](https://github.com/majd/ipatool), [UnfairPlay](https://github.com/DrWhax/unfairplay), [ipadecrypt](https://github.com/londek/ipadecrypt), and [fairplay-decrypt](https://github.com/EthanArbuckle/fairplay-decrypt). ipatool-rs and ipadecrypt can also export the authorization files that iAuth imports.

Thanks to all of their authors and contributors.

---

## License

Licensed under [GPL-3.0-or-later](LICENSE). See [docs/architecture.md](docs/architecture.md#repository--license-hygiene) for third-party dependency licenses and repository hygiene details.
