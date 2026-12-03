#!/bin/zsh
# Builds and signs "SCUF Nemesis Driver.app" with the embedded ScufDriver driver extension.
#
#   ./build-driver.sh <app profile> <dext profile> [--install]
#
#   app profile   macOS development profile for com.eamonbauman.scuf-nemesis-driver-installer
#                 (must include com.apple.developer.system-extension.install)
#   dext profile  macOS development profile for com.eamonbauman.scuf-nemesis-driver
#                 (must include the DriverKit, USB transport and HID device entitlements)
#   --install     copy the app to /Applications, where macOS requires it to be
#                 to activate the driver
set -euo pipefail
cd "${0:A:h}"

TEAM_ID="${TEAM_ID:-ML3YMTE3UC}"
IDENTITY="${IDENTITY:-Apple Development}"
APP_ID="com.eamonbauman.scuf-nemesis-driver-installer"
DEXT_ID="com.eamonbauman.scuf-nemesis-driver"

APP_PROFILE="${1:?usage: $0 <app profile> <dext profile> [--install]}"
DEXT_PROFILE="${2:?usage: $0 <app profile> <dext profile> [--install]}"
INSTALL="${3:-}"

# Entitlements file from the repo plus the identifiers the profile expects
make_entitlements() {
    local source="$1" bundle_id="$2" out="$3"
    cp "$source" "$out"
    plutil -insert com\\.apple\\.application-identifier -string "$TEAM_ID.$bundle_id" "$out"
    plutil -insert com\\.apple\\.developer\\.team-identifier -string "$TEAM_ID" "$out"
}

xcodegen generate --quiet
# A fresh build number each time so macOS replaces the installed driver. Dexts
# need a kext-style version (major <= 9999, minor and revision <= 99), so use
# days since 2026-01-01 . hour . minute
DAYS=$(( ($(date +%s) - $(date -j -f %Y-%m-%d-%H%M%S 2026-01-01-000000 +%s)) / 86400 ))
BUILD_VERSION="$DAYS.$(date +%-H).$(date +%-M)"

xcodebuild -project ScufNemesis.xcodeproj -scheme ScufNemesis -configuration Release \
    -derivedDataPath build/DerivedData build -quiet \
    CURRENT_PROJECT_VERSION="$BUILD_VERSION"

APP="build/SCUF Nemesis Driver.app"
rm -rf "$APP"
cp -R "build/DerivedData/Build/Products/Release/SCUF Nemesis Driver.app" "$APP"
DEXT="$APP/Contents/Library/SystemExtensions/$DEXT_ID.dext"

# Inside out: the dext first, then the app that contains it
make_entitlements Driver/ScufDriver.entitlements "$DEXT_ID" build/dext.entitlements
cp "$DEXT_PROFILE" "$DEXT/embedded.provisionprofile"
codesign --force --sign "$IDENTITY" --entitlements build/dext.entitlements --options runtime "$DEXT"

make_entitlements App/ScufNemesis.entitlements "$APP_ID" build/app.entitlements
cp "$APP_PROFILE" "$APP/Contents/embedded.provisionprofile"
codesign --force --sign "$IDENTITY" --entitlements build/app.entitlements --options runtime "$APP"

codesign --verify --deep --strict "$APP"
echo "Built and signed: $APP"

if [[ "$INSTALL" == "--install" ]]; then
    rm -rf "/Applications/SCUF Nemesis Driver.app"
    cp -R "$APP" /Applications/
    echo "Installed to /Applications. Open it and click Install."
fi
