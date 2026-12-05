// Example for a VERIFIED SIXBODY SIMULATION device only.
// Select the simulator in the server configuration before booting.
// No physical hardware output is authorized by this example.
s.options.numOutputBusChannels = 6;
s.options.sampleRate = 48000;
s.reboot;
// Evaluate only after verifying simulator selection and server boot.
// Six independent signals; default amplitude zero.
(
SynthDef(\sixbodySim, { |amp=0|
    var sig = SinOsc.ar([101, 113, 127, 139, 151, 163]) * amp;
    Out.ar(0, sig);
}).add;
)
// x = Synth(\sixbodySim); // silent by default
// x.free;
