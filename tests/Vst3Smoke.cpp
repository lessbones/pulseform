#define NOMINMAX
#include <windows.h>
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

void check(bool result, const char* detail)
{
    if (!result) {
        std::cerr << detail << '\n';
        std::exit(1);
    }
}

template <typename Interface>
class HostObject : public Interface {
public:
    tresult PLUGIN_API queryInterface(const TUID uid, void** result) override
    {
        TUID ownId {};
        interfaceId(ownId);
        if (std::memcmp(uid, ownId, sizeof(TUID)) == 0 ||
            std::memcmp(uid, INLINE_UID_OF(FUnknown), sizeof(TUID)) == 0) {
            *result = static_cast<Interface*>(this);
            addRef();
            return kResultOk;
        }
        *result = nullptr;
        return kNoInterface;
    }

    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override { return --refs; }

private:
    virtual void interfaceId(TUID&) const = 0;
    uint32 refs = 1;
};

class Host final : public HostObject<IHostApplication> {
    void interfaceId(TUID& id) const override { std::memcpy(id, INLINE_UID_OF(IHostApplication), sizeof(id)); }

public:
    tresult PLUGIN_API getName(String128 name) override
    {
        const char16_t title[] = u"Pulseform VST3 smoke host";
        std::copy(std::begin(title), std::end(title), name);
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(TUID, TUID, void** result) override
    {
        *result = nullptr;
        return kNoInterface;
    }
};

class Events final : public HostObject<IEventList> {
    void interfaceId(TUID& id) const override { std::memcpy(id, INLINE_UID_OF(IEventList), sizeof(id)); }

public:
    Event event {};
    bool active = false;
    int32 PLUGIN_API getEventCount() override { return active ? 1 : 0; }
    tresult PLUGIN_API getEvent(int32 index, Event& out) override
    {
        if (index != 0 || !active) return kInvalidArgument;
        out = event;
        return kResultOk;
    }
    tresult PLUGIN_API addEvent(Event&) override { return kNotImplemented; }
};

class Stream final : public HostObject<IBStream> {
    void interfaceId(TUID& id) const override { std::memcpy(id, INLINE_UID_OF(IBStream), sizeof(id)); }

public:
    std::string bytes;
    std::size_t cursor = 0;

    tresult PLUGIN_API read(void* out, int32 size, int32* read) override
    {
        if (size < 0) return kInvalidArgument;
        const auto count = std::min(static_cast<std::size_t>(size), bytes.size() - cursor);
        std::memcpy(out, bytes.data() + cursor, count);
        cursor += count;
        if (read) *read = static_cast<int32>(count);
        return kResultOk;
    }

    tresult PLUGIN_API write(void* input, int32 size, int32* written) override
    {
        if (size < 0) return kInvalidArgument;
        const auto end = cursor + static_cast<std::size_t>(size);
        if (end > bytes.size()) bytes.resize(end);
        std::memcpy(bytes.data() + cursor, input, static_cast<std::size_t>(size));
        cursor = end;
        if (written) *written = size;
        return kResultOk;
    }

    tresult PLUGIN_API seek(int64 position, int32 mode, int64* result) override
    {
        if (mode == kIBSeekCur) position += static_cast<int64>(cursor);
        if (mode == kIBSeekEnd) position += static_cast<int64>(bytes.size());
        if (position < 0 || static_cast<std::size_t>(position) > bytes.size()) return kInvalidArgument;
        cursor = static_cast<std::size_t>(position);
        if (result) *result = position;
        return kResultOk;
    }

    tresult PLUGIN_API tell(int64* position) override
    {
        if (!position) return kInvalidArgument;
        *position = static_cast<int64>(cursor);
        return kResultOk;
    }
};

} // namespace

