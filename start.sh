#!/usr/bin/env bash
# One-step launcher for Linux / WSL: installs what is missing, builds, and starts ticketd.
cd "$(dirname "$0")" || exit 1
PORT="${PORT:-8080}"

echo "== Kolkata Theatre Tickets =="

# 1. Install the three libraries and the compiler if any are missing (asks for your password once).
need=()
for p in build-essential libmicrohttpd-dev libsqlite3-dev libssl-dev; do
  dpkg -s "$p" >/dev/null 2>&1 || need+=("$p")
done
if [ "${#need[@]}" -gt 0 ]; then
  echo "Installing required software: ${need[*]}"
  echo "(Linux will ask for your password. Nothing shows while you type it. That is normal.)"
  sudo apt-get update && sudo apt-get install -y "${need[@]}" || { echo "Install failed. See the README, Troubleshooting."; exit 1; }
fi

# 2. Build.
echo "Building..."
make -s || { echo "Build failed. See the README, Troubleshooting."; exit 1; }

# 3. Is something already using the port?
if (exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null; then
  echo "Port $PORT is already in use (is ticketd already running?)."
  echo "Close the other window, or run:  PORT=9000 ./start.sh"
  exit 1
fi

echo
echo "Starting the site at  http://localhost:$PORT"
echo "Admin page:           http://localhost:$PORT/admin/"
echo "First time only: the ADMIN PASSWORD is printed below. Copy it now, it is shown once."
echo "Press Ctrl+C in this window to stop."
echo

# 4. Open the browser a moment after the server is up (skip with NO_BROWSER=1).
if [ -z "$NO_BROWSER" ]; then
  ( sleep 2
    if command -v explorer.exe >/dev/null 2>&1; then explorer.exe "http://localhost:$PORT" >/dev/null 2>&1
    elif command -v xdg-open >/dev/null 2>&1; then xdg-open "http://localhost:$PORT" >/dev/null 2>&1
    fi ) &
fi

PORT="$PORT" exec ./ticketd
