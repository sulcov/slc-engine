// SLC Engine - sound: loads WAV, OGG and MP3 files and mixes any number of them into the speakers
//
// Windows plays through waveOut (winmm). Elsewhere the mixer still runs (sounds advance and
// end on time), but nothing is heard - enough for development and the automatic test.
#pragma once
#include <string>

namespace audio {

constexpr int RATE = 44100;   // output sample rate (stereo, 16-bit)

bool init();
void shutdown();
bool hasDevice();             // false = silent (no sound card / not Windows)

bool isSoundFile(const std::string& path);   // .wav, .ogg, .mp3
// Length in seconds (0 if the file can't be read). Loads and caches the file.
float length(const std::string& path);
std::string loadError(const std::string& path);   // why a file couldn't be loaded ("" = fine)
void forget(const std::string& path);              // reload next time (the file was replaced)

// Voices: one playing instance of a sound. 0 = none.
int  play(const std::string& path, float volume, float pitch, bool loop);
void stop(int voice);
void setPaused(int voice, bool paused);
void setVolume(int voice, float volume);     // 0..any (1 = as recorded)
void setPitch(int voice, float pitch);       // 1 = normal, 2 = an octave up and twice as fast
void setLoop(int voice, bool loop);
void setPan(int voice, float pan);           // -1 left .. 0 middle .. +1 right
bool isPlaying(int voice);                   // false once it ended or was stopped
float position(int voice);                   // seconds into the sound
void setPosition(int voice, float seconds);
void stopAll();
int  voiceCount();

float masterVolume();
void setMasterVolume(float v);

// Mixes `frames` stereo frames without a device (used by the test and the silent backend).
void mixFrames(short* out, int frames);
// Peak level (0..1) of the last mixed block, for checking that something is audible.
float lastPeak();

} // namespace audio
