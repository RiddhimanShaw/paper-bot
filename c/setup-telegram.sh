#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
printf 'Telegram bot token (hidden) > '
stty -echo
trap 'stty echo' EXIT HUP INT TERM
IFS= read -r token
stty echo
trap - EXIT HUP INT TERM
printf '\n' 
case "$token" in ''|*[!a-zA-Z0-9:_-]*) echo 'Invalid token format.' >&2; exit 1;; esac
printf 'Telegram chat ID (leave blank to look it up after sending /start) > '
IFS= read -r chat
if [ -z "$chat" ]; then
    chat=$(printf 'url = "https://api.telegram.org/bot%s/getUpdates"\n' "$token" |
        /usr/bin/curl -fsS --max-time 20 -K - |
        sed -nE 's/.*"chat":\{"id":(-?[0-9]+).*/\1/p')
    [ -n "$chat" ] || { echo 'No chat found. Send /start to your bot and retry.' >&2; exit 1; }
    echo "Found chat ID $chat"
fi
case "$token" in ''|*[!a-zA-Z0-9:_-]*) echo 'Invalid token format.' >&2; exit 1;; esac
case "$chat" in ''|*[!0-9-]*) echo 'Invalid chat ID format.' >&2; exit 1;; esac
if [ -e .env ]; then
    printf 'Replace existing .env? [y/N] > '
    IFS= read -r answer
    [ "$answer" = y ] || exit 1
fi
umask 077
printf 'TELEGRAM_ENABLED=1\nTELEGRAM_BOT_TOKEN=%s\nTELEGRAM_CHAT_ID=%s\n' "$token" "$chat" > .env
chmod 600 .env
echo 'Saved local Telegram settings in .env.'
