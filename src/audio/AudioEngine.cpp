#include "audio/AudioEngine.h"
#include "core/Log.h"
#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>
#include <AL/efx-presets.h>
#include <AL/efx.h>
#include <SDL3/SDL.h>
#include <cstring>

namespace gcs {

struct AudioEngine::Functions {
    LPALCREOPENDEVICESOFT reopen = nullptr;
    LPALCRENDERSAMPLESSOFT renderSamples = nullptr;
    LPALGENEFFECTS genEffects = nullptr;
    LPALDELETEEFFECTS deleteEffects = nullptr;
    LPALEFFECTI effecti = nullptr;
    LPALEFFECTF effectf = nullptr;
    LPALEFFECTFV effectfv = nullptr;
    LPALGENAUXILIARYEFFECTSLOTS genSlots = nullptr;
    LPALDELETEAUXILIARYEFFECTSLOTS deleteSlots = nullptr;
    LPALAUXILIARYEFFECTSLOTI sloti = nullptr;
    LPALAUXILIARYEFFECTSLOTF slotf = nullptr;
};

template <class T> static void find(ALCdevice* d, T& f, const char* name) {
    void* p = reinterpret_cast<void*>(alcGetProcAddress(d, name));
    if (!p) p = reinterpret_cast<void*>(alGetProcAddress(name));
    std::memcpy(&f, &p, sizeof f);
}

static void ALC_APIENTRY deviceEvent(ALCenum type, ALCenum kind, ALCdevice*, ALCsizei, const ALCchar*, void* changed) ALC_API_NOEXCEPT17 {
    if (type == ALC_EVENT_TYPE_DEFAULT_DEVICE_CHANGED_SOFT && kind == ALC_PLAYBACK_DEVICE_SOFT) static_cast<std::atomic<bool>*>(changed)->store(true);
}

bool AudioEngine::start(const std::string& folder, bool film, std::string& error) {
    if (!m_car.load(folder, error) || !m_world.load(folder, error) || !m_cue[0].load(folder + "menu_move.wav", error) || !m_cue[1].load(folder + "menu_accept.wav", error) || !m_cue[2].load(folder + "menu_back.wav", error) ||
        !m_cue[3].load(folder + "menu_coin.wav", error) || !m_cue[4].load(folder + "menu_level.wav", error))
        return false;
    if (!m_otherClips.load(folder, error)) return false;
    for (int k = 0; k < AudioScene::kOthers; k++) m_other[k].init(m_car.engine(), m_otherClips, k);
    m_filming = film;
    m_queued = film ? 2 : 4;
    bool good = open(error);
    if (film) return m_ready = good;
    if (!good) {
        log::warn("sound: %s. The game waits for a loudspeaker or headphones.", error.c_str());
        error.clear();
    }
    if (alcIsExtensionPresent(nullptr, "ALC_SOFT_system_events")) { // the player chooses other loudspeakers in Windows
        LPALCEVENTCONTROLSOFT control = nullptr;
        LPALCEVENTCALLBACKSOFT callback = nullptr;
        find(nullptr, control, "alcEventControlSOFT");
        find(nullptr, callback, "alcEventCallbackSOFT");
        const ALCenum type = ALC_EVENT_TYPE_DEFAULT_DEVICE_CHANGED_SOFT;
        if (control && callback && control(1, &type, ALC_TRUE)) callback(deviceEvent, &m_changed);
    }
    m_ready = true;
    m_stop = false;
    m_thread = std::thread([this] { run(); });
    return true;
}

bool AudioEngine::open(std::string& error) {
    m_functions = new Functions;
    Functions& f = *m_functions;
    ALCint wanted[] = {ALC_FREQUENCY, int(kSoundRate), ALC_MONO_SOURCES, 24, ALC_STEREO_SOURCES, 4, ALC_MAX_AUXILIARY_SENDS, 1, 0, 0, 0, 0, 0, 0, 0};
    if (m_filming) {
        LPALCLOOPBACKOPENDEVICESOFT loopback = nullptr;
        find(nullptr, loopback, "alcLoopbackOpenDeviceSOFT");
        find(nullptr, f.renderSamples, "alcRenderSamplesSOFT");
        if (loopback && f.renderSamples) m_device = loopback(nullptr);
        const ALCint extra[] = {ALC_FORMAT_CHANNELS_SOFT, ALC_STEREO_SOFT, ALC_FORMAT_TYPE_SOFT, ALC_SHORT_SOFT, ALC_HRTF_SOFT, ALC_FALSE, 0};
        std::memcpy(wanted + 8, extra, sizeof extra);
    } else {
        m_device = alcOpenDevice(nullptr);
    }
    if (m_device) m_context = alcCreateContext(m_device, wanted);
    if (!m_context || !alcMakeContextCurrent(m_context)) {
        error = m_device ? "OpenAL cannot use the sound device" : "there is no sound device";
        close();
        return false;
    }
    if (alcIsExtensionPresent(m_device, "ALC_SOFT_reopen_device")) find(m_device, f.reopen, "alcReopenDeviceSOFT");
    m_floats = alIsExtensionPresent("AL_EXT_FLOAT32");
    alGenSources(kStreams, m_source);
    for (int s = 0; s < kStreams; s++) alGenBuffers(m_queued, m_buffer[s]);
    alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
    alDopplerFactor(0); // the listener moves with the car
    if (alcIsExtensionPresent(m_device, "ALC_EXT_EFX")) {
        find(m_device, f.genEffects, "alGenEffects");
        find(m_device, f.deleteEffects, "alDeleteEffects");
        find(m_device, f.effecti, "alEffecti");
        find(m_device, f.effectf, "alEffectf");
        find(m_device, f.effectfv, "alEffectfv");
        find(m_device, f.genSlots, "alGenAuxiliaryEffectSlots");
        find(m_device, f.deleteSlots, "alDeleteAuxiliaryEffectSlots");
        find(m_device, f.sloti, "alAuxiliaryEffectSloti");
        find(m_device, f.slotf, "alAuxiliaryEffectSlotf");
        if (f.genEffects && f.deleteEffects && f.effecti && f.effectf && f.effectfv && f.genSlots && f.deleteSlots && f.sloti && f.slotf) {
            f.genEffects(1, &m_effect);
            f.genSlots(1, &m_slot);
            f.slotf(m_slot, AL_EFFECTSLOT_GAIN, 0);
            m_room = -1;
        }
    }
    bool wide = alIsExtensionPresent("AL_EXT_SOURCE_RADIUS");
    for (int s = 0; s < kStreams; s++) {
        ALuint q = m_source[s];
        if (s < kPlaces) {
            const bool talks = s >= 6 + AudioScene::kOthers;
            alSourcef(q, AL_REFERENCE_DISTANCE, talks ? 2.6f : 5.0f);
            alSourcef(q, AL_ROLLOFF_FACTOR, 1);
            if (wide) alSourcef(q, AL_SOURCE_RADIUS, talks ? 0.25f : (s < 2 || s > 5 ? 1.2f : 0.7f));
            if (m_slot) alSource3i(q, AL_AUXILIARY_SEND_FILTER, int(m_slot), 0, AL_FILTER_NULL);
        } else {
            alSourcei(q, AL_SOURCE_RELATIVE, AL_TRUE);
            alSourcef(q, AL_ROLLOFF_FACTOR, 0);
        }
    }
    if (ALenum e = alGetError()) {
        error = format("OpenAL reports error %x", unsigned(e));
        close();
        return false;
    }
    std::string name = m_filming ? "film" : alcGetString(m_device, alcIsExtensionPresent(m_device, "ALC_ENUMERATE_ALL_EXT") ? ALC_ALL_DEVICES_SPECIFIER : ALC_DEVICE_SPECIFIER);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_name = name;
    }
    ALCint rate = 0;
    alcGetIntegerv(m_device, ALC_FREQUENCY, 1, &rate);
    log::info("sound: %s, %d Hz, %s", name.c_str(), rate, alGetString(AL_VERSION));
    m_nextSlot = 0;
    for (int k = 0; k < m_queued; k++) queue(unsigned(k));
    alSourcePlayv(kStreams, m_source);
    m_connected = true;
    return true;
}

