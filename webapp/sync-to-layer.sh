#!/usr/bin/env bash
# sync-to-layer.sh: build the dashboard and copy the web app into the Yocto layer.
#
# Usage (on the Mac, from any folder):
#   bash webapp/sync-to-layer.sh
#
# The bitbake container sees only pi-yocto/meta-home-iot, not webapp/.
# This script copies the backend files and the built frontend to
#   pi-yocto/meta-home-iot/recipes-apps/home-iot-web/files/app/
# git ignores that copy. Run this script before each image build that
# must contain web app changes. build.sh stops if the copy is missing.

set -euo pipefail

WEBAPP_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(dirname "$WEBAPP_DIR")"
DEST="$REPO_DIR/pi-yocto/meta-home-iot/recipes-apps/home-iot-web/files/app"

# Step 1: build the frontend. Node.js runs on the Mac only, never on Pi2.
cd "$WEBAPP_DIR/frontend"
if [ ! -d node_modules ]; then
    npm ci
fi
npm run build

# Step 2: copy the backend and the built frontend.
rm -rf "$DEST"
mkdir -p "$DEST/static"
cp "$WEBAPP_DIR"/backend/{app,config,database,mqtt_bridge,retention,serve}.py "$DEST/"
cp "$WEBAPP_DIR/backend/schema.sql" "$DEST/"
cp -R "$WEBAPP_DIR/frontend/dist/." "$DEST/static/"
echo "copied the web app to $DEST"
