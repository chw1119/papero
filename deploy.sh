#!/usr/bin/env bash
# One-shot provisioning + deploy for a fresh Ubuntu/Debian server.
#
# Run this *on the target server* (or pipe over your own SSH session):
#   git clone <repo> papero && cd papero && sudo ./deploy.sh
#
# It installs the build deps, compiles papero, and registers a systemd
# service that listens on $PORT (default 8080) and restarts on boot.
#
# Designed for low-spec boxes: a single static-ish binary + RocksDB on disk.
set -euo pipefail

PORT="${PORT:-8080}"
APP_DIR="$(cd "$(dirname "$0")" && pwd)"
SERVICE=papero

echo "==> Installing build dependencies"
apt-get update -qq
apt-get install -y -qq build-essential cmake librocksdb-dev libssl-dev zlib1g-dev

echo "==> Building (Release)"
cmake -S "$APP_DIR" -B "$APP_DIR/build" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$APP_DIR/build" -j"$(nproc)"

echo "==> Installing systemd service: $SERVICE (port $PORT)"
cat >/etc/systemd/system/${SERVICE}.service <<EOF
[Unit]
Description=papero — study papers like a game
After=network.target

[Service]
Type=simple
WorkingDirectory=${APP_DIR}
Environment=PORT=${PORT}
Environment=PAPERO_DB=${APP_DIR}/papero_data
Environment=PAPERO_CONTENT=${APP_DIR}/content/courses.json
Environment=PAPERO_PUBLIC=${APP_DIR}/public
ExecStart=${APP_DIR}/build/papero
Restart=always
RestartSec=2

[Install]
WantedBy=multi-user.target
EOF

systemctl daemon-reload
systemctl enable --now ${SERVICE}
sleep 1
systemctl --no-pager status ${SERVICE} | head -8 || true
echo "==> Done. Open http://<server-ip>:${PORT}"