void AudioEngine::close() {
    m_connected = false;
    if (m_context) {
        if (m_source[0]) {
            alSourceStopv(kStreams, m_source);
            alDeleteSources(kStreams, m_source);
            for (int s = 0; s < kStreams; s++) alDeleteBuffers(m_queued, m_buffer[s]);
        }
        if (m_slot) m_functions->deleteSlots(1, &m_slot);
        if (m_effect) m_functions->deleteEffects(1, &m_effect);
        alcMakeContextCurrent(nullptr);
        alcDestroyContext(m_context);
    }
    if (m_device) alcCloseDevice(m_device);
    m_context = nullptr;
    m_device = nullptr;
    m_source[0] = m_slot = m_effect = 0;
    delete m_functions;
    m_functions = nullptr;
}

void AudioEngine::stop() {
    m_stop = true;
    if (m_thread.joinable()) m_thread.join();
    close();
    m_ready = false;
}

std::string AudioEngine::device() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_connected ? m_name : "";
}

void AudioEngine::steps(std::vector<CarStep>& list) {
    if (m_ready) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_newSteps.size() < 4000) m_newSteps.insert(m_newSteps.end(), list.begin(), list.end());
    }
    list.clear();
}

void AudioEngine::update(const AudioScene& scene) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_newScene = scene;
}

