# Wake word in Home Assistant

Mimo starts in push-to-talk mode. **Enabling wake detection sends microphone audio to Home Assistant while Mimo waits, including during display sleep.** The amber dot marks that waiting state. Audio may include other people nearby. Use a trusted connection and check the privacy settings of your chosen providers.

1. Configure a wake word provider and phrase in Home Assistant, for example openWakeWord with Hey Jarvis. Select the provider for the assistant that has your working speech recognition and speech synthesis services. The word comes from Home Assistant and is independent of the device name.
2. On a Mac, run `make voice-check` to inspect the selected assistant without opening the microphone. Run `make dev-voice` and press **W**. This choice lasts for the current launch.
3. On a paired 1.75C, swipe left, tap the connection row at the bottom, then tap **Wake word off**. The device remembers the choice. Both personal and factory builds support this setting.
4. Say the configured phrase followed by a request. Mimo wakes for the same Assist run, plays the reply, then waits again. Tap the face to speak manually or interrupt a response.
5. Disable wake detection with the same control. To stop an active conversation as well, use **Mute**. Unmuting restores the selected mode. Setup screens block voice activation.

![Device controls during a simulated Assist connection](../assets/wake-word.png)

When Home Assistant disconnects the microphone stops. After reconnection an enabled device resumes waiting. Quiet wake timeouts start another run. An error while waiting disables wake detection to avoid a retry loop. Check the provider, try push-to-talk and re-enable detection after correcting the problem. On a Mac, the 20-second speech limit begins at detection.

The offline simulator and setup preview never capture audio. The desktop tests exercise the WebSocket stages and audio stream with a local fixture. Validate recognition, speaker echo, reconnection, privacy indicators and bandwidth on real hardware before leaving a device unattended.
