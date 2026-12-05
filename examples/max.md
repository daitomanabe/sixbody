# Max / Ableton / openFrameworks

Select the SIXBODY simulation device (not built yet) in Max Audio Status. Use `[dac~ 1 2 3 4 5 6]` with six independent signals and gain initially zero. OSC messages can be generated using `oscformat` and `udpsend 127.0.0.1 9000` after the control server is implemented. Do not select a raw hardware sink.

Ableton Live: choose SIXBODY simulation as output, enable mono channels 1–6 in Output Config, route six tracks to the corresponding external outputs. Start muted.

openFrameworks: configure `ofSoundStreamSettings.numOutputChannels = 6`, explicitly select the simulation device, then fill interleaved `ofSoundBuffer` channels. See `of_audio_example.cpp` for an illustrative callback. Physical output requires separate approval and a verified backend.