void AudioEngine::push(const Event& e) {
    if (!m_ready) return;
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_newEvents.size() < 64) m_newEvents.push_back(e);
}
void AudioEngine::cue(Cue c) { push({Event::Play, 0, int(c)}); }
void AudioEngine::hit(float speed, float slide, bool rear) {
    if (speed > 0.8f) push({Event::Hit, speed, rear});
    if (slide > 0.5f) push({Event::Scrape, slide, rear});
}
void AudioEngine::thunder(float distance) { push({Event::Thunder, distance, 0}); }
void AudioEngine::moved() { push({Event::Moved, 0, 0}); }

void AudioEngine::mix() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_scene = m_newScene;
        m_steps.swap(m_newSteps);
        m_events.swap(m_newEvents);
    }
    auto curve = [](float v) { return v * v; }; // half of the way on the slider sounds half as loud
    SoundVolumes& v = m_scene.volume;
    v = {curve(v.master) * 2.2f, curve(v.engine), curve(v.car), curve(v.world), curve(v.menu), curve(v.music), curve(v.voice)};
    { // whoever speaks is understood
        float speaks = 0;
        for (const TalkSound& t : m_talk) speaks = std::max(speaks, saturate(t.heard()));
        m_listen += (speaks - m_listen) * (speaks > m_listen ? 0.10f : 0.018f);
        v.engine *= 1 - 0.50f * m_listen, v.car *= 1 - 0.42f * m_listen, v.world *= 1 - 0.40f * m_listen, v.music *= 1 - 0.55f * m_listen;
    }
    m_scene.music.level *= v.music;
    std::memset(&m_buses, 0, sizeof m_buses);
    for (const Event& e : m_events) {
        switch (e.kind) {
            case Event::Play: {
                Voice& q = m_cueVoice[m_nextCue = (m_nextCue + 1) % 3];
                q.start(m_cue[std::clamp(e.number, 0, 4)]);
                q.level(0.5f);
                break;
            }
            case Event::Hit: m_car.hit(e.value, e.number > 0); break;
            case Event::Scrape: m_car.scrape(e.value); break;
            case Event::Thunder: m_world.thunder(e.value); break;
            case Event::Moved: m_car.reset(); break;
        }
    }
    m_events.clear();
    m_car.add(m_steps);
    m_steps.clear();
    m_car.render(m_buses, kSoundBlock, m_scene, m_filming);
    m_world.render(m_buses, kSoundBlock, m_scene);
    m_music.render(m_buses, kSoundBlock, m_scene);
    m_beat = m_music.beat();
    for (int i = 0; i < 8; i++) m_band[i] = m_music.bands()[i];
    for (int k = 0; k < AudioScene::kOthers; k++) m_other[k].render(m_buses.other[k], kSoundBlock, m_scene, m_scene.other[k]);
    float near[2][kSoundBlock] = {};
    for (int k = 0; k < AudioScene::kTalkers; k++) m_talk[k].render(m_buses.talk[k], near, kSoundBlock, m_scene.talk[k], m_scene.talk[k].hold ? 0.0f : v.voice * 1.5f);
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < kSoundBlock; i++) m_buses.menu[k][i] += near[k][i];
    float bell[kSoundBlock] = {};
    for (Voice& q : m_cueVoice) q.add(bell, kSoundBlock);
    for (int i = 0; i < kSoundBlock; i++) m_buses.menu[0][i] += bell[i] * v.menu, m_buses.menu[1][i] += bell[i] * v.menu;
    // The master volume, without a step
    float step = (v.master - m_volume) / float(kSoundBlock), all = m_volume;
    float* lines[12 + AudioScene::kOthers + AudioScene::kTalkers] = {m_buses.front, m_buses.rear, m_buses.wheel[0], m_buses.wheel[1], m_buses.wheel[2], m_buses.wheel[3], m_buses.cabin[0], m_buses.cabin[1], m_buses.world[0], m_buses.world[1], m_buses.menu[0], m_buses.menu[1]};
    for (int k = 0; k < AudioScene::kOthers; k++) lines[12 + k] = m_buses.other[k];
    for (int k = 0; k < AudioScene::kTalkers; k++) lines[12 + AudioScene::kOthers + k] = m_buses.talk[k];
    for (int i = 0; i < kSoundBlock; i++) {
        all += step;
        for (float* l : lines) l[i] *= all;
    }
    m_volume = v.master;
}

