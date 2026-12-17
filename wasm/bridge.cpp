/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (PILSNER-23), Tom Dread (WebAssembly bridge) */
#include "Engine.h"
#include <cstdio>
#include <cstring>
#include <cmath>

using namespace pl;
#define API(name) extern "C" __attribute__((export_name("pilsner23_" #name)))

struct State {
    Engine dsp;
    Transport clock;
    float sr;
    int preset = 0;
    bool training = false;
    char speech[192] = {};
    int shiftWindow = 0;

    bool explain(const char *msg) {
        if (training) snprintf(speech, sizeof speech, "%s", msg);
        return training;
    }
    void run(bool start) {
        if (start && !clock.playing) clock.ppq = 0;
        clock.playing = start;
    }
    void render(float *l, float *r, int n) {
        clock.bpm = bpmOf(dsp.getParam(P_TEMPO));
        dsp.process(l, r, n, clock);
        if (clock.playing) clock.ppq += n * clock.bpm / (60.0 * sr);
    }
    void panic() {
        run(false);
        float values[NPARAM];
        for (int i = 0; i < NPARAM; ++i) values[i] = dsp.getParam(i);
        dsp.prepare(sr);
        for (int i = 0; i < NPARAM; ++i) dsp.setParam(i, values[i]);
        for (int ch = 0; ch < NCH; ++ch) {
            dsp.rec[ch] = false;
            dsp.setParam(P_SH1_CYCLE + 3 * ch, 0);
        }
    }
};

API(preset_count) int presetCount(State *) { return factoryPresets().size(); }
API(preset_name) int presetName(State *s, int i, char *out, int cap) {
    if (i < 0 || i >= presetCount(s) || cap <= 0) return 0;
    snprintf(out, cap, "%s", factoryPresets()[i].name);
    return strlen(out);
}
API(load_preset) void loadPreset(State *s, int i) {
    if (i < 0 || i >= presetCount(s) || s->explain("Preset loads voices, loops and patch cables")) return;
    const auto &p = factoryPresets()[i];
    s->preset = i;
    float values[NPARAM];
    presetValues(p, values);
    for (int k = 0; k < NPARAM; ++k) s->dsp.setParam(k, values[k]);
    Patch patch;
    for (const auto &c : p.cables) patch.add(c[0], c[1], c[2]);
    s->dsp.setPatch(patch);
    for (int ch = 0; ch < NCH; ++ch) {
        s->dsp.rec[ch] = false;
        auto &loop = s->dsp.loops[ch];
        loop.clear();
        for (const auto &hit : p.loops[ch]) loop.add(hit.first, hit.second);
    }
}

API(new) State *create(float sr) {
    auto s = new (malloc(sizeof(State))) State();
    s->sr = sr >= 8000 && sr <= 384000 ? sr : 48000;
    s->dsp.prepare(s->sr);
    loadPreset(s, 0);
    return s;
}
API(free) void destroy(State *s) {
    if (s) { s->~State(); free(s); }
}
API(param_count) int paramCount(State *) { return NPARAM; }
API(get_param) float getParam(State *s, int p) {
    return p >= 0 && p < NPARAM ? s->dsp.getParam(p) : 0;
}
API(format_param) int format(State *s, int p, char *out, int cap) {
    if (p < 0 || p >= NPARAM || cap <= 0) return 0;
    char value[48];
    paramText(p, getParam(s, p), value, sizeof value);
    snprintf(out, cap, "%s: %s", PARAMS[p].name, value);
    return strlen(out);
}
API(touch_param) void touch(State *s, int p) {
    if (s->training) format(s, p, s->speech, sizeof s->speech);
}
API(set_param) void setParam(State *s, int p, float v, int user) {
    if (p < 0 || p >= NPARAM || !__builtin_isfinite(v)) return;
    if (user && s->training) return touch(s, p);
    s->dsp.setParam(p, v < 0 ? 0 : v > 1 ? 1 : v);
}
API(set_training) void training(State *s, int on) {
    s->training = on;
    snprintf(s->speech, sizeof s->speech, "Training Mode %s", on ? "on" : "off");
}
API(shift) void shift(State *s, int down) {
    if (!down) return;
    if (s->shiftWindow > 0) {
        training(s, !s->training);
        s->shiftWindow = 0;
    } else s->shiftWindow = int(0.45f * s->sr);
}
API(sysex) int pending(State *s, int, int, int) { return s->speech[0] ? 0 : -1; }
API(announcement) int announce(State *s, char *out, int cap) {
    if (cap <= 0) return 0;
    snprintf(out, cap, "%s", s->speech);
    s->speech[0] = 0;
    return strlen(out);
}
API(set_run) void setRun(State *s, int on) {
    if (!s->explain("Run starts and stops all four loops")) s->run(on);
}
API(set_rec) void record(State *s, int ch, int on) {
    if (ch < 0 || ch >= NCH || s->explain("Record starts the clock and overdubs this loop")) return;
    s->dsp.rec[ch] = on;
    if (on) s->run(true);
}
API(clear_loop) void clearLoop(State *s, int ch) {
    if (ch >= 0 && ch < NCH && !s->explain("Clear erases this loop")) s->dsp.loops[ch].clear();
}
API(trigger) void trigger(State *s, int ch, float velocity, int user) {
    if (ch < 0 || ch >= NCH || !(velocity > 0)) return;
    if (user && s->training) {
        snprintf(s->speech, sizeof s->speech, "%s trigger, MIDI note %d", CH_NAME[ch], CH_NOTE[ch]);
        return;
    }
    if (velocity > 1) velocity = 1;
    // REC and a pad (or MIDI) can land before the first render block, when
    // Engine::hit does not yet have a running transport to record against.
    if (s->clock.playing && s->clock.ppq == 0 && s->dsp.rec[ch])
        s->dsp.loops[ch].add(0, velocity);
    s->dsp.hit(ch, velocity);
}

