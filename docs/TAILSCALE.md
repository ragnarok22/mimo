# Mimo away from home

The experimental `tailscale.yaml` profile runs a third-party Tailscale client on the ESP32-S3. It extends the personal image with [ESPHome Tailscale](https://github.com/Csontikka/esphome-tailscale/tree/aefca52d892d42d6f39018a3b3a05cec6e0824f6) and its bundled MicroLink stack. The default, QR and simulator builds do not fetch or run this component.

**Home Assistant initiates the connection to Mimo.** The Home Assistant host needs an outbound route to the device on your tailnet. A phone that can open the dashboard remotely only tests the reverse direction. Mimo still needs usable 2.4 GHz Wi-Fi with internet access wherever you take it.

## Prepare a personal device

1. Confirm the flash capacity and board model in [Hardware](HARDWARE.md#first-installation). Run `make setup` and configure your Wi-Fi details in the ignored `secrets.yaml`. Keep the generated ESPHome encryption key and fallback password.
2. Join the Home Assistant host to the same tailnet. Check routing from the Home Assistant environment itself, especially with a container or userspace-only proxy. Limit access in your [tailnet policy](https://tailscale.com/kb/1337/policy-syntax) to the Home Assistant host reaching Mimo on TCP 6053. Keep the ESPHome API off the public internet.
3. Create a short-lived, single-use [auth key](https://tailscale.com/kb/1085/auth-keys) for this device. Use a persistent node with narrowly scoped access. Add the key under `tailscale_auth_key` in `secrets.yaml`. Keep it out of shell history, screenshots and issue reports.
4. Build and install over USB. Substitute your port below.

   ```sh
   make build-tailscale
   make flash-tailscale PORT=/dev/cu.usbmodem101
   ```

5. Approve the new **mimo-vpn** machine if required by your tailnet. On the face, swipe left and tap the bottom connection row. The device page shows the assigned Tailscale IPv4 address while the tunnel is up. The status below **Home Assistant** independently indicates the voice connection.

<img src="../assets/tailscale.png" alt="Simulated Spanish device page with a sample Tailscale address above Home Assistant status" width="290">

6. In Home Assistant, add the [ESPHome integration](https://www.home-assistant.io/integrations/esphome/) using that address, port **6053** and the ESPHome `api_key` from step 1. For an existing integration, reconfigure its host address. Automatic local discovery can select a LAN address that stops working when you travel.
7. Check **Tailscale connected**, **Tailscale IP**, **Home Assistant connection route** and the key expiry warning in the device diagnostics. Try push-to-talk first. [Server wake detection](WAKE-WORD.md) streams audio while waiting, even when the display sleeps. Keep it off on metered connections unless you intend to use that bandwidth.

## Travel, updates and recovery

- Try a separate 2.4 GHz hotspot before leaving. If the stored Wi-Fi is unavailable, use the personal **Mimo Setup** fallback network and its `fallback_password` to configure the new network at [192.168.4.1](http://192.168.4.1/). Hotel networks that require interactive sign-in may require a travel router.
- If there is no tailnet address, verify internet access, time synchronization, node approval and key expiry. If the address appears but Assist is disconnected, check the configured host, outbound route from Home Assistant, permission to reach TCP 6053 and the ESPHome key. The route diagnostic can help distinguish LAN, direct peer and relayed traffic.
- Use `make ota-tailscale HOST=mimo-vpn.local` on the local network or flash over USB to keep this profile. Plain `make ota` builds the standard personal image. Keep USB recovery available. Remote OTA is outside the tested path.
- The personal firmware contains credentials, including the enrollment key. The device keeps its node identity in flash. Keep build outputs private. Revoke the node and erase device storage before giving the board to someone else. Use `make flash-factory` for a fresh shared unit. Re-enrollment after erasing the device requires a fresh key.

## What has been tested

The 1.75C firmware builds with ESPHome 2026.11.3. CI compiles with an inert placeholder. The native simulator verifies displaying and clearing a sample address. Component telemetry is disabled and DERP certificate verification is enabled. The component still contacts Tailscale for coordination.

Real enrollment, PSRAM headroom while speaking, reconnection after switching Wi-Fi, direct and relayed voice latency, and recovery after key expiry need physical validation. To test your server from a Mac first, join the Mac to your tailnet and use a reachable Home Assistant URL with `make voice-check` and `make dev-voice`. This exercises the Mac's network path. The ESP32 client runs only in the optional firmware.
