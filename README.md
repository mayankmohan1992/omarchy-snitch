# Snitch

**The Omarchy-native front end for OpenSnitch.** The same `opensnitchd`, the
same rules, and the same decision about every new connection — in a window that
follows your Omarchy theme, font size, rounding and language instead of a
PyQt5 dialog from another desktop.

![Snitch showing rules](docs/screenshot.png)

OpenSnitch is an application firewall: `opensnitchd` watches every outgoing
connection and asks its UI what to do. Snitch is that UI, rewritten for
Omarchy in C++ and Qt Quick. It speaks the daemon's own gRPC protocol, so it
does not replace the daemon, touch its kernel hooks, or keep a second copy of
your rules.

![Snitch asking about a connection](docs/prompt.png)

## What it does

- **Asks before a connection goes out.** A card names the program, its path,
  the destination and the command line, and offers *Allow once*, *Deny once*,
  *Allow always* and *Deny always*. It counts down to your default action so a
  forgotten prompt cannot hang a connection forever.
- **Rules, live.** Enable, disable, edit and delete the rules the daemon has
  loaded. Rules marked *Always* are written to `/etc/opensnitchd/rules` by the
  daemon, exactly as before.
- **Connections.** Every connection the daemon reports, with the process, the
  destination, the protocol and the verdict. Click one for its full command
  line and a button to turn it into a rule.
- **Alerts.** Warnings and events from the daemon, with their priority.
- **Native where it counts.** The whole Omarchy palette, light or dark, live
  from `colors.toml`; Hyprland's corner rounding; the language picked under
  Setup → Region → Language; keyboard-first throughout; no tray and no
  polling.
- **A background firewall window.** `Ctrl+W` hides it while it keeps
  intercepting. Launch Snitch again from the app launcher to bring it back.
  A prompt brings it forward and posts a desktop notification if it was behind
  something.

## Keyboard

| Key | Action |
| --- | --- |
| `1` `2` `3` | Rules, Connections, Alerts |
| `N` | New rule |
| `Up` `Down` | Move through the list |
| `Enter` | Open the selected rule or connection |
| `/` | Search |
| `A` / `D` | Allow / deny the waiting connection |
| `Shift` + `A` / `D` | Always allow / always deny this app |
| `Enter` / `Esc` | Allow once / deny once |
| `Ctrl+W` | Hide the window, keep intercepting |
| `Ctrl+,` | Settings |
| `?` | Every shortcut |
| `Q` | Quit (asks first while intercepting) |

## Install

Snitch needs the OpenSnitch daemon, Qt 6 and the C++ gRPC libraries:

```sh
sudo pacman -S opensnitch grpc cmake qt6-base qt6-declarative qt6-svg
```

Build, test and install it for your user:

```sh
git clone https://github.com/mayankmohan1992/omarchy-snitch snitch
cd snitch
bin/test
cmake --install build --prefix ~/.local
```

It then appears as **Snitch** in the Omarchy app launcher. Start
`opensnitchd` first (`sudo systemctl enable --now opensnitchd`); Snitch listens
on the socket from `/etc/opensnitchd/default-config.json`, by default
`unix:///tmp/osui.sock`, and the daemon connects within a second.

To see the window without touching the daemon or the network:

```sh
snitch --demo            # sample rules and connections
snitch --demo --prompt   # and the connection card
snitch --background      # start intercepting with the window hidden
snitch --allow-all       # stop asking; allow unmatched connections (saved)
snitch --ask             # ask before unmatched connections again
snitch --dump-rules      # the live rules the running window holds, as JSON
snitch --dump-events     # the connections the running window has seen, as JSON
```

Agents and shell checks can read the daemon's side without a display:

```sh
snitch --status
snitch --status --json
```

### Run the original and Snitch together?

Don't. Both are the daemon's UI, and the second one to start cannot own the
socket. Snitch says so instead of stealing it. Quit the Python UI first.

## How it works

OpenSnitch turns the usual client/server picture around: the **UI is the gRPC
server** and `opensnitchd` connects to it. Snitch implements the `protocol.UI`
service from OpenSnitch 1.8.0 (the protocol is byte-identical in 1.7.2 and the current 1.9.0 master):

- `Subscribe` receives the daemon's configuration and loaded rules.
- `Ping` arrives once a second with the daemon's counters and the connections
  since the last ping.
- `AskRule` blocks until you answer (or the countdown runs out).
- `Notifications` carries rule changes out and acknowledgements back.
- `PostAlert` delivers the daemon's warnings.

The protocol file is vendored from OpenSnitch (`proto/ui.proto`) and generated
at build time. The daemon itself is untouched, so its kernel hooks, rule
storage and systemd unit keep working; stopping Snitch simply returns the
daemon to its own default action.

