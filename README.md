# SCUF Nemesis Driver for macOS

A DriverKit driver that makes the SCUF Nemesis Pro 8K (USB `1B1C:3A3F`) work
as a game controller on macOS, including in games run through
Obelisk such as Rocket League.

## How it works

The controller sends its gamepad input on USB interface 0, an Xbox 360-style
XInput interface (class `0xFF` / subclass `0x5D` / protocol `0x01`) that macOS
has no driver for. Its two HID interfaces only carry Corsair configuration
traffic.

`ScufDriver` claims interface 0, reads the 20-byte Xbox 360 input reports from
its interrupt IN endpoint, and publishes them as an **Xbox Series X|S
controller over Bluetooth LE** (`045E:0B13`). That identity matters: Obelisk's
input helper uses SDL 3, which only forwards controllers it already knows, and
SDL recognizes this one natively. SDL chooses its Bluetooth report parser from
the device's HID transport, which the driver sets to "Bluetooth Low Energy", so
the driver sends the 17-byte Bluetooth report layout (see
`Driver/GamepadReport.h`).

macOS loads the driver whenever the controller is connected; nothing else needs
to keep running.

Not supported yet: rumble. The controller won't appear under Game Controllers
in System Settings, which only lists controllers Apple's GameController
framework recognizes.

## Layout

- `Driver/`: the driver extension. `ScufDriver.cpp` handles USB and HID;
  `GamepadReport.h` holds the report descriptor and translation.
- `App/`: the installer app, which submits the driver to macOS.
- `Tests/`: host-side tests for the report translation.
- `tools/`: standalone scripts used to work out the controller's interfaces.
- `project.yml`: XcodeGen spec; `build-driver.sh` generates the Xcode project.

## Building

Requires Xcode, [XcodeGen](https://github.com/yonaskolb/XcodeGen)
(`brew install xcodegen`) and an Apple Developer account.

1. In Certificates, Identifiers & Profiles, create two macOS App IDs:
   - `com.eamonbauman.scuf-nemesis-driver` (the driver) with **DriverKit**,
     **DriverKit USB Transport** and **DriverKit Family HID Device**.
   - `com.eamonbauman.scuf-nemesis-driver-installer` (the installer) with
     **System Extension**.
2. Register your Mac as a device, using the Provisioning UDID from
   `system_profiler SPHardwareDataType | grep "Provisioning UDID"`.
3. Create a macOS App Development profile for each App ID and download both
   into the repo (`*.provisionprofile` is gitignored).
4. Build, sign and install to `/Applications`:

   ```
   ./build-driver.sh <installer profile> <driver profile> --install
   ```

   Without `--install`, the signed app is left in `build/`. Each build gets a
   new version number so macOS replaces the installed driver.

`TEAM_ID` and `IDENTITY` can be overridden as environment variables.

## Installing

1. Open **SCUF Nemesis Driver** from Applications and click **Install**.
2. Approve it in System Settings → General → Login Items & Extensions →
   Driver Extensions (the installer has a button that opens this page).
3. Unplug and replug the controller.

To check it's loaded:

```
systemextensionsctl list | grep scuf
hidutil list | grep 0xb13
```

To remove it, click **Uninstall** in the installer, then delete the app.

## Tests

```
mkdir -p build
clang++ -std=c++20 -I Driver Tests/GamepadReportTests.cpp -o build/tests && build/tests
```

## Diagnostics

`tools/` holds the scripts used to work out the controller's interfaces:

- `scuf-diagnostic.swift` polls the two vendor HID interfaces.
- `scuf-xinput.swift` reads and decodes raw reports from the XInput interface.
  It needs the interface unclaimed, so uninstall the driver first.

Run either with `swift tools/<name>.swift`.

The driver's own log messages are prefixed `ScufDriver:`. In zsh, use
`/usr/bin/log` rather than `log`, which is a shell builtin:

```
/usr/bin/log show --last 10m --predicate 'eventMessage CONTAINS "ScufDriver:"'
```

## Notes

I am not affiliated with SCUF, Corsair or Microsoft. Those products, and references to them in this code (including the Xbox controller identity the driver presents), remain property of their respective owners.

This has been created with assistance from Claude.

I claim no ownership of any 3rd party trademarks in this repository. My only goal is to get this good controller (Scuf Nemesis) working on my Mac.
