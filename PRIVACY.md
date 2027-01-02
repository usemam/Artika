# Privacy policy: Artika Nest Bridge

Last updated: January 2, 2027

Artika Nest Bridge is the Nest part of [homebridge-artika](homebridge-artika/README.md), a plugin that runs on a Raspberry Pi in the owner's home. It starts two ceiling fans when the Nest thermostat heats or cools, and stops them a few minutes after it ends. It is a personal project for one household and isn't offered to the public.

This policy explains what the app does with data from Google.

## What the app accesses

With the owner's permission, given on Google's sign-in page, the app uses the Smart Device Management API (scope `https://www.googleapis.com/auth/sdm.service`). It reads:

- **During sign-in:** the list of Nest devices the owner shared, to find the thermostat and show its name.
- **Once a minute after that:** the thermostat's current record. Google sends the whole record, which also includes values such as temperature, humidity and settings. The app uses only two of them: whether the thermostat is online, and whether it is heating, cooling or off.

The app only reads. It doesn't change any thermostat setting. It doesn't access email, contacts, files or any other Google data, and it never sees the Google password.

## How the app uses it

The heating or cooling status is used to decide when to start and stop the fans. If the owner turns on the comparison, it is also used to check how well the app can tell the same thing from the thermostat's readings on the home network. Only the owner, and anyone the owner chooses to give the record to, sees it. The status isn't used for advertising, profiling, credit decisions or training AI models.

## What the app stores

Everything stays on the Raspberry Pi:

- **Sign-in details:** the Google project ID, client ID and secret, a refresh token, and the thermostat's ID. They are in a file that only the system account running the plugin and the Pi's administrator can read. The short-lived access token is kept only in memory.
- **Fan rule status:** whether a heating or cooling run is in progress, and which fans the app started.
- **Comparison (off by default):** times and the heating or cooling status from Google, next to the temperatures, targets and mode that the thermostat shares on the home network. Those readings don't come from Google.
- **Log:** when heating or cooling started and stopped, and any error messages from Google.

The other values in Google's record, such as temperature and humidity, aren't stored.

## Who the app shares it with

Nobody. The app has no server, analytics or advertising, and Google data isn't sold or passed to anyone. The app contacts Google over an encrypted connection to sign in and read the thermostat.

The fan controller on the home network receives only fan commands. Apple Home shows the fans and a switch that pauses the rule, not the thermostat's data.

The app's use of information received from Google APIs follows the [Google API Services User Data Policy](https://developers.google.com/terms/api-services-user-data-policy), including the Limited Use requirements.

## Keeping and deleting data

The stored data stays on the Raspberry Pi until the owner deletes it. To remove it:

1. Remove the app's access on the [Google Account connections page](https://myaccount.google.com/connections). The app can then no longer read the thermostat.
2. Delete `artika-nest.json`, `artika-rule.json`, `artika-nest-compare.csv` and `homebridge.log` from the Homebridge folder on the Pi, then restart Homebridge.

## Changes and contact

Changes are published on this page, and its history is public in this repository. If the app starts using Google data in a new way, this page is updated and permission is asked first.

For questions, use the support address that Google shows for the app on its sign-in page, or contact [usemam on GitHub](https://github.com/usemam).
