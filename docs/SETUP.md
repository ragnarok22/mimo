# Set up your Mimo

These instructions are for a Mimo that shows a QR code when you turn it on. Have your phone, your home Wi-Fi password and access to Home Assistant ready. Use a trusted 2.4 GHz network that Home Assistant can reach. Allow ten minutes from power-on to finish pairing.

![First boot, Wi-Fi connected and Assist ready in the native simulator. The QR uses demo data.](../assets/setup.png)

## On your phone

1. Power on Mimo. When you see **“Hi, I’m Mimo”**, scan the QR on your own device. Accept the invitation to join a temporary network like **Mimo-Cloudy42** or **Mimo-Boop07**. Stay connected if your phone warns that this network has no internet.
2. A Wi-Fi setup page should open. If it doesn't, open [the local setup page](http://192.168.4.1/) while still on Mimo's network. **Need help?** on the round screen shows the network name, temporary password and address for manual entry.
3. Select your home Wi-Fi or tap **Other network** to type its name. Enter the home network password and tap **Connect to Wi-Fi**. The page follows your phone's language with a switch between English and Spanish. On Mimo, tap **ES** beside the QR code for Spanish or **EN** for English. You can also switch from Settings after setup. Mimo remembers its own language across restarts. The phone and the Assist voice pipeline each keep their own language.
4. Watch the round screen. Once it shows **Wi-Fi connected**, the temporary network closes. Return your phone to your home network. In Home Assistant open **Settings → Devices & services** and add the discovered ESPHome device. Match the device name on the round screen, for example **Mimo ab1234**. This name stays the same even when the temporary network changes. You can rename it in Home Assistant.
5. When Mimo says **We're connected!**, tap **Let's go**. Tap the face and ask “What time is it?” or try a light you've exposed to Assist. The microphone starts on a separate tap.

<img src="../assets/setup-phone.png" alt="Spanish-language phone setup with three sample networks and a demo password" width="310">
<img src="../assets/setup-help.png" alt="Mimo’s manual setup screen showing a sample temporary network and password" width="310">

## If something gets in the way

- **Wrong password or weak signal** — After about 25 seconds, check the network and try again. If the phone left Mimo's network, scan the QR again.
- **Device missing in Home Assistant** — Choose **Add integration → ESPHome** and enter the IP displayed on Mimo. Check that Home Assistant can reach that IP on TCP port 6053, especially across VLANs. Use an up-to-date Home Assistant with support for setting an ESPHome API key during setup.
- **Setup paused** — Tap **Restart** or cycle power to open a new ten-minute window. After restarting, use the new QR if prompted. A successful Wi-Fi connection is remembered.
- **Connected but no answer** — Check the preferred assistant in **Settings → Voice assistants**. Choose a speech-to-text service, conversation agent and text-to-speech service. The ready screen confirms a voice client connection. It cannot check the pipeline configuration.
- **New router or new owner** — Remove the old ESPHome entry from Home Assistant when retiring the pairing. On Mimo swipe left to **Settings**, open **Device**, tap **Reset**, then hold **Hold 3s to erase** for three seconds. During pairing you can also choose **Start over**. A reset clears saved Wi-Fi, pairing and local preferences. Verify the QR returns before handing it over.

## Preview it on a Mac

After `make setup`, run `make dev-setup`. Open the printed loopback address in a browser **on the same Mac** and keep the simulator visible beside it. Choose a sample network, connect, then simulate connecting to Assist or Hermes. Choose on the round screen or use a matching button in the browser. The sample password is read-only. The simulator receives only control events. The QR is fictitious and the Mac stays on its existing network. Close the simulator to stop the local server.

Use **J** for joining, **E** for retry, **W** for Wi-Fi connected, **A** for Assist connected, **H** for Hermes connected, **T** for timeout and **R** for a new preview. Use `make dev-voice` separately for a real Assist conversation.

![English and Spanish provider selection in the offline simulator](../assets/setup-providers.png)

## Connect a desktop profile

