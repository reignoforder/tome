#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Multiplayer end-to-end test: two instances of the game, a host and a
# client, play a LAN game with the sync-test mod (required by every player),
# and tome.log of each is checked for the handshake (docs/architecture.md,
# "Multiplayer handshake"):
#
#   lobby   the client joins with another version of sync-test: both sides
#           say so, and the host's Start is refused; the client's mod is
#           then put right (a live reload), both say they match, and Start
#           goes through;
#   game    each side sends its set and finds every player's the same; the
#           game locks the required mods: the host turns sync-test off, it
#           keeps running until the host leaves the game, and then stops;
#   replay  the host watches the game's replay without sync-test: Tome says
#           it was recorded with other required mods.
#
# Usage: tools/e2e-multiplayer.sh [build-dir]   (make e2e runs it after
# tools/e2e-test.sh; make e2e-multiplayer runs it alone)
#
# How (docs/architecture.md, "Testing with two instances"): two copies of
# war3.exe in one Wine prefix shut each other down, and both want LAN's
# port 6112. So the client has a Wine prefix of its own (<build>/test-env/
# wine-client), and each instance has its own network namespace, joined by a
# veth pair, all inside one unprivileged user namespace (unshare -rn): no
# root, no change to your network. The script runs itself again inside it,
# since only the process holding the namespaces can start programs in them.
# Every Wine command of the client runs in the client's namespace: Wine
# creates sockets in its wineserver, so a wineserver started elsewhere (even
# by winepath) would put the client's sockets next to the host's.
#
# Off screen only, each instance in an Xvfb of its own. Those start outside
# the namespaces: inside, Xvfb can't see your display's socket, takes :0
# and deletes /tmp/.X11-unix/X0 when it ends. Nothing in it is timed: the
# input waits for log lines and frames, like tools/e2e-test.sh. Needs
# unprivileged user namespaces, ip (iproute2) and nsenter; without them it
# says it's skipped.
#
# TEST_WIDTH / TEST_HEIGHT pick the window as in tools/test-env.sh, and the
# client's click on the game's row follows the UI's width, so a wide window
# works (800x450, 16:9, passes). At 1056x552 both games' windows land mostly
# off the Xvfb screen (E2E_SHOTS shows it) and the client's click misses: use
# a size whose window fits. E2E_SHOTS=<folder> takes a screenshot of each
# instance every E2E_SHOTS_EVERY seconds (default 5) to see where a check
# that fails was waiting.
set -uo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$(realpath "${1:-${BUILD:-$ROOT/build}}")"
HEADLESS=1
source "$ROOT/tools/test-env.sh"
source "$ROOT/tools/e2e-lib.sh"
FIXTURES="$ROOT/tests/e2e/mods"
HOST_PREFIX="$TEST_PREFIX"
CLIENT_PREFIX="$(realpath -m "$BUILD/test-env/wine-client")"
WATCHDOG="${E2E_WATCHDOG:-120}"

die() { echo "e2e-multiplayer: $*" >&2; exit 2; }

# --- outside the namespaces: the prefixes, registries and displays -----------------

