/*
  ==============================================================================
    au_settings_check.mm

    Hosts the built Biltroy Scope Audio Unit and checks that a change to a
    setting no automation parameter carries reaches the host. The unit tests
    show the processor reports such a change; this shows what JUCE's AU
    wrapper then tells the host, through the shipped bundle and with no hook
    in it: the check opens Scope's own window and presses Match in it.

    It uses only what a host has (AudioToolbox and the AU's Cocoa view), so it
    is built without JUCE. tools/au-check/run.sh builds and runs it.

    What a DAW then does (its save prompt, its undo entry) can't be seen here.

    Usage: au_settings_check "<path>/Biltroy Scope.component"
    Exit code: 0 passed, 1 a check failed, 2 it couldn't run.
  ==============================================================================
*/

#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <Cocoa/Cocoa.h>

#include <cstdio>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
constexpr double kWaitSeconds   = 10.0;   // the most a check waits for something to happen
constexpr double kSettleSeconds = 1.0;    // long enough for a wrong report to show up
constexpr double kSteadySeconds = 0.3;    // three times as long as the window takes to save its own state
constexpr double kPumpSeconds   = 0.02;
constexpr int    kMaxViewDepth  = 12;

constexpr SInt32 kLoadedPresetNumber = -1;   // a user's preset or a project: AudioUnitSDK's RestoreState
constexpr SInt32 kEditedPresetNumber = 0;    // Scope's one program, the wrapper's current preset after an edit

NSString* const kEditsParamName = @"Settings edits";   // Source/Plugin/ProjectEdits.h
NSString* const kPresetName     = @"Untitled";         // BiltroyScopeProcessor::kProgramName
NSString* const kUserPresetName = @"AU check";         // one a user might give
NSString* const kPressedButton  = @"Match";
NSString* const kStateKey       = @"jucePluginState";  // where JUCE's wrapper keeps the plugin's state
NSString* const kPresetNameKey  = @kAUPresetNameKey;

//==============================================================================
// Results

int failures = 0;

void check (bool ok, const char* what)
{
    std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what);
    if (! ok) ++failures;
}

// Something the check needs didn't work, so it can't say anything.
void require (bool ok, const std::string& what)
{
    if (! ok) throw std::runtime_error (what);
}

void requireNoErr (OSStatus status, const char* what)
{
    require (status == noErr, std::string (what) + " failed (" + std::to_string (status) + ")");
}

//==============================================================================
// The host's run loop

void pump (double seconds)
{
    const auto end = CFAbsoluteTimeGetCurrent() + seconds;
    while (CFAbsoluteTimeGetCurrent() < end)
        @autoreleasepool { CFRunLoopRunInMode (kCFRunLoopDefaultMode, kPumpSeconds, false); }
}

bool pumpUntil (const std::function<bool()>& done)
{
    const auto end = CFAbsoluteTimeGetCurrent() + kWaitSeconds;
    while (! done())
    {
        if (CFAbsoluteTimeGetCurrent() > end) return false;
        pump (kPumpSeconds);
    }
    return true;
}

//==============================================================================
// The Audio Unit

UInt32 fourCharCode (NSString* s)
{
    require (s.length == 4, "the bundle's AU codes aren't four characters");
    UInt32 code = 0;
    for (NSUInteger i = 0; i < 4; ++i) code = (code << 8) | [s characterAtIndex: i];
    return code;
}

// Registers the bundle at `path` for this process only, so the check hosts
// exactly that file, installed or not.
AudioComponent registerBundle (NSString* path)
{
    NSBundle* bundle = [NSBundle bundleWithPath: path];
    require (bundle != nil && [bundle load], "couldn't load the bundle");

    NSDictionary* info = [bundle.infoDictionary[@"AudioComponents"] firstObject];
    require (info != nil, "the bundle lists no AudioComponents");

    CFBundleRef cf = CFBundleGetBundleWithIdentifier ((__bridge CFStringRef) bundle.bundleIdentifier);
    require (cf != nullptr, "the loaded bundle has no CFBundle");
    void* factory = CFBundleGetFunctionPointerForName (cf, (__bridge CFStringRef) info[@"factoryFunction"]);
    require (factory != nullptr, "the bundle has no AU factory function");

    AudioComponentDescription desc {};
    desc.componentType         = fourCharCode (info[@"type"]);
    desc.componentSubType      = fourCharCode (info[@"subtype"]);
    desc.componentManufacturer = fourCharCode (info[@"manufacturer"]);
    auto component = AudioComponentRegister (&desc, (__bridge CFStringRef) info[@"name"],
                                             [info[@"version"] unsignedIntValue],
                                             reinterpret_cast<AudioComponentFactoryFunction> (factory));
    require (component != nullptr, "AudioComponentRegister failed");
    return component;
}

