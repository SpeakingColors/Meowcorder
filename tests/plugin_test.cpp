// Headless checks of the plugin glue: record (now, on input, pre-roll), edit, undo, play back, files, state.
// No window and no host. Run: build the MeowcorderPluginTest target and execute it.
#include "plugin/PluginProcessor.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf ("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static void setParam (MeowcorderProcessor& p, const char* id, float v) { auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); }

static void feed (MeowcorderProcessor& p, float amp, int seconds100, float freq = 440.f, double sr = 48000.0)
{
    juce::AudioBuffer<float> b (2, 480); juce::MidiBuffer m; static double ph = 0;
    for (int blk = 0; blk < seconds100; ++blk)
    {
        for (int i = 0; i < 480; ++i) { const float v = amp * (float) std::sin (ph); ph += 2 * juce::MathConstants<double>::pi * freq / sr; b.setSample (0, i, v); b.setSample (1, i, v); }
        p.processBlock (b, m);
        juce::Thread::sleep (2);
    }
    juce::Thread::sleep (40);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    MeowcorderProcessor p; p.prepareToPlay (48000.0, 480);

    // 1. record "now": 0.5 s of sine, plus the pre-roll that was already heard
    feed (p, 0.5f, 20);                                   // 0.2 s heard, not recording
    p.takeMode = MeowcorderProcessor::takeReplace;
    CHECK (p.startRecording (MeowcorderProcessor::startNow));
    feed (p, 0.5f, 50);                                   // 0.5 s recorded
    CHECK (p.recState() == MeowcorderProcessor::recRecording);
    p.stopRecording();
    const double sec = (double) p.ed.audio.frames() / 48000.0;
    CHECK (sec > 0.6 && sec < 0.8);                       // 0.5 s + about 0.2 s of pre-roll (default 200 ms)
    CHECK (p.ed.audio.peak (0, p.ed.audio.frames()) > 0.45f);
    CHECK (p.recState() == MeowcorderProcessor::recOff);

    // 2. record on input: silence first, nothing may be recorded until the level passes the threshold
    p.takeMode = MeowcorderProcessor::takeReplace;
    CHECK (p.startRecording (MeowcorderProcessor::startOnInput));
    feed (p, 0.0f, 20);
    CHECK (p.recState() == MeowcorderProcessor::recArmed);
    CHECK (p.recordedSeconds() < 1e-6);
    feed (p, 0.5f, 30);
    CHECK (p.recState() == MeowcorderProcessor::recRecording);
    p.stopRecording();
    CHECK (p.ed.audio.frames() > 0 && p.ed.audio.frames() < (size_t) (48000 * 0.6));   // started at the sound, not at the silence

    // 3. take modes: append makes it longer
    const size_t before = p.ed.audio.frames();
    p.takeMode = MeowcorderProcessor::takeAppend;
    p.startRecording (MeowcorderProcessor::startNow); feed (p, 0.3f, 20); p.stopRecording();
    CHECK (p.ed.audio.frames() > before);

    // 4. edit and undo
    p.ed.setSelection (0, p.ed.audio.frames()); const float pk0 = p.ed.audio.peak (0, p.ed.audio.frames());
    float prm[mc::kMaxOpParams]; mc::defaultParams (mc::opGain, prm); prm[0] = -6.0f;
    CHECK (p.ed.apply (mc::opGain, prm)); p.audioChanged();
    CHECK (p.ed.audio.peak (0, p.ed.audio.frames()) < pk0 * 0.6f);
    p.ed.undo(); p.audioChanged();
    CHECK (std::fabs (p.ed.audio.peak (0, p.ed.audio.frames()) - pk0) < 1e-6f);

    // 5. playback comes out of the processor
    p.ed.setCursor (15000);                               // after the silent pre-roll at the start of the take
    p.play(); CHECK (p.isPlaying());
    juce::AudioBuffer<float> out (2, 480); juce::MidiBuffer m; out.clear();
    setParam (p, "monitor", 0.f);                         // muted input: only playback is heard
    p.processBlock (out, m);
    CHECK (out.getMagnitude (0, 480) > 0.05f);
    for (int i = 0; i < 480; ++i) CHECK (std::isfinite (out.getSample (0, i)));
    p.stopPlayback();

    // 6. WAV round trip
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("meowcorder_test.wav");
    juce::String err; CHECK (p.saveWav (f, 24, err));
    MeowcorderProcessor q; q.prepareToPlay (48000.0, 480);
    CHECK (q.loadFile (f, err)); CHECK (q.ed.audio.frames() == p.ed.audio.frames());
    CHECK (std::fabs (q.ed.audio.peak (0, q.ed.audio.frames()) - p.ed.audio.peak (0, p.ed.audio.frames())) < 1e-3f);
    f.deleteFile();
    CHECK (! q.loadFile (juce::File ("/definitely/not/here.wav"), err));

    // 7. state keeps parameters and settings, ignores nonsense
    setParam (p, "threshold", -30.f); p.exportBits = 16; p.uiScalePercent = 125;
    juce::MemoryBlock mb; p.getStateInformation (mb);
    MeowcorderProcessor r; r.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (std::fabs (r.apvts.getRawParameterValue ("threshold")->load() - (-30.f)) < 0.2f); CHECK (r.exportBits == 16); CHECK (r.uiScalePercent == 125);
    r.setStateInformation ("garbage", 7); CHECK (r.exportBits == 16);

    // 8. count-in: four clicks are heard, then recording starts by itself and records what comes in afterwards
    setParam (p, "tempo", 240.f); setParam (p, "monitor", 0.f); p.takeMode = MeowcorderProcessor::takeReplace;           // 240 bpm: the count-in is 1 s
    CHECK (p.startRecording (MeowcorderProcessor::startCountIn)); CHECK (p.recState() == MeowcorderProcessor::recCountIn);
    {
        juce::AudioBuffer<float> o (2, 480); juce::MidiBuffer mm; float e = 0;
        for (int k = 0; k < 5; ++k) { o.clear(); p.processBlock (o, mm); e += o.getMagnitude (0, 480); }
        CHECK (e > 0.1f);                                                                                                // the click is audible even with the monitor off
    }
    feed (p, 0.0f, 80);                                                                                                  // 0.8 s: still counting
    CHECK (p.recState() == MeowcorderProcessor::recCountIn);
    feed (p, 0.0f, 30);                                                                                                  // the count-in ends, recording starts
    CHECK (p.recState() == MeowcorderProcessor::recRecording);
    feed (p, 0.5f, 50); p.stopRecording();
    CHECK (p.ed.audio.frames() > (size_t) (48000 * 0.4) && p.ed.audio.frames() < (size_t) (48000 * 0.9));                // only what came after the count-in
    CHECK (p.startRecording (MeowcorderProcessor::startCountIn)); p.stopRecording(); CHECK (p.recState() == MeowcorderProcessor::recOff);   // stopping during the count-in cancels

    // 9. mono takes: left plus right
    { mc::Audio a; a.sr = 48000.0; a.resize (4); a.ch[0][0] = 0.5f; a.ch[1][0] = -0.1f; a.ch[0][1] = 1.f; a.ch[1][1] = 1.f; MeowcorderProcessor::toMono (a);
      CHECK (std::fabs (a.ch[0][0] - 0.2f) < 1e-6f && a.ch[0][0] == a.ch[1][0] && std::fabs (a.ch[0][1] - 1.f) < 1e-6f); }

    // 10. preview: the processed copy is played, the real sound stays as it was
    {
        mc::Audio quiet = p.ed.audio; for (auto& c : quiet.ch) for (float& x : c) x *= 0.1f; const float real = p.ed.audio.peak (0, p.ed.audio.frames());
        setParam (p, "monitor", 0.f); p.startPreview (quiet, 15000, 30000); CHECK (p.isPlaying() && p.isPreviewing());
        juce::AudioBuffer<float> o (2, 480); juce::MidiBuffer mm; o.clear(); p.processBlock (o, mm); const float quietMag = o.getMagnitude (0, 480);
        CHECK (quietMag > 0.001f && quietMag < 0.08f);
        p.endPreview(); CHECK (! p.isPlaying() && ! p.isPreviewing()); CHECK (std::fabs (p.ed.audio.peak (0, p.ed.audio.frames()) - real) < 1e-9f);
        p.ed.setCursor (15000); p.play(); o.clear(); p.processBlock (o, mm); CHECK (o.getMagnitude (0, 480) > 0.1f);          // back to the real sound
        p.stopPlayback();
    }

    // 11. tempo sync: a click train at 120 bpm, the Tempo knob says 240 (no host here), so it must play twice as fast
    {
        MeowcorderProcessor s; s.prepareToPlay (48000.0, 480); mc::Audio a; a.sr = 48000.0; a.resize (48000 * 4);
        for (int b = 0; b < 8; ++b) for (int i = 0; i < 600; ++i) a.ch[0][(size_t) (b * 24000 + i)] = a.ch[1][(size_t) (b * 24000 + i)] = 0.9f * std::exp (-i / 120.f) * (i % 2 ? 1.f : -1.f);
        s.ed.load (a); s.audioChanged(); setParam (s, "monitor", 0.f); setParam (s, "tempo", 240.f);
        CHECK (std::fabs (s.soundTempo() - 120.0) < 3.0);
        s.syncOn = false; CHECK (s.syncRatio() == 1.0);
        s.syncOn = true; const double r = s.syncRatio(); CHECK (r > 1.9 && r < 2.1);
        s.ed.setCursor (0); s.play(); CHECK (s.isPlaying() && s.isPreviewing());
        juce::AudioBuffer<float> o (2, 480); juce::MidiBuffer mm; float e = 0; double last = 0;
        for (int k = 0; k < 100; ++k) { o.clear(); s.processBlock (o, mm); e += o.getMagnitude (0, 480); last = s.playheadFrames(); }       // 1 s of audio
        CHECK (e > 0.1f); CHECK (last > 90000.0 && last < 102000.0);                                                                       // 1 s at double speed = 2 s of the original
        s.stopPlayback(); s.audioChanged(); CHECK (s.playheadFrames() <= 48000.0 * 4.0);
        s.syncOn = false; s.ed.setCursor (0); s.play(); CHECK (! s.isPreviewing());
    }

    // 12. play rules: Space starts from where it stopped, the Play button from the cursor
    {
        MeowcorderProcessor s; s.prepareToPlay (48000.0, 480); mc::Audio a; a.sr = 48000.0; a.resize (48000 * 2); for (size_t i = 0; i < a.frames(); ++i) a.ch[0][i] = a.ch[1][i] = 0.3f * (float) std::sin (0.05 * (double) i);
        s.ed.load (a); s.audioChanged(); setParam (s, "monitor", 0.f);
        s.playSpan (30000.0, 96000.0, 0.0); CHECK (s.isPlaying() && std::fabs (s.playheadFrames() - 30000.0) < 1.0);
        s.playSpan (-5.0, 1e9, 0.0); CHECK (s.playheadFrames() >= 0.0 && s.playheadFrames() <= 1.0);              // out of range is clamped
        juce::AudioBuffer<float> o (2, 480); juce::MidiBuffer mm; o.clear(); s.processBlock (o, mm); CHECK (o.getMagnitude (0, 480) > 0.05f);
        s.stopPlayback(); juce::MemoryBlock mb; s.powerSave = true; s.showHits = false; s.ditherSave = false; s.playStartRule[1] = 1; s.playAgainRule[2] = 1; s.getStateInformation (mb);
        MeowcorderProcessor r; r.setStateInformation (mb.getData(), (int) mb.getSize()); CHECK (r.powerSave && ! r.showHits && ! r.ditherSave && r.playStartRule[1] == 1 && r.playAgainRule[2] == 1);   // settings are saved
    }

    // 13. drag out: a WAV of the selection (or everything) is written for the host or a folder
    {
        MeowcorderProcessor s; s.prepareToPlay (48000.0, 480); mc::Audio a; a.sr = 48000.0; a.resize (48000); for (size_t i = 0; i < a.frames(); ++i) a.ch[0][i] = a.ch[1][i] = 0.3f * (float) std::sin (0.05 * (double) i);
        s.ed.load (a); s.audioChanged(); juce::String err;
        const auto all = s.makeDragFile(); CHECK (all.existsAsFile() && all.hasFileExtension ("wav")); MeowcorderProcessor q; q.prepareToPlay (48000.0, 480); CHECK (q.loadFile (all, err) && q.ed.audio.frames() == 48000);
        s.ed.setSelection (1000, 5000); const auto part = s.makeDragFile(); CHECK (part != all && q.loadFile (part, err) && q.ed.audio.frames() == 4000);       // the selection only
        s.soundName = "bad/name: *?"; const auto odd = s.makeDragFile(); CHECK (odd.existsAsFile() && odd.getFileName().containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_.()")); 
        all.deleteFile(); part.deleteFile(); odd.deleteFile(); MeowcorderProcessor e; CHECK (e.makeDragFile() == juce::File());                                   // nothing to drag
    }

    if (! fails) std::puts ("meowcorder_plugin_test: all passed");
    return fails ? 1 : 0;
}