void AudioEngine::queue(unsigned slot) {
    mix();
    const float* mono[kPlaces] = {m_buses.front, m_buses.rear, m_buses.wheel[0], m_buses.wheel[1], m_buses.wheel[2], m_buses.wheel[3]};
    for (int k = 0; k < AudioScene::kOthers; k++) mono[6 + k] = m_buses.other[k];
    for (int k = 0; k < AudioScene::kTalkers; k++) mono[6 + AudioScene::kOthers + k] = m_buses.talk[k];
    float (*pairs[3])[kSoundBlock] = {m_buses.cabin, m_buses.world, m_buses.menu};
    float f[kSoundBlock * 2];
    int16_t h[kSoundBlock * 2];
    for (int s = 0; s < kStreams; s++) {
        int channels = s < kPlaces ? 1 : 2, n = kSoundBlock * channels;
        if (channels == 1) std::memcpy(f, mono[s], sizeof(float) * kSoundBlock);
        else
            for (int i = 0; i < kSoundBlock; i++) f[i * 2] = pairs[s - kPlaces][0][i], f[i * 2 + 1] = pairs[s - kPlaces][1][i];
        for (int i = 0; i < n; i++)
            if (!(std::fabs(f[i]) < 8)) f[i] = 0; // never send nonsense to the loudspeakers
        if (m_floats) {
            alBufferData(m_buffer[s][slot], channels == 1 ? AL_FORMAT_MONO_FLOAT32 : AL_FORMAT_STEREO_FLOAT32, f, n * int(sizeof(float)), int(kSoundRate));
        } else {
            for (int i = 0; i < n; i++) h[i] = int16_t(clamp(f[i], -1, 1) * 32767);
            alBufferData(m_buffer[s][slot], channels == 1 ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16, h, n * int(sizeof(int16_t)), int(kSoundRate));
        }
        alSourceQueueBuffers(m_source[s], 1, &m_buffer[s][slot]);
    }
    places();
}