struct Preset
{
    SInt32    number = 0;
    NSString* name   = nil;
};

class Unit
{
public:
    explicit Unit (AudioComponent c)
    {
        requireNoErr (AudioComponentInstanceNew (c, &m_au), "AudioComponentInstanceNew");
        requireNoErr (AudioUnitInitialize (m_au), "AudioUnitInitialize");
    }
    ~Unit()
    {
        AudioUnitUninitialize (m_au);
        AudioComponentInstanceDispose (m_au);
    }
    Unit (const Unit&) = delete;
    Unit& operator= (const Unit&) = delete;

    AudioUnit get() const { return m_au; }

    // What a host saves with its project, and gives back when it opens it.
    NSDictionary* classInfo() const
    {
        CFPropertyListRef plist = nullptr;
        UInt32 size = sizeof (plist);
        requireNoErr (AudioUnitGetProperty (m_au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &plist, &size),
                 "reading ClassInfo");
        return (__bridge_transfer NSDictionary*) plist;
    }
    void setClassInfo (NSDictionary* info)
    {
        CFPropertyListRef plist = (__bridge CFPropertyListRef) info;
        requireNoErr (AudioUnitSetProperty (m_au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &plist, sizeof (plist)),
                 "setting ClassInfo");
    }

    Preset presentPreset() const
    {
        AUPreset p {};
        UInt32 size = sizeof (p);
        requireNoErr (AudioUnitGetProperty (m_au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, &size),
                 "reading PresentPreset");
        return { p.presetNumber, (__bridge_transfer NSString*) p.presetName };
    }

private:
    AudioUnit m_au = nullptr;
};

struct Parameter
{
    AudioUnitParameterID id = 0;
    bool found = false, automatable = true;
};

Parameter findEditsParameter (AudioUnit au)
{
    UInt32 size = 0;
    requireNoErr (AudioUnitGetPropertyInfo (au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &size, nullptr),
             "reading the parameter list's size");
    std::vector<AudioUnitParameterID> ids (size / sizeof (AudioUnitParameterID));
    if (! ids.empty())
        requireNoErr (AudioUnitGetProperty (au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &size),
                 "reading the parameter list");

    for (const auto id : ids)
    {
        AudioUnitParameterInfo info {};
        UInt32 infoSize = sizeof (info);
        requireNoErr (AudioUnitGetProperty (au, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &infoSize),
                 "reading a parameter's info");
        NSString* name = (info.flags & kAudioUnitParameterFlag_HasCFNameString) != 0
                             ? [(__bridge NSString*) info.cfNameString copy] : @(info.name);
        if ((info.flags & kAudioUnitParameterFlag_CFNameRelease) != 0 && info.cfNameString != nullptr)
            CFRelease (info.cfNameString);
        if ([name isEqualToString: kEditsParamName])
            return { id, true, (info.flags & kAudioUnitParameterFlag_NonRealTime) == 0 };
    }
    return {};
}

//==============================================================================
// What the AU tells its host

class HostEars
{
public:
    int classInfo = 0, presentPreset = 0;       // property changes
    int begins = 0, values = 0, ends = 0;       // the "edits" parameter

    HostEars (AudioUnit au, AudioUnitParameterID edits) : m_au (au)
    {
        for (const auto id : { kAudioUnitProperty_ClassInfo, kAudioUnitProperty_PresentPreset })
            requireNoErr (AudioUnitAddPropertyListener (au, id, onProperty, this), "AudioUnitAddPropertyListener");

        requireNoErr (AUEventListenerCreate (onEvent, this, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode, 0.0f, 0.0f, &m_events),
                 "AUEventListenerCreate");
        for (const auto type : { kAudioUnitEvent_BeginParameterChangeGesture, kAudioUnitEvent_ParameterValueChange,
                                 kAudioUnitEvent_EndParameterChangeGesture })
        {
            AudioUnitEvent e {};
            e.mEventType = type;
            e.mArgument.mParameter = { au, edits, kAudioUnitScope_Global, 0 };
            requireNoErr (AUEventListenerAddEventType (m_events, this, &e), "AUEventListenerAddEventType");
        }
    }
    ~HostEars()
    {
        AUListenerDispose (m_events);
        for (const auto id : { kAudioUnitProperty_ClassInfo, kAudioUnitProperty_PresentPreset })
            AudioUnitRemovePropertyListenerWithUserData (m_au, id, onProperty, this);
    }
    HostEars (const HostEars&) = delete;
    HostEars& operator= (const HostEars&) = delete;