if [[ -z "${TOME_MP_INSIDE:-}" ]]; then
    [[ $# -le 1 ]] || die "usage: tools/e2e-multiplayer.sh [build-dir]"
    env_check
    [[ -f "$BUILD/loader/tome.mix" ]] || die "build first: cmake --build $BUILD"
    [[ -f "$BUILD/mods/sync-test/sync-test.dll" ]] || die "the sync-test fixture mod isn't built: cmake --build $BUILD"
    grep -qiE '^TOME_DEV:BOOL=(ON|1|TRUE|YES|Y)$' "$BUILD/CMakeCache.txt" 2>/dev/null \
        || die "$BUILD isn't a developer build (the test needs TOME_DEBUG_*): cmake -S . -B $BUILD -DTOME_DEV=ON"
    if ! command -v ip >/dev/null || ! command -v nsenter >/dev/null || ! unshare -rn true 2>/dev/null; then
        echo "e2e-multiplayer: skipped (needs ip, nsenter and unprivileged user namespaces: unshare -rn)"
        exit 0
    fi
    env_running && die "the test's Warcraft III is still running (tools/game.sh stop)"
    (TEST_PREFIX="$CLIENT_PREFIX"; env_running) && die "a client game of an earlier run is still running in $CLIENT_PREFIX"
    env_prefix
    (TEST_PREFIX="$CLIENT_PREFIX" WINEPREFIX="$CLIENT_PREFIX"; env_prefix)

    WORK="$(mktemp -d)"
    XVFB_PIDS=()
    finish() {
        ((${#XVFB_PIDS[@]})) && kill "${XVFB_PIDS[@]}" 2>/dev/null && wait "${XVFB_PIDS[@]}" 2>/dev/null
        [[ -f "$WORK/user.reg.yours" ]] && env_registry_load "$WORK/user.reg.yours"
        if [[ "${E2E_KEEP:-0}" == 1 ]]; then echo "e2e-multiplayer: kept test files in $WORK"; else rm -rf "$WORK"; fi
    }
    trap finish EXIT
    INNER=""
    # A signal goes on to the test inside (it runs in the background so this
    # one can take it at once): it stops the games, then this cleans up.
    # Ctrl+C reaches it as TERM, since bash ignores INT in what it runs in
    # the background.
    trap '[[ -n "$INNER" ]] && kill -TERM "$INNER" 2>/dev/null || exit 1' INT TERM HUP
    # The host's prefix is tools/game.sh's too: yours is put back at the end.
    # Each launch starts from the prefix's fresh registry (e2e-test.sh).
    env_registry_save "$WORK/user.reg.yours"
    env_registry_pristine "$WORK/host.reg"
    (TEST_PREFIX="$CLIENT_PREFIX" WINEPREFIX="$CLIENT_PREFIX"; env_registry_pristine "$WORK/client.reg")

    env_xvfb; XVFB_PIDS+=("$NEW_XVFB_PID"); HOST_DISPLAY="$NEW_XVFB_DISPLAY"
    env_xvfb; XVFB_PIDS+=("$NEW_XVFB_PID"); CLIENT_DISPLAY="$NEW_XVFB_DISPLAY"
    # E2E_SHOTS=<folder>: a screenshot of each instance's screen every
    # E2E_SHOTS_EVERY seconds (default 5), <folder>/host-<n>.png and client-<n>.png,
    # to see what a check that fails was waiting at.
    if [[ -n "${E2E_SHOTS:-}" ]]; then
        mkdir -p "$E2E_SHOTS"
        for who in host client; do
            [[ "$who" == host ]] && shot_display="$HOST_DISPLAY" || shot_display="$CLIENT_DISPLAY"
            (n=0; while sleep "${E2E_SHOTS_EVERY:-5}"; do
                n=$((n + 1)); DISPLAY="$shot_display" import -window root "$E2E_SHOTS/$who-$n.png" 2>/dev/null
            done) &
            XVFB_PIDS+=("$!")
        done
    fi
    env_sound
    TOME_MP_INSIDE=1 WORK="$WORK" HOST_DISPLAY="$HOST_DISPLAY" CLIENT_DISPLAY="$CLIENT_DISPLAY" \
        unshare -rn bash "$0" "$BUILD" &
    INNER=$!
    # wait returns early when a trap runs; the test is done once it's gone.
    while :; do
        wait "$INNER"; status=$?
        kill -0 "$INNER" 2>/dev/null || break
    done
    exit "$status"
fi

# --- inside: the network ----------------------------------------------------------
#
# This namespace is the host's; the client's is a child's (sleep), reached
# with nsenter. 10.77.0.1 and .2, each the other's default route, so LAN
# broadcasts cross.
CLIENT_NS="" IN_CLIENT=() GAME_PIDS=()
stop_games() {
    # E2E_COVERAGE=1: both games exit by themselves first (tools/e2e-test.sh's stop_game).
    if [[ "${E2E_COVERAGE:-0}" == 1 ]]; then
        local who
        for who in host client; do touch "$WORK/$who/home/tome/debug-exit"; done
        local pid alive
        for _ in $(seq 1 60); do
            alive=0
            for pid in "${GAME_PIDS[@]}"; do kill -0 "$pid" 2>/dev/null && alive=1; done
            ((alive)) || break
            sleep 0.5
        done
        for who in host client; do rm -f "$WORK/$who/home/tome/debug-exit"; done
    fi
    WINEPREFIX="$HOST_PREFIX" wineserver -k 2>/dev/null
    WINEPREFIX="$CLIENT_PREFIX" "${IN_CLIENT[@]}" wineserver -k 2>/dev/null
    WINEPREFIX="$HOST_PREFIX" wineserver -w 2>/dev/null
    WINEPREFIX="$CLIENT_PREFIX" "${IN_CLIENT[@]}" wineserver -w 2>/dev/null
    GAME_PIDS=()  # gone: their PIDs may be reused
}
# Before the client's namespace exists, so a failed setup doesn't leave its
# sleep running (holding the namespace and this script's output).
cleanup() {
    [[ -n "$CLIENT_NS" ]] || return 0
    stop_games
    kill "$CLIENT_NS" 2>/dev/null
}
trap cleanup EXIT
trap 'exit 1' INT TERM HUP

ip link add veth-host type veth peer name veth-client || die "couldn't make the veth pair"
unshare -n sleep infinity &
CLIENT_NS=$!
IN_CLIENT=(nsenter -t "$CLIENT_NS" -n)
for _ in $(seq 1 50); do [[ "$(readlink /proc/$CLIENT_NS/ns/net)" != "$(readlink /proc/self/ns/net)" ]] && break; sleep 0.1; done
ip link set veth-client netns "$CLIENT_NS" || die "couldn't move the veth's end into the client's namespace"
ip addr add 10.77.0.1/24 dev veth-host
ip link set veth-host up
ip link set lo up
ip route add default via 10.77.0.2
"${IN_CLIENT[@]}" sh -c 'ip addr add 10.77.0.2/24 dev veth-client && ip link set veth-client up &&
    ip link set lo up && ip route add default via 10.77.0.1' || die "couldn't set up the client's network"

# --- the games -----------------------------------------------------------------------

# Each instance has its own game folder (links to input/<version>/),
# TOME_HOME and sync-test. The client's starts at another version.
for who in host client; do
    env_game "$WORK/$who/game" "$BUILD/loader/tome.mix"
    mkdir -p "$WORK/$who/home/tome/mods"
    cp -r "$FIXTURES/sync-test" "$WORK/$who/home/tome/mods/"
    cp "$BUILD/mods/sync-test/sync-test.dll" "$WORK/$who/home/tome/mods/sync-test/"
    # sync-test declares 1.27b, the default game; on another version both copies declare that one too.
    env_mods_for_game "$WORK/$who/home/tome/mods/sync-test/tome.mod.json"
done
HOST_LOG="$WORK/host/home/tome/tome.log"
CLIENT_LOG="$WORK/client/home/tome/tome.log"
CLIENT_META="$WORK/client/home/tome/mods/sync-test/tome.mod.json"
sed -i 's/"version": "1.0.0"/"version": "1.0.1"/' "$CLIENT_META"

LAUNCHES=0
# launch <host|client> <TOME_DEBUG_CLICKS> [arguments]
launch() {
    local who="$1" clicks="$2" prefix display home
    shift 2
    local in_ns=()
    if [[ "$who" == host ]]; then
        prefix="$HOST_PREFIX" display="$HOST_DISPLAY"
    else
        prefix="$CLIENT_PREFIX" display="$CLIENT_DISPLAY" in_ns=("${IN_CLIENT[@]}")
    fi
    [[ "$clicks" =~ @[0-9]+(;|$) ]] && die "a TOME_DEBUG_CLICKS step has a fixed time (@ms); wait for what it needs instead"
    cp "$WORK/$who.reg" "$prefix/user.reg"
    # Each launch starts a new tome.log; the last one's is kept (E2E_KEEP=1).
    LAUNCHES=$((LAUNCHES + 1))
    [[ -f "$WORK/$who/home/tome/tome.log" ]] && mv "$WORK/$who/home/tome/tome.log" "$WORK/tome.$who.$LAUNCHES.log"
    home="$(WINEPREFIX="$prefix" "${in_ns[@]}" winepath -w "$WORK/$who/home" 2>/dev/null)"
    [[ -n "$home" ]] || die "winepath couldn't convert $WORK/$who/home"
    (cd "$WORK/$who/game" && WINEPREFIX="$prefix" DISPLAY="$display" TOME_HOME="$home" \
        TOME_DEBUG_CLICKS="$clicks" TOME_DEBUG_APPROVE=sync-test \
        TOME_DEBUG_LOBBY_AS="$([[ "$who" == client ]] && echo 128)" \
        TOME_DEBUG_EXIT="${E2E_COVERAGE:-0}" WINEDEBUG=err+module \
        exec "${in_ns[@]}" wine war3.exe -window -opengl "${EDITION_ARGS[@]}" "$@" >"$WORK/$who/wine.log" 2>&1) &
    GAME_PIDS+=($!)
}

# mark <log>: its lines so far, for a check of what comes after them.
mark() { wc -l <"$1" 2>/dev/null || echo 0; }
# check <log> <regex> <description> [n]: waits for a matching line (after line n).
check() {
    local deadline=$((SECONDS + WATCHDOG))
    while ((SECONDS < deadline)); do
        e2e_log "$1" "${4:-0}" | e2e_has "$2" && { pass "$3"; return 0; }
        sleep 0.2
    done
    fail "$3 (expected a line matching: $2)"
    return 1
}
check_absent() {
    if e2e_log "$1" | e2e_has "$2"; then fail "$3 (unexpected line matching: $2)"; else pass "$3"; fi
}
# check_order <log> <regex> <regex> <description>: both, the first one first.
check_order() {
    if e2e_log "$1" | awk -v a="$2" -v b="$3" '$0 ~ a && !x { x = NR } $0 ~ b && x { y = NR } END { exit !(x && y) }'; then
        pass "$4"
    else
        fail "$4 (expected a line matching: $2, then one matching: $3)"
    fi
}
# players_read <log>: how many players' sync-test sets it read (from the
# game's actions; each side logs every player's, its own too).
players_read() {
    e2e_log "$1" | sed -nE "s/.*Handshake: player ([0-9]+)'s required mods: sync-test 1\.0\.0.*/\1/p" | sort -u | wc -l
}
# check_players <log> <description>: waits for both players' sets.
check_players() {
    local deadline=$((SECONDS + WATCHDOG))
    while ((SECONDS < deadline)); do
        (($(players_read "$1") >= 2)) && { pass "$2"; return 0; }
        sleep 0.2
    done
    fail "$2 (expected both players' sets, got $(players_read "$1"))"
    return 1
}

# --- launch 1: the lobby and the game ----------------------------------------------------

echo "lobby and game (two instances)"
# Host: Local Area Network, Create Game, Create Game, then Start Game once
# the client's set has come (refused), and again when it matches. In the
# game, after the report and once sync-test's toggle waits: the menu (F10),
# End Game, Quit Mission, and OK on the score screen.
launch host "wait:Screen ready: main menu;click:LocalAreaNetworkButton;wait:Screen ready: LAN;\
click:CreateButton;wait:Screen ready: create LAN game;click:PlayButton;wait:Screen ready: lobby;\
wait:My mods 1/1: sync-test 1.0.1;click:StartGameButton;wait:not starting, the players' required mods differ;\
wait:My mods 1/1: sync-test 1.0.0;click:StartGameButton;wait:Game started: ;\
wait:Handshake: every player;wait:message from player 1 (1000 bytes;type:/synctest from host;\
wait:message from player 0 (9 bytes;wait:Desync check: told the player;wait:turns off when it ends;settle;\
key:F10;settle;click:EndGameButton;settle;click:QuitButton;wait:Screen: score screen;settle;click:ScoreScreenOkButton"
check "$HOST_LOG" "Handshake: lobby opened" "host: the lobby is open" || exit 1
check "$HOST_LOG" "Screen ready: lobby" "host: the lobby takes input" || exit 1
# Client, once the host's game is there to see: Local Area Network, the
# name Guest, the first game in the list (it has no name to click by; it
# shows up within a few frames of the screen), Join Game. In the game it
# waits for the report and stays until the end. The first desync check's
# "matches" is logged once (round 1, 3 s into the game) and a wait only looks
# after the line the last one matched, so it's waited for before anything
# else is typed: after the chat lines it may come before or after them.
# The game's row is at a position as measured in the default window (the
# client area 788 x 564 there: the test size minus 12 x 36 pixels); the list
# hangs from the left edge, so in a wider window the row's fraction shrinks
# with the UI's width (0.6 x the client area's aspect, at least 0.8).
GAME_X="$(awk -v w="${TEST_WIDTH:-800}" -v h="${TEST_HEIGHT:-600}" 'BEGIN {
    ui = 0.6 * (w - 12) / (h - 36); if (ui < 0.8) ui = 0.8
    base = 0.6 * 788 / 564
    printf "%.4f", 0.26 * base / ui }')"
launch client "wait:Screen ready: main menu;click:LocalAreaNetworkButton;wait:Screen ready: LAN;\
focus:PlayerNameEditBox;text:Guest;frames:120;$GAME_X,0.335;settle;click:JoinButton;wait:Screen ready: lobby;\
wait:Game started: ;wait:Handshake: every player;wait:Desync check: sync-test's state matches;\
type:/synctest hello;wait:message from player 1 (5 bytes;type:/synctest big;\
wait:message from player 0 (9 bytes;type:/synctest skew"

# Every check below needs the client in the lobby: without it they would
# each wait out the watchdog.
check "$CLIENT_LOG" "Handshake: lobby: .*, joined, host 128, players: 128 Tome" \
    "client: joined the host's lobby and knows who hosts" || exit 1
check "$HOST_LOG" "Handshake: lobby: .*local id 128, hosting, players: 129 Guest" "host: sees the client (and hosts as 128)"
check_absent "$HOST_LOG" "Handshake: hosting, but player number 1 is net id" "host: has the host's net id"
check "$HOST_LOG" "Handshake: to lobby player 129: \[Tome\] Required mods 1/1: sync-test 1\.0\.0 #" \
    "host: sends the client its required mods"
check "$CLIENT_LOG" "Handshake: from lobby player 128: \[Tome\] Required mods 1/1: sync-test 1\.0\.0" \
    "client: gets the host's"
check "$CLIENT_LOG" "Handshake: Your required mods differ from the host's: .*sync-test" \
    "client: says its version differs"
# TOME_DEBUG_LOBBY_AS: the client's first reply claims the host's net id, as
# a modified client could; the host's router puts the real sender on it.
check "$CLIENT_LOG" "Handshake: debug: sent a reply as net id 128 \(really 129\)" "client: one reply claims to be the host's"
check "$HOST_LOG" "Handshake: from lobby player 129: \[Tome\] My mods 1/1: sync-test 1\.0\.1" \
    "host: gets the client's, under its real id"
check_absent "$HOST_LOG" "Handshake: from lobby player 128" "host: no line passes for its own"
check "$HOST_LOG" "Handshake: Guest: .*sync-test.*The game can't start until they match" "host: says the client's differ"
check "$HOST_LOG" "Handshake: not starting, the players' required mods differ" "host: Start is refused"
check "$HOST_LOG" "Handshake:   Guest: " "host: the refusal names the player"
check_absent "$HOST_LOG" "Game started: " "host: no game started"
# The client's sync-test made right, as an update would: a new copy of its
# DLL (a new file, so Tome loads it again and runs the new version) and the
# same tome.mod.json as the host's, so the same hash; a live reload sends
# the host the new set. Through renames, so the watcher never reads half a
# file. (A version changed in tome.mod.json alone doesn't reload a loaded
# DLL: the game lock would then go on with the version that's running.)
cp "$BUILD/mods/sync-test/sync-test.dll" "$WORK/sync-test.dll.new" && touch "$WORK/sync-test.dll.new" &&
    mv -f "$WORK/sync-test.dll.new" "$WORK/client/home/tome/mods/sync-test/sync-test.dll"
cp "$WORK/host/home/tome/mods/sync-test/tome.mod.json" "$WORK/tome.mod.json.new" && mv "$WORK/tome.mod.json.new" "$CLIENT_META"
check "$HOST_LOG" "Handshake: from lobby player 129: \[Tome\] My mods 1/1: sync-test 1\.0\.0" \
    "host: gets the client's new set (a live reload in the lobby)"
check "$HOST_LOG" "Handshake: Guest has the same required mods" "host: says they match now"
check "$CLIENT_LOG" "Handshake: Your required mods match the host's \(sync-test 1\.0\.0" "client: says so too"
# Mods' lobby messages (API version 21): sync-test's client says hello to
# the host once the host's Tome answered, the host says welcome back.
check "$CLIENT_LOG" "lobby: sent hello to the host \(player 128, Tome\): 0" "client: a lobby message to the host"
check "$HOST_LOG" "lobby message from player 129 \(from host 0, 5 bytes\): hello" "host: gets it from the client"
check "$HOST_LOG" "lobby: sent welcome to player 129: 0" "host: answers"
check "$CLIENT_LOG" "lobby message from player 128 \(from host 1, 7 bytes\): welcome" "client: gets it, from the host"
check_absent "$CLIENT_LOG" "\[Tome\] Msg " "client: no lobby message line shown or logged as chat"
# sync-test holds the first allowed Start once, then presses it itself.
check "$HOST_LOG" "lobby: holding the start once \(note shown: 0\)" "host: a mod holds the start, with a note"
check "$HOST_LOG" "Handshake: not starting, a mod refused" "host: the start waits for the mod"
check "$HOST_LOG" "lobby_start: pressing Start" "host: the mod presses Start"
check "$HOST_LOG" "lobby: letting the start through" "host: the mod lets it through"
check "$HOST_LOG" "Handshake: starting; every player's required mods match" "host: Start goes through"
for who in host client; do
    log="$HOST_LOG"; [[ "$who" == client ]] && log="$CLIENT_LOG"
    check "$log" "Game started: " "$who: the game started"
    check "$log" "Multiplayer game: required mods are locked until it ends \(sync-test\)" "$who: required mods locked"
    check "$log" "Handshake: sent this game 1 required mod\(s\): sync-test 1\.0\.0" "$who: sent its set as game actions"
    check_players "$log" "$who: got the other player's too"
    check "$log" "Handshake: every player has the same required mods \(sync-test 1\.0\.0" "$who: every player matches"
    check "$log" "Handshake: the host is player 0 \(Tome;" "$who: the host is player 0 in the game"
    # Messages between players (sync-test's /synctest): the client's two and
    # the host's one reach both, from the right player, whole.
    check "$log" "\[sync-test\] message from player 1 \(5 bytes, fnv [0-9a-f]+, replay 0\): hello" \
        "$who: gets the client's message"
    check "$log" "\[sync-test\] message from player 1 \(1000 bytes, fnv 180bf895, replay 0\)" \
        "$who: gets the client's 1000 bytes whole (6 actions)"
    check "$log" "\[sync-test\] message from player 0 \(9 bytes, fnv [0-9a-f]+, replay 0\): from host" \
        "$who: gets the host's message"
    # Desync checks (sync-test's on_checksum): the same state on both
    # computers until the client's /synctest skew, then both see it differ.
    other=1; [[ "$who" == client ]] && other=0
    check "$log" "Desync check: sync-test's state matches player $other " "$who: the desync check matches at first"
    check "$log" "Desync check: sync-test's state differs between this computer \([0-9a-f]{16}\) and player $other " \
        "$who: and catches the client's skewed state"
    check "$log" "Desync check: told the player" "$who: tells the player"
done
check_order "$CLIENT_LOG" "skewed this computer's state" "Desync check: sync-test's state differs" \
    "client: the difference comes after the skew"
# The host is in the game: what it logs from here on is about leaving it
# (its "Screen: LAN" from before the game mustn't count).
IN_GAME=$(mark "$HOST_LOG")
e2e_set_enabled "$WORK/host/home/tome/state.json" sync-test false
check "$HOST_LOG" "sync-test: locked during this multiplayer game; turns off when it ends" \
    "host: turning sync-test off waits for the game to end"
check "$HOST_LOG" "Multiplayer game ended: required mods are unlocked" "host: leaving the game unlocks them"
check "$HOST_LOG" "Disabled sync-test" "host: and sync-test stops then"
check_order "$HOST_LOG" "Multiplayer game ended" "Disabled sync-test" "host: not before the game ended"
check "$HOST_LOG" "Screen: LAN" "host: back on the LAN screen" "$IN_GAME"
stop_games
REPLAY="$WORK/host/game/replay/LastReplay.w3g"
if [[ -f "$REPLAY" ]]; then pass "host: the game's replay was saved"; else fail "host: the game's replay was saved"; fi

# --- launch 2: the replay ------------------------------------------------------------------

echo "replay (the host's, without sync-test)"
launch host "wait:Game started: " -loadfile 'replay\LastReplay.w3g'
check "$HOST_LOG" "Game started: " "the replay plays"
check "$HOST_LOG" "Multiplayer game: required mods are locked until it ends \(none running\)" "a replay locks required mods too"
check_players "$HOST_LOG" "both recorded players' sets are read back"
check "$HOST_LOG" "Handshake: the host is player 0 \(Tome;" "the replay's host is the recorded game's"
check "$HOST_LOG" "Handshake: This replay was recorded with other required mods than yours" \
    "Tome says the replay had other required mods"
stop_games

echo
if ((FAILED)); then
    echo "e2e-multiplayer: FAILED (logs: E2E_KEEP=1 keeps them)"
    exit 1
fi
echo "e2e-multiplayer: all checks passed"