void AudioEngine::places() {
    const AudioScene& s = m_scene;
    float face[6] = {s.forward.x, s.forward.y, s.forward.z, s.up.x, s.up.y, s.up.z};
    alListenerfv(AL_ORIENTATION, face);
    const Vec3 place[6] = {s.front, s.rear, s.wheel[0], s.wheel[1], s.wheel[2], s.wheel[3]};
    for (int i = 0; i < 6; i++) alSource3f(m_source[i], AL_POSITION, place[i].x, place[i].y, place[i].z);
    for (int k = 0; k < AudioScene::kOthers; k++) {
        const Vec3 p = m_other[k].place();
        alSource3f(m_source[6 + k], AL_POSITION, p.x, p.y, p.z);
    }
    for (int k = 0; k < AudioScene::kTalkers; k++) alSource3f(m_source[6 + AudioScene::kOthers + k], AL_POSITION, s.talk[k].place.x, s.talk[k].place.y, s.talk[k].place.z);
    echo();
}

void AudioEngine::echo() {
    if (!m_slot) return;
    float wanted = std::max(m_scene.tunnel, m_scene.town * 0.22f);
    if (m_scene.inside) wanted *= 0.45f;
    m_echo += (wanted - m_echo) * 0.03f;
    int room = m_scene.tunnel > 0.3f ? 1 : 0;
    if (room != m_room) {
        m_room = room;
        const EFXEAXREVERBPROPERTIES rooms[2] = {EFX_REVERB_PRESET_CITY_STREETS, EFX_REVERB_PRESET_DRIVING_TUNNEL};
        const EFXEAXREVERBPROPERTIES& r = rooms[room];
        Functions& f = *m_functions;
        f.effecti(m_effect, AL_EFFECT_TYPE, AL_EFFECT_EAXREVERB);
        f.effectf(m_effect, AL_EAXREVERB_DENSITY, r.flDensity);
        f.effectf(m_effect, AL_EAXREVERB_DIFFUSION, r.flDiffusion);
        f.effectf(m_effect, AL_EAXREVERB_GAIN, r.flGain);
        f.effectf(m_effect, AL_EAXREVERB_GAINHF, r.flGainHF);
        f.effectf(m_effect, AL_EAXREVERB_GAINLF, r.flGainLF);
        f.effectf(m_effect, AL_EAXREVERB_DECAY_TIME, r.flDecayTime);
        f.effectf(m_effect, AL_EAXREVERB_DECAY_HFRATIO, r.flDecayHFRatio);
        f.effectf(m_effect, AL_EAXREVERB_DECAY_LFRATIO, r.flDecayLFRatio);
        f.effectf(m_effect, AL_EAXREVERB_REFLECTIONS_GAIN, r.flReflectionsGain);
        f.effectf(m_effect, AL_EAXREVERB_REFLECTIONS_DELAY, r.flReflectionsDelay);
        f.effectfv(m_effect, AL_EAXREVERB_REFLECTIONS_PAN, r.flReflectionsPan);
        f.effectf(m_effect, AL_EAXREVERB_LATE_REVERB_GAIN, r.flLateReverbGain);
        f.effectf(m_effect, AL_EAXREVERB_LATE_REVERB_DELAY, r.flLateReverbDelay);
        f.effectfv(m_effect, AL_EAXREVERB_LATE_REVERB_PAN, r.flLateReverbPan);
        f.effectf(m_effect, AL_EAXREVERB_ECHO_TIME, r.flEchoTime);
        f.effectf(m_effect, AL_EAXREVERB_ECHO_DEPTH, r.flEchoDepth);
        f.effectf(m_effect, AL_EAXREVERB_MODULATION_TIME, r.flModulationTime);
        f.effectf(m_effect, AL_EAXREVERB_MODULATION_DEPTH, r.flModulationDepth);
        f.effectf(m_effect, AL_EAXREVERB_AIR_ABSORPTION_GAINHF, r.flAirAbsorptionGainHF);
        f.effectf(m_effect, AL_EAXREVERB_HFREFERENCE, r.flHFReference);
        f.effectf(m_effect, AL_EAXREVERB_LFREFERENCE, r.flLFReference);
        f.effectf(m_effect, AL_EAXREVERB_ROOM_ROLLOFF_FACTOR, r.flRoomRolloffFactor);
        f.effecti(m_effect, AL_EAXREVERB_DECAY_HFLIMIT, r.iDecayHFLimit);
        f.sloti(m_slot, AL_EFFECTSLOT_EFFECT, int(m_effect));
    }
    m_functions->slotf(m_slot, AL_EFFECTSLOT_GAIN, saturate(m_echo));
}