    void forget() { classInfo = presentPreset = begins = values = ends = 0; }

private:
    static void onProperty (void* self, AudioUnit, AudioUnitPropertyID id, AudioUnitScope, AudioUnitElement)
    {
        auto& me = *static_cast<HostEars*> (self);
        if (id == kAudioUnitProperty_ClassInfo)     ++me.classInfo;
        if (id == kAudioUnitProperty_PresentPreset) ++me.presentPreset;
    }
    static void onEvent (void* self, void*, const AudioUnitEvent* e, UInt64, Float32)
    {
        auto& me = *static_cast<HostEars*> (self);
        if (e->mEventType == kAudioUnitEvent_BeginParameterChangeGesture) ++me.begins;
        if (e->mEventType == kAudioUnitEvent_ParameterValueChange)        ++me.values;
        if (e->mEventType == kAudioUnitEvent_EndParameterChangeGesture)   ++me.ends;
    }

    AudioUnit          m_au;
    AUEventListenerRef m_events = nullptr;
};

//==============================================================================
// Scope's window, as a host opens it

NSView* makeEditorView (AudioUnit au)
{
    AudioUnitCocoaViewInfo info {};
    UInt32 size = sizeof (info);
    requireNoErr (AudioUnitGetProperty (au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &size), "reading CocoaUI");
    NSURL*    url  = (__bridge_transfer NSURL*) info.mCocoaAUViewBundleLocation;
    NSString* name = (__bridge_transfer NSString*) info.mCocoaAUViewClass[0];
    (void) url;   // already loaded: it is the AU's own bundle
    id<AUCocoaUIBase> factory = [[NSClassFromString (name) alloc] init];
    require (factory != nil, "the AU's view class isn't there");
    NSView* view = [factory uiViewForAudioUnit: au withSize: NSZeroSize];
    require (view != nil, "the AU made no view");
    return view;
}

NSWindow* openWindow (NSView* view)
{
    NSWindow* w = [[NSWindow alloc] initWithContentRect: view.frame
                                              styleMask: NSWindowStyleMaskTitled
                                                backing: NSBackingStoreBuffered
                                                  defer: NO];
    w.releasedWhenClosed = NO;
    [w.contentView addSubview: view];
    [w orderFrontRegardless];
    return w;
}

// The control titled `title`, looked for as a screen reader would.
id findControl (id element, NSString* title, int depth = 0)
{
    if (depth > kMaxViewDepth) return nil;
    if ([element respondsToSelector: @selector (accessibilityTitle)]
        && [element respondsToSelector: @selector (accessibilityPerformPress)]
        && [[element accessibilityTitle] isEqual: title])
        return element;

    NSMutableArray* children = [NSMutableArray array];
    if ([element respondsToSelector: @selector (accessibilityChildren)])
        [children addObjectsFromArray: [element accessibilityChildren] ?: @[]];
    if ([element isKindOfClass: NSView.class])
        [children addObjectsFromArray: [element subviews]];
    for (id child in children)
        if (id found = findControl (child, title, depth + 1)) return found;
    return nil;
}

//==============================================================================
// Scope's saved state

// Scope's state with its role set to Post by hand, so its window opens as the
// full one: JUCE's binary XML (a magic number, the text's length, the text).
NSData* postRoleState()
{
    const char xml[] = "<BiltroyScopeState version=\"1\" role=\"post\"/>";
    const uint32_t head[] = { CFSwapInt32HostToLittle (0x21324356u), CFSwapInt32HostToLittle ((uint32_t) std::strlen (xml)) };
    NSMutableData* d = [NSMutableData dataWithBytes: head length: sizeof (head)];
    [d appendBytes: xml length: sizeof (xml)];
    return d;
}

NSDictionary* withScopeState (NSDictionary* info, NSData* state)
{
    NSMutableDictionary* d = [info mutableCopy];
    d[kStateKey] = state;
    return d;
}

// What the host would save once Scope's state has stopped changing: a new
// window saves its own part of it a moment after it opens.
NSDictionary* steadyClassInfo (const Unit& unit)
{
    NSDictionary* last = nil;
    const bool steady = pumpUntil ([&]
    {
        NSDictionary* now = unit.classInfo();
        const bool same = [now[kStateKey] isEqual: last[kStateKey]];
        last = now;
        if (! same) pump (kSteadySeconds);
        return same;
    });
    require (steady, "Scope's state never stopped changing");
    return last;
}

//==============================================================================
// The checks

