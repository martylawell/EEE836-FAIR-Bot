F.A.I.R. ROBOT CONTROL CENTRE — ONE-SCREEN VERSION (with Pi speaker / push-to-talk)

1. Open this folder in Visual Studio Code.
2. Serve it from a local web server — do NOT double-click index.html, because the
   microphone-to-Pi audio (pcm-worklet.js) needs http://localhost.
   In VS Code: Terminal > New Terminal, then run:   py -m http.server 8000
   Then open http://localhost:8000 in Chrome. (VS Code Live Server on port 5500 also works.)
   Keep index.html, pcm-worklet.js and the images folder together.
3. At typical laptop dimensions such as 1366 x 768 or 1440 x 900, the full dashboard fits without page scrolling at browser 100% zoom.
4. Left column: camera + sensor readings on video, detection warning, camera selector / Pi URL.
5. Right column: sensor/detection test buttons, robot data settings, voice communication, next-of-kin placeholder.
6. Bottom: camera and microphone states.

PI SPEAKER (push-to-talk)
- Copy speaker_test.py and pi_audio_receiver.py to the Raspberry Pi.
- On the Pi:  python pi_audio_receiver.py --device plughw:2,0 --pin YOURPIN
  (use the card number shown by "aplay -l").
- On the page: open "Speaker connection settings", enter ws://PI_IP:8766 and the same PIN,
  click CONNECT SPEAKER, then ENABLE MIC, then press and hold the yellow button to talk.
- Without the Pi connected, the mic still works as a local test ("Active (local test only)").
- Full wiring and Pi setup steps are in the FAIR_Robot_Live_Audio README.md.

If you open the page in a narrow window, mobile screen or at a large browser zoom, scrolling remains enabled for accessibility.

IMPORTANT: The camera and microphone local tests continue to work without Raspberry Pi hardware. Live gas sensor values are raw and not safety-certified. Audio to the Pi is unencrypted — local network only.
