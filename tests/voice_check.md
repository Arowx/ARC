# Voice offline (0.10.87)

Opening the pretend microphone works, and nothing is sent. (With other players: tests/voice_test.py.)

```arc-check
game samples/netarena/netarena.c
args --audio-sim --voice-mic tone:440
do net voice open; step 30
expect net.voice.state == "ready"
expect net.voice.sending == false
expect net.voice.level > 0.7
do net voice 0b110; step 30
expect net.voice.sending == false
expect net.voice.packets_sent == 0
do net voice close; step 2
expect net.voice.state == "off"
```