// No edit since the last load. An edit makes the present preset number 0 as
// well as moving the edits parameter; both are looked at, as JUCE's wrapper
// mutes parameter events while it loads a state.
bool sawNoEdit (const Unit& unit, const HostEars& ears)
{
    return ears.begins == 0 && ears.values == 0 && unit.presentPreset().number == kLoadedPresetNumber;
}

void checkLoadIsNoEdit (Unit& unit, HostEars& ears, NSDictionary* project, const char* what)
{
    ears.forget();
    unit.setClassInfo (project);
    pump (kSettleSeconds);
    check (sawNoEdit (unit, ears), what);
}

void pressMatch (NSView* view)
{
    id match = nil;
    pumpUntil ([&] { return (match = findControl (view, kPressedButton)) != nil; });
    require (match != nil, "found no Match button in Scope's window");
    require ([match accessibilityPerformPress], "Match can't be pressed");
}

void checkEditIsReported (const Unit& unit, HostEars& ears, NSView* view, NSDictionary* before)
{
    ears.forget();
    pressMatch (view);
    pumpUntil ([&] { return ears.classInfo > 0 && ears.presentPreset > 0 && ears.ends > 0; });
    pump (kSettleSeconds);   // anything more it sends

    check (ears.classInfo > 0,     "the host is told the AU's state changed (ClassInfo)");
    check (ears.presentPreset > 0, "the host is told the present preset changed");
    check (ears.begins == 1 && ears.ends == 1 && ears.values > 0, "the host sees one finished edit of the edits parameter");
    check (! [unit.classInfo()[kStateKey] isEqual: before[kStateKey]], "the state the host would save has the new setting");

    const auto preset = unit.presentPreset();
    std::printf ("        present preset: {%d, \"%s\"}\n", (int) preset.number, preset.name.UTF8String);
    check (preset.number == kEditedPresetNumber && [preset.name isEqual: kPresetName], "the present preset is {0, \"Untitled\"}");
}

void checkSaveAndRestore (const Unit& unit, AudioComponent component)
{
    std::printf ("Saving, and opening in a new instance\n");
    NSDictionary* saved = unit.classInfo();
    check ([saved[kPresetNameKey] isEqual: kPresetName], "the saved preset is named \"Untitled\"");

    Unit reopened (component);
    reopened.setClassInfo (saved);
    check ([reopened.classInfo()[kStateKey] isEqual: saved[kStateKey]], "the restored settings are the saved ones");

    NSMutableDictionary* named = [saved mutableCopy];
    named[kPresetNameKey] = kUserPresetName;
    reopened.setClassInfo (named);
    check ([reopened.presentPreset().name isEqual: kUserPresetName], "a named preset keeps its name");
}

void run (NSString* path)
{
    const auto component = registerBundle (path);
    Unit unit (component);

    const auto edits = findEditsParameter (unit.get());
    require (edits.found, "the AU has no \"Settings edits\" parameter");
    check (! edits.automatable, "the edits parameter offers no automation");

    HostEars ears (unit.get(), edits.id);
    std::printf ("Loading a project and opening the window\n");
    checkLoadIsNoEdit (unit, ears, withScopeState (unit.classInfo(), postRoleState()), "a loaded state is not reported as an edit");
    @autoreleasepool
    {
        NSView*   view   = makeEditorView (unit.get());
        NSWindow* window = openWindow (view);
        pump (kSettleSeconds);
        check (sawNoEdit (unit, ears), "opening the window is not reported as an edit");

        std::printf ("Pressing Match\n");
        NSDictionary* before = steadyClassInfo (unit);
        checkEditIsReported (unit, ears, view, before);
        checkSaveAndRestore (unit, component);

        // The window takes the state on a later tick of its own. From before
        // Match, so there is something to change back.
        std::printf ("Loading a project with the window open\n");
        checkLoadIsNoEdit (unit, ears, before, "a state loaded into an open window is not reported as an edit");
        [view removeFromSuperview];
        [window close];
    }
    pump (kPumpSeconds);   // the window goes before the AU
}
} // namespace

int main (int argc, const char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);   // a crash or a hang still shows how far it got
    @autoreleasepool
    {
        if (argc != 2) { std::fprintf (stderr, "usage: %s <AU bundle>\n", argv[0]); return 2; }
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy: NSApplicationActivationPolicyAccessory];
        try                              { run (@(argv[1])); }
        catch (const std::exception& e)  { std::fprintf (stderr, "error: %s\n", e.what()); return 2; }
        catch (NSException* e)           { std::fprintf (stderr, "error: %s\n", e.description.UTF8String); return 2; }
        if (failures == 0) std::printf ("Passed.\n");
        else               std::printf ("%d check(s) failed.\n", failures);
        return failures == 0 ? 0 : 1;
    }
}
