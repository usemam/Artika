# Artika fans in Apple Home, following the Nest

A [Homebridge](https://homebridge.io) plugin for the Raspberry Pi. It talks to the ESP32 board's REST API and does two things:

- **Apple Home and Siri:** a fan (off, low, medium, high) and a light for the Bedroom and the Dining Room.
- **Nest rule:** when the thermostat starts heating or cooling, both fans run on low. They stop 5 minutes after it ends.

Apple Home works without an Apple home hub while the iPhone is on the home Wi-Fi. Control from elsewhere and Apple's own automations need a HomePod or Apple TV. The Nest rule runs on the Pi and needs no hub.

## How the Nest rule behaves

- It asks Google once a minute whether the HVAC is heating or cooling, so it reacts within about a minute.
- A fan that is already running when heating or cooling starts is left alone, and isn't stopped afterwards.
- If you change the speed of a fan or stop it while the rule has it running, the rule leaves that fan alone until the next heating or cooling run.
- If heating or cooling starts again within the 5 minutes, the fans keep running.
- The **Fans Follow Nest** switch in Apple Home pauses the rule, for example at night. It leaves the fans as they are.
- If the thermostat's status can't be read for 30 minutes, the rule treats the HVAC as stopped, so the fans don't run forever.
- Instead of asking Google, the plugin can [read the Nest on the home network](#5-read-the-nest-on-the-home-network-optional).

The fans can't report back, so all this relies on the board's record of what is on. If that record is wrong, correct it as described under "State tracking" in the [main README](../README.md#alexa-voice-commands).

## Install on the Raspberry Pi

These steps are for OpenMediaVault 6 (Debian 11, Podman 3.0.1), which runs PhotoPrism in Podman. Homebridge gets its own Podman container next to it, so PhotoPrism and its settings stay as they are. A systemd service starts Homebridge when the Pi boots. Nothing here opens a port to the internet.

Run the commands on the Pi over SSH. Every `podman` command needs `sudo`.

### 1. Check the Pi

```bash
uname -m                        # must say aarch64: the Homebridge image is 64-bit only
df -h /var/lib/containers       # needs about 3 GB free
sudo ss -ltnp | grep ':8581 '   # must print nothing: the Homebridge UI needs this port
```

Then check that this Podman can run the Homebridge image. The download takes a few minutes, and nothing stays running:

```bash
sudo podman pull docker.io/homebridge/homebridge:latest
sudo podman run --rm --entrypoint node docker.io/homebridge/homebridge:latest -e 'setTimeout(() => console.log("works"), 100)'
```

If it prints `works`, go on to step 2. If it prints `Assertion failed` and `uv_thread_create`, Podman's system call filter is too old for the image. Try again with the filter off for this one container:

```bash
sudo podman run --rm --entrypoint node --security-opt seccomp=unconfined docker.io/homebridge/homebridge:latest -e 'setTimeout(() => console.log("works"), 100)'
```

If that prints `works`, add `--security-opt seccomp=unconfined` after `--network host` in step 2. This separates Homebridge a little less from the rest of the Pi. PhotoPrism keeps its filter.

Also reserve the board's address (192.168.86.37) in the Google Home app, so that it doesn't change.

### 2. Start Homebridge

Its settings go in `/var/lib/homebridge`, outside the NAS's shared folders, because the Nest sign-in is stored there.

```bash
sudo mkdir -p -m 700 /var/lib/homebridge
sudo tee /etc/systemd/system/homebridge.service >/dev/null <<'EOF'
[Unit]
Description=Homebridge
Wants=network-online.target
After=network-online.target

[Service]
ExecStart=/usr/bin/podman run --rm --replace --name homebridge --network host \
  --volume /var/lib/homebridge:/homebridge \
  --env TZ=America/Los_Angeles \
  --env ENABLE_AVAHI=0 \
  docker.io/homebridge/homebridge:latest
ExecStop=/usr/bin/podman stop --time 30 homebridge
TimeoutStopSec=60
Restart=always
RestartSec=10

[Install]
WantedBy=multi-user.target
EOF

sudo systemctl daemon-reload
sudo systemctl enable --now homebridge
```

The first start takes a minute or so. Then open `http://<pi-address>:8581` and create the login.

### 3. Install the plugin

From your computer, in the folder with the package, copy it to the Pi:

```bash
scp homebridge-artika-1.1.0.tgz <user>@<pi-address>:/tmp/
```

On the Pi:

```bash
sudo mv /tmp/homebridge-artika-1.1.0.tgz /var/lib/homebridge/
sudo podman exec -w /homebridge homebridge npm install ./homebridge-artika-1.1.0.tgz
```

Keep the package there, because Homebridge needs it again when it reinstalls its plugins.

In the Homebridge UI, open the JSON config and add this to `platforms`, after a comma:

```json
{
  "platform": "ArtikaFans",
  "name": "Artika Fans",
  "boardUrl": "http://192.168.86.37:8080"
}
```

Save, then restart with `sudo systemctl restart homebridge`. In the iPhone's Home app choose **Add Accessory** and scan the code shown in the Homebridge UI. iOS warns that the accessory is uncertified; that is normal for Homebridge. If the iPhone can't find it, set the mDNS advertiser to **Ciao** in the Homebridge UI's settings and restart.

### 4. Connect the Nest thermostat

This needs the personal Google account (gmail.com, not Workspace) that the thermostat is set up with.

1. In the [Google Cloud console](https://console.cloud.google.com), create a project and enable the **Smart Device Management API**.
2. Under **Google Auth Platform**, set up the app: type **External**, any name, your own email address. Under **Audience**, choose **Publish app**. If it stays in "Testing", Google ends the sign-in every 7 days.
3. Under **Clients**, create a client of type **Web application** with the authorized redirect URI `https://www.google.com`. Keep its ID and secret.
4. In the [Device Access console](https://console.nest.google.com/device-access), pay the one-time US$5 fee (not refundable) and create a project with that client ID. Leave events **disabled**. Copy the project ID.
5. On the Pi, run the sign-in and follow its questions:

   ```bash
   sudo podman exec -it homebridge node /homebridge/node_modules/homebridge-artika/dist/src/nestAuth.js /homebridge
   ```

   Google warns that the app isn't verified, because it is your own. Choose **Advanced**, then continue.
6. Restart Homebridge: `sudo systemctl restart homebridge`.

The sign-in is saved in `/var/lib/homebridge/artika-nest.json` on the Pi and nowhere else. Don't share or commit that file.

### 5. Read the Nest on the home network (optional)

A 4th gen Nest Learning Thermostat also answers over Matter, which works without the internet and needs no Google hub. It shares the temperature, the targets and the mode, but not whether it is heating or cooling. So the plugin works that out: heating starts when the room is below the target and ends when it is above, and cooling the other way around. The **How to read the Nest** setting (`nestSource`) decides what is used:

| `nestSource` | The fans follow | Recorded for comparison |
|--------------|-----------------|-------------------------|
| `google` | Google | Nothing |
| `compare` | Google | The local reading next to Google's answer |
| `local` | The local reading | The same, as long as there is a Google sign-in |

To pair the thermostat, open **Settings > Matter** on it for a code. Then run this on the Pi, with `nestSource` still on `google`:

```bash
sudo podman exec -it homebridge node /homebridge/node_modules/homebridge-artika/dist/src/nestPair.js /homebridge
```

Then set `nestSource` and restart Homebridge. To undo the pairing, set it back to `google`, restart, and run the same command with `remove` at the end.

The pairing keys are in `/var/lib/homebridge/artika-matter`. Don't share or commit that folder. The comparison is in `/var/lib/homebridge/artika-nest-compare.csv`, with times in UTC and temperatures in °C. It gets a line for each change and may be deleted at any time.

### Looking after it

| What you want | Command |
|---------------|---------|
| Is it running? | `sudo systemctl status homebridge` |
| Show the log | `sudo tail -f /var/lib/homebridge/homebridge.log` |
| Update the plugin | Repeat the copy and install commands of step 3 with the new package, then `sudo systemctl restart homebridge` |
| Update Homebridge | `sudo podman pull docker.io/homebridge/homebridge:latest`, then `sudo systemctl restart homebridge` |
| Remove it | `sudo systemctl disable --now homebridge`, delete `/etc/systemd/system/homebridge.service`, then `sudo systemctl daemon-reload` |

## Settings

| Setting | Default | Meaning |
|---------|---------|---------|
| `boardUrl` | none | Address of the board, with port 8080 |
| `nestSource` | `google` | Where the heating or cooling status comes from, see step 5 |
| `stopDelayMinutes` | 5 | How long the fans keep running after heating or cooling stops |

## Development

```bash
npm install
npm test    # builds, then tests against a simulated board and thermostat
npm pack    # makes the .tgz to install
```

Dimming, color temperature and fan direction aren't in Apple Home: the remotes only have "brighter", "dimmer" and "reverse" steps, so the board can't set an exact value.