API(add_cable) void connect(State *s, int src, int dst) {
    if (s->explain("Connect a nickel output to a brass input")) return;
    Patch p = s->dsp.getPatch();
    if (p.add(src, dst, p.n % 6)) s->dsp.setPatch(p);
}
API(remove_input_cable) void unplug(State *s, int dst) {
    if (s->explain("Remove the most recent cable on this input")) return;
    Patch p = s->dsp.getPatch();
    for (int i = p.n - 1; i >= 0; --i) {
        if (p.c[i].dst != dst) continue;
        p.removeAt(i);
        s->dsp.setPatch(p);
        break;
    }
}
API(clear_cables) void clearCables(State *s) {
    if (!s->explain("Unplug all removes every cable")) s->dsp.setPatch(Patch{});
}
API(get_cables) int cables(State *s, uint8_t *out, int cap) {
    const auto &p = s->dsp.getPatch();
    int n = 0;
    for (; n < p.n && n < cap; ++n) {
        *out++ = p.c[n].src;
        *out++ = p.c[n].dst;
        *out++ = p.c[n].colour;
    }
    return n;
}

// Four fixed records. Count followed by up to 96 (beat * 4096 LE, velocity) triples.
constexpr int STRIDE = 1 + MAXHIT * 3, PROGRAM = STRIDE * NCH;
API(get_program) int program(State *s, uint8_t *out, int cap) {
    if (cap < PROGRAM) return 0;
    memset(out, 0, PROGRAM);
    for (const auto &loop : s->dsp.loops) {
        out[0] = loop.n;
        for (int i = 0; i < loop.n; ++i) {
            int pos = int(loop.pos[i] * 4096);
            out[i*3+1] = pos;
            out[i*3+2] = pos >> 8;
            out[i*3+3] = std::round(loop.vel[i] * 255);
        }
        out += STRIDE;
    }
    return PROGRAM;
}
API(set_program) void restore(State *s, const uint8_t *in, int len) {
    if (len != PROGRAM) return;
    for (int ch = 0; ch < NCH; ++ch) if (in[ch * STRIDE] > MAXHIT) return;
    for (auto &loop : s->dsp.loops) {
        loop.n = in[0];
        for (int i = 0; i < loop.n; ++i) {
            loop.pos[i] = (in[i*3+1] + 256 * in[i*3+2]) / 4096.0f;
            loop.vel[i] = in[i*3+3] / 255.0f;
        }
        in += STRIDE;
    }
}

struct Midi { int frame; uint8_t len, status, note, velocity; };
API(process) int process(State *s, float *l, float *r, int n, const Midi *events, int count, void *, int) {
    if (s->shiftWindow > 0) s->shiftWindow -= n;
    int cursor = 0;
    bool reset = false;
    for (int i = 0; i < count; ++i) {
        const auto &m = events[i];
        if (m.frame >= n || m.len < 3) continue;
        if (m.frame > cursor) {
            s->render(l + cursor, r + cursor, m.frame - cursor);
            cursor = m.frame;
        }
        if ((m.status & 240) == 144) {
            trigger(s, m.note - 36, m.velocity / 127.0f, 1);
            reset = false;
        }
        if (!reset && (m.status & 240) == 176 && (m.note == 120 || m.note == 123)) {
            s->panic();
            reset = true;
        }
    }
    s->render(l + cursor, r + cursor, n - cursor);
    return 0;
}
API(status) void status(State *s, uint8_t *out) {
    out[0] = s->clock.playing;
    out[1] = s->preset;
    out[2] = 0;
    out[3] = s->training;
    out[4] = s->dsp.registerBits();
    out[5] = s->dsp.registerBits() >> 8;
    out[6] = std::round((1 + s->dsp.srcNow[S_LFO].load()) * 127);
    out[7] = 0;
    for (int ch = 0; ch < NCH; ++ch) {
        if (s->dsp.rec[ch]) out[2] |= 1 << ch;
        out[8 + ch] = std::round(s->dsp.envNow[ch].load() * 255);
        float phase = s->dsp.loopPhase[ch].load();
        out[12 + ch] = phase < 0 ? 0 : int(phase * 255);
    }
}