int wmain(int argc, wchar_t** argv)
{
    check(argc == 2, "Pass the VST3 binary path");
    auto library = LoadLibraryW(argv[1]);
    check(library != nullptr, "Windows loads the Pulseform module");
    auto init = reinterpret_cast<bool (*)()>(GetProcAddress(library, "InitDll"));
    auto exitDll = reinterpret_cast<bool (*)()>(GetProcAddress(library, "ExitDll"));
    auto getFactory = reinterpret_cast<IPluginFactory* (PLUGIN_API*)()>(GetProcAddress(library, "GetPluginFactory"));
    check(init && exitDll && getFactory && init(), "VST3 entry points initialise");
    auto* factory = getFactory();
    check(factory != nullptr, "VST3 factory is available");

    PClassInfo info {};
    bool found = false;
    for (int i = 0; i < factory->countClasses(); ++i)
        if (factory->getClassInfo(i, &info) == kResultOk && std::strcmp(info.category, kVstAudioEffectClass) == 0) {
            found = true;
            break;
        }
    check(found, "Factory exposes a Pulseform audio component");
    Host host;
    void* object = nullptr;
    check(factory->createInstance(info.cid, INLINE_UID_OF(IComponent), &object) == kResultOk && object,
          "VST3 component instantiates");
    auto* component = static_cast<IComponent*>(object);
    check(component->initialize(&host) == kResultOk, "VST3 component initialises with host context");
    check(component->queryInterface(INLINE_UID_OF(IAudioProcessor), &object) == kResultOk && object,
          "Component provides audio processing");
    auto* processor = static_cast<IAudioProcessor*>(object);

    constexpr int samples = 512;
    ProcessSetup setup {};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = samples;
    setup.sampleRate = 48000.0;
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    check(processor->setBusArrangements(nullptr, 0, &stereo, 1) == kResultOk &&
          processor->setupProcessing(setup) == kResultOk, "Host configures stereo audio");
    check(component->activateBus(kAudio, kOutput, 0, true) == kResultOk &&
          component->activateBus(kEvent, kInput, 0, true) == kResultOk &&
          component->setActive(true) == kResultOk && processor->setProcessing(true) == kResultOk,
          "Audio and MIDI buses activate");

    std::array<float, samples> left {}, right {};
    float* channels[] { left.data(), right.data() };
    AudioBusBuffers output {};
    output.numChannels = 2;
    output.channelBuffers32 = channels;
    ProcessContext transport {};
    transport.sampleRate = 48000;
    transport.tempo = 120;
    transport.state = ProcessContext::kTempoValid | ProcessContext::kProjectTimeMusicValid;
    ProcessData data {};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = samples;
    data.numOutputs = 1;
    data.outputs = &output;
    data.processContext = &transport;

    Events events;
    data.inputEvents = &events;
    check(processor->process(data) == kResultOk, "Host can render a stopped instance");
    check(std::all_of(left.begin(), left.end(), [](float x) { return x == 0.0f; }),
          "DAW transport stop is silent without MIDI");

    events.active = true;
    events.event.type = Event::kNoteOnEvent;
    events.event.sampleOffset = 73;
    events.event.noteOn.pitch = 45;
    events.event.noteOn.velocity = 1;
    events.event.noteOn.noteId = -1;
    check(processor->process(data) == kResultOk, "MIDI is accepted by the loaded VST3");
    const auto first = std::find_if(left.begin(), left.end(), [](float x) { return std::abs(x) > 0.00001f; });
    check(first != left.end() && (first - left.begin()) >= 73 + processor->getLatencySamples(),
          "Track 10 renders at the MIDI sample offset plus reported latency");
    events.active = false;

    Stream state;
    state.bytes = R"({"version":9,"name":"Host Loop Test","length":16,"loopStartBar":2,"tracks":{"kick":{"module":"kick","steps":[false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,true]}}})";
    check(component->setState(&state) == kResultOk, "Host restores a saved pattern");
    Stream saved;
    check(component->getState(&saved) == kResultOk && saved.bytes.find("Host Loop Test") != std::string::npos,
          "Host can save the restored pattern");
    for (int i = 0; i < 90; ++i) check(processor->process(data) == kResultOk, "Stopped render drains the earlier hit");
    transport.state |= ProcessContext::kPlaying;
    check(processor->process(data) == kResultOk &&
          std::any_of(left.begin(), left.end(), [](float x) { return std::abs(x) > 0.001f; }),
          "DAW transport starts the restored loop at Bar 2");

    TUID controllerId {};
    check(component->getControllerClassId(controllerId) == kResultOk &&
          factory->createInstance(controllerId, INLINE_UID_OF(IEditController), &object) == kResultOk && object,
          "Host creates the Pulseform editor controller");
    auto* controller = static_cast<IEditController*>(object);
    check(controller->initialize(&host) == kResultOk, "Editor controller initialises");
    check(component->queryInterface(INLINE_UID_OF(IConnectionPoint), &object) == kResultOk && object,
          "Audio component exposes its editor connection");
    auto* componentConnection = static_cast<IConnectionPoint*>(object);
    check(controller->queryInterface(INLINE_UID_OF(IConnectionPoint), &object) == kResultOk && object,
          "Editor exposes its audio connection");
    auto* editorConnection = static_cast<IConnectionPoint*>(object);
    check(componentConnection->connect(editorConnection) == kResultOk &&
          editorConnection->connect(componentConnection) == kResultOk, "Host connects editor and audio component");

    auto* view = controller->createView(ViewType::kEditor);
    check(view && view->isPlatformTypeSupported(kPlatformTypeHWND) == kResultOk,
          "Plugin creates a Windows editor view");
    const auto window = CreateWindowExW(0, L"STATIC", L"Pulseform VST3 test parent", WS_OVERLAPPEDWINDOW,
                                        0, 0, 1280, 880, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    check(window && view->attached(window, kPlatformTypeHWND) == kResultOk, "Editor attaches to a host window");
    ViewRect bounds {};
    check(view->getSize(&bounds) == kResultOk && bounds.getWidth() >= 1080 && bounds.getHeight() >= 790,
          "Editor reports a valid size");
    view->removed();
    view->release();
    DestroyWindow(window);
    editorConnection->disconnect(componentConnection);
    componentConnection->disconnect(editorConnection);
    editorConnection->release();
    componentConnection->release();
    controller->terminate();
    controller->release();

    processor->setProcessing(false);
    component->setActive(false);
    processor->release();
    component->terminate();
    component->release();
    factory->release();
    exitDll();
    FreeLibrary(library);
    std::cout << "Windows VST3 loading, stereo render, MIDI offset, host transport, state recall and editor attachment passed.\n";
}