Run `make dev-onboard` after [configuring a profile](SIMULATOR.md#choose-a-voice-provider). This starts on the existing desktop network at the step after Wi-Fi. Tap a provider to connect. With just Hermes configured, setup never contacts Home Assistant. If the connection fails, tap **Choose again** to retry or switch. Tap **Let's go** when connected. Speaking requires a separate tap.

Only the Python helper reads the configured credentials. They never enter the QR code, the display preferences or the phone page. The simulator remembers the last successful choice for `make dev-live`. Hermes verifies access to the model catalog. A real voice turn still needs working audio services. This uses existing credentials and does not issue a new Hermes token.

The browser installer pairs with Assist. Separate [USB releases](RELEASES.md) support phone setup with an explicit key, Hermes or Tailscale. [Personal Hermes firmware](HERMES.md#esp32-personal-profile) uses credentials set before flashing and skips the Assist pairing step.

## Install from the browser

The Mimo installer is available in [English](https://ragnarok22.github.io/mimo/) and [Spanish](https://ragnarok22.github.io/mimo/es/). It is for a **Waveshare ESP32-S3-Touch-AMOLED-1.75C** with 32 MB flash. Check the printed model including the **C**. USB identifies the chip and capacity only. The 1.75 has different wiring. Physical validation is still pending.

1. Open the installer over HTTPS in Chrome or Edge on a computer. Connect a USB-C data cable and close any serial monitor.
2. Choose **Connect device** and select the port. The installer downloads the public factory image, checks its SHA-256 and inspects the board. You can disconnect here without erasing flash.
3. Back up any data you need. Confirm the model and choose **Erase & install**. This removes all previous firmware, Wi-Fi settings, pairings and preferences. Leave the cable connected through verification.
4. If the board stays in the bootloader, unplug it and reconnect it without holding BOOT. Continue with [the QR setup](#on-your-phone).

The page runs [esptool-js 0.7.1](https://github.com/espressif/esptool-js/releases/tag/v0.7.1) locally in the browser. Its Apache-2.0 license ships alongside the script. The Pages workflow builds `factory.yaml` in a clean checkout, checks the image header and project name, and packages only the factory image, its manifest and the installer files. Never publish a personal or Tailscale build.

### Preview the installer pages

Edit the shared template in `installer/index.html` and the English and Spanish text in `installer/locales.mjs`. Build and check both pages locally with Node.js and Python from the repository root. This preview includes the social card and sitemap. USB flashing requires the full Pages build.

```sh
node scripts/installer-pages.mjs .build/installer-preview
python3 scripts/check-installer-pages.py .build/installer-preview
python3 -m http.server 8000 --bind 127.0.0.1 --directory .build/installer-preview
```

## Prepare a unit over USB

This profile is experimental until the [1.75C hardware checks](HARDWARE.md#physical-checks-still-required) pass. Confirm the exact board and 32 MB flash with `flash-id` before flashing. Use a blank board or clear previous firmware credentials and preferences before handing over a reused board. A normal USB update can preserve saved data.

```sh
uv sync --locked
make build-factory
make flash-factory PORT=/dev/cu.usbmodem101
```

Substitute your actual USB port. The shareable profile is `factory.yaml`. Its output is `.esphome/build/mimo-voice/build/firmware.factory.bin`. **Keep every binary under `.esphome/build/mimo/` private.** The personal profile also produces a file named `firmware.factory.bin` and embeds your own credentials.

- Each setup boot creates a temporary WPA network named `Mimo-` followed by a random word and two digits. Its password starts with an independently chosen word followed by four groups of random characters. Both stay the same during retries until you restart. The QR contains only the temporary SSID and password. The ESP32 serves the entire page locally over HTTP on that network. Wi-Fi credentials travel in a POST body and are saved on the device after a successful join.
- Pair promptly on a trusted network. Home Assistant can set the unit's native API encryption key during the [ESPHome provisioning window](https://esphome.io/components/provisioning/). Anyone with network access to an unclaimed unit could attempt to claim it first. The firmware needs no Home Assistant URL or long-lived token.
- Once paired, the unit reconnects automatically. A router outage does not reopen setup on a paired device. Use the physical reset flow to change networks. Firmware updates for this profile use USB. The [personal build](HARDWARE.md#first-installation) retains encrypted OTA.