## What is ported, and what is not yet

This first port covers the parts a desktop firewall is used through every day:
the connection prompt, the live rule list (create, edit, enable, disable,
delete), the connection log, and the daemon's alerts. It speaks the full
protocol, so the daemon needs no changes.

Not in this window yet, and still available in the Python UI if you need them:

- the nftables **system firewall** editor (the daemon's own chains and rules
  are not shown here),
- **nodes** (one daemon per window; the protocol is ready for several),
- the daemon's **preferences editor** (shown read-only under Settings → Daemon),
- the **plugins and actions** framework,
- the historical SQLite statistics database (Connections here are the current
  session).

Rules an earlier UI created, including temporary ones the daemon still holds,
appear in the list and can be managed normally.

## Settings

- **Intercept** in the header starts and stops the UI service. When it is off,
  `opensnitchd` applies its saved rules without asking.
- **Settings → Prompts → Ask before new connections** is the switch for the
  whole prompt flow. Turn it off and unmatched connections are allowed
  immediately, without a card; the first connection from each app adds an
  in-memory allow rule for the session (never written to disk), so later
  connections from that app match it. That is the same behaviour the old Python
  UI had with its popup timeout set to zero. Saved deny rules still apply, and
  the header shows an **Auto-allow** badge while it is off.
  `snitch --allow-all` and `snitch --ask` set it from the command line.
- **When a prompt times out** chooses the action and timeout used while asking
  is on. The default is to allow after 20 seconds, which keeps a desktop online
  if you step away; choose *Deny* for a stricter firewall.
- **Start at login** writes `~/.config/autostart/snitch.desktop`, so Snitch is
  already listening when the session starts. It starts hidden; the first
  prompt brings it forward.
- The daemon's own defaults, monitor method, rules path and firewall backend
  are shown read-only.
- Snitch's few settings live in `~/.config/snitch/snitch.conf`. Rules live in
  `/etc/opensnitchd/rules`, written by the daemon when a rule is *Always*.

## Updating

There are two update streams, and they are separate on purpose.

**OpenSnitch itself** is the pacman package that owns the daemon, the kernel
hooks, the systemd unit and the rules. `sudo pacman -Syu` updates it normally.
Snitch is not involved: it reconnects to the daemon on the next poll, reads the
daemon's current configuration, rules and socket path again, and keeps its own
settings in `~/.config/snitch`. A daemon restart does not lose your rules;
persistent rules are in `/etc/opensnitchd/rules`.

**Snitch itself** is a local build in this directory, not a pacman package. To
update it:

```sh
bin/update
```

That pulls if a git remote exists, builds, runs the tests, installs to
`~/.local`, and tells you to restart the window. Your settings, autostart file,
and the daemon's rules are untouched. Restart Snitch from the launcher (or quit
with `Q` and start it again) to run the new binary; the old process keeps the
old binary until then.

### When OpenSnitch changes

The gRPC UI protocol is vendored from OpenSnitch 1.8.0 in `proto/ui.proto` (byte-identical to 1.7.2 and 1.9.0 master) and
generated at build time. A patch release (1.7.x) is compatible. A different
major/minor may add or rename fields or actions; when that happens Snitch shows
an amber warning in the window — *"Snitch was built for OpenSnitch 1.8.0; the
daemon is X"* — rather than failing silently. To support it:

```sh
cp /path/to/new/opensnitch/proto/ui.proto proto/ui.proto
bin/test          # regenerates the bindings; compile/test errors show what changed
cmake --install build --prefix ~/.local
```

Then restart Snitch. The old Python UI is still installed as a fallback: stop
Snitch, run `opensnitch-ui` directly (not from the launcher override), and the
daemon will connect to it instead. Remove
`~/.local/share/applications/opensnitch_ui.desktop` if you uninstall Snitch, so
the package's own OpenSnitch entry becomes visible again.

For fully automatic updates, package Snitch (omarchy-pkgs or AUR) instead of
installing to `~/.local`; a pacman-managed build is updated by `pacman -Syu`
like the daemon. Until then, `bin/update` is the supported path.

Keep a copy of `/etc/opensnitchd` and `~/.config/snitch` before a major daemon
upgrade. Rules are daemon-owned; Snitch never rewrites the files directly.

## License

GPL-3.0-or-later, matching OpenSnitch. The vendored `proto/ui.proto` is from
[evilsocket/opensnitch](https://github.com/evilsocket/opensnitch). The
application shell and Theme/Translator come from the Omarchy app template
(MIT, David Heinemeier Hansson).
