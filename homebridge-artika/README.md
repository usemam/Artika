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
- If Google can't be reached for 30 minutes, the rule treats the HVAC as stopped, so the fans don't run forever.

The fans can't report back, so all this relies on the board's record of what is on. If that record is wrong, correct it as described under "State tracking" in the [main README](../README.md#alexa-voice-commands).

## Install on the Raspberry Pi

Homebridge runs in its own Docker container, so it doesn't touch OpenMediaVault or PhotoPrism. Nothing here opens a port to the internet.

### 1. Check the Pi

Over SSH:

```bash
uname -m                 # must say aarch64: the Homebridge image is 64-bit only
docker compose version   # must print a version
sudo ss -ltnp | grep ':8581 '   # must print nothing: the Homebridge UI needs this port
```

If Docker is missing, install the compose plugin in OpenMediaVault first.

Also reserve the board's address (192.168.86.37) in the Google Home app, so that it doesn't change.

### 2. Start Homebridge

Make a folder on the data disk, not the SD card, and put this in `docker-compose.yml` there. Set your own time zone:

```yaml
services:
  homebridge:
    image: homebridge/homebridge:latest
    container_name: homebridge
    restart: unless-stopped
    network_mode: host
    volumes:
      - ./data:/homebridge
    environment:
      - TZ=America/Toronto
      - ENABLE_AVAHI=0   # OpenMediaVault may run its own; Homebridge announces itself
    stop_grace_period: 30s
    logging:
      driver: json-file
      options:
        max-size: '10m'
        max-file: '1'
```

```bash
docker compose up -d
```

Open `http://<pi-address>:8581` and create the login. In **Settings**, set the mDNS advertiser to **Ciao**.

### 3. Install the plugin

Copy `homebridge-artika-1.0.0.tgz` into the `data` folder, then:

```bash
docker exec -w /homebridge homebridge npm install ./homebridge-artika-1.0.0.tgz
```

Keep the file there, because Homebridge needs it again when it reinstalls its plugins.

In the Homebridge UI, open the JSON config and add this to `platforms`:

```json
{
  "platform": "ArtikaFans",
  "name": "Artika Fans",
  "boardUrl": "http://192.168.86.37:8080"
}
```

Restart Homebridge. In the iPhone's Home app choose **Add Accessory** and scan the code shown in the Homebridge UI. iOS warns that the accessory is uncertified; that is normal for Homebridge.

### 4. Connect the Nest thermostat

This needs the personal Google account (gmail.com, not Workspace) that the thermostat is set up with.

1. In the [Google Cloud console](https://console.cloud.google.com), create a project and enable the **Smart Device Management API**.
2. Under **Google Auth Platform**, set up the app: type **External**, any name, your own email address. Under **Audience**, choose **Publish app**. If it stays in "Testing", Google ends the sign-in every 7 days.
3. Under **Clients**, create a client of type **Web application** with the authorized redirect URI `https://www.google.com`. Keep its ID and secret.
4. In the [Device Access console](https://console.nest.google.com/device-access), pay the one-time US$5 fee (not refundable) and create a project with that client ID. Leave events **disabled**. Copy the project ID.
5. On the Pi, run the sign-in and follow its questions:

   ```bash
   docker exec -it homebridge node /homebridge/node_modules/homebridge-artika/dist/src/nestAuth.js /homebridge
   ```

   Google warns that the app isn't verified, because it is your own. Choose **Advanced**, then continue.
6. Restart Homebridge.

The sign-in is saved in `data/artika-nest.json` on the Pi and nowhere else. Don't share or commit that file.

## Settings

| Setting | Default | Meaning |
|---------|---------|---------|
| `boardUrl` | none | Address of the board, with port 8080 |
| `stopDelayMinutes` | 5 | How long the fans keep running after heating or cooling stops |

## Development

```bash
npm install
npm test    # builds, then tests against a simulated board and thermostat
npm pack    # makes the .tgz to install
```

Dimming, color temperature and fan direction aren't in Apple Home: the remotes only have "brighter", "dimmer" and "reverse" steps, so the board can't set an exact value.