bool AudioEngine::refill() {
    ALint done = m_queued, playing = 0;
    for (int s = 0; s < kStreams; s++) {
        ALint n = 0, state = 0;
        alGetSourcei(m_source[s], AL_BUFFERS_PROCESSED, &n);
        alGetSourcei(m_source[s], AL_SOURCE_STATE, &state);
        done = std::min(done, n);
        playing += state == AL_PLAYING;
    }
    if (playing < kStreams) { // the computer was busy for too long: all streams begin again together
        if (m_ready) m_interruptions++;
        alSourceStopv(kStreams, m_source);
        for (int s = 0; s < kStreams; s++) alSourcei(m_source[s], AL_BUFFER, 0);
        for (m_nextSlot = 0; m_nextSlot < m_queued; m_nextSlot++) queue(unsigned(m_nextSlot));
        m_nextSlot = 0;
        alSourcePlayv(kStreams, m_source);
        return true;
    }
    for (int k = 0; k < done; k++) {
        for (int s = 0; s < kStreams; s++) {
            ALuint gone = 0;
            alSourceUnqueueBuffers(m_source[s], 1, &gone);
        }
        queue(unsigned(m_nextSlot));
        m_nextSlot = (m_nextSlot + 1) % m_queued;
    }
    return done > 0;
}

void AudioEngine::watchDevice(float seconds) {
    m_checked += double(seconds);
    if (m_checked < 1 && !m_changed) return;
    m_checked = 0;
    ALCint connected = 1;
    if (alcIsExtensionPresent(m_device, "ALC_EXT_disconnect")) alcGetIntegerv(m_device, ALC_CONNECTED, 1, &connected);
    bool other = m_changed.exchange(false);
    if (connected && !other) return;
    log::info(connected ? "sound: Windows uses another device now" : "sound: the device is gone");
    if (m_functions->reopen && m_functions->reopen(m_device, nullptr, nullptr)) {
        std::string name = alcGetString(m_device, alcIsExtensionPresent(m_device, "ALC_ENUMERATE_ALL_EXT") ? ALC_ALL_DEVICES_SPECIFIER : ALC_DEVICE_SPECIFIER);
        log::info("sound: %s", name.c_str());
        std::lock_guard<std::mutex> lock(m_mutex);
        m_name = name;
    } else if (!connected) {
        close(); // run() opens it again when there is one
    }
}

void AudioEngine::run() {
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH);
    uint64_t last = SDL_GetTicksNS();
    while (!m_stop) {
        if (!m_context) { // no loudspeaker: look for one every two seconds
            for (int i = 0; i < 20 && !m_stop && !m_changed; i++) SDL_Delay(100);
            m_changed = false;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_newSteps.clear();
                m_newEvents.clear();
            }
            std::string error;
            if (!m_stop) open(error);
            last = SDL_GetTicksNS();
            continue;
        }
        uint64_t begin = SDL_GetTicksNS();
        bool worked = refill();
        uint64_t end = SDL_GetTicksNS();
        if (worked) m_share = m_share + (float(double(end - begin) / 1e7) - m_share) * 0.05f;
        watchDevice(float(double(end - last) / 1e9));
        last = end;
        SDL_Delay(worked ? 1 : 2);
    }
}

void AudioEngine::film(double seconds, std::vector<int16_t>& out) {
    if (!m_ready || !m_filming) return;
    m_due += seconds * double(kSoundRate);
    while (m_due >= kSoundBlock) {
        m_due -= kSoundBlock;
        refill();
        size_t n = out.size();
        out.resize(n + kSoundBlock * 2);
        m_functions->renderSamples(m_device, &out[n], kSoundBlock);
    }
}

} // namespace gcs
