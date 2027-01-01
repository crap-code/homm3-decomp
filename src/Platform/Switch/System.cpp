// The Nintendo Switch.
#include "../FileName.h"
#include "../Host.h"
#include "../System.h"
#include "../Controls.h"
#include "../Touch.h"
#include "Overlay.h"
#include "Platform/ScreenKeyboard.h"
#include "Profile.h"
#include "Replace.h"

#include <SDL3/SDL.h>
#include <switch.h>

#include <fcntl.h>
#include <sys/iosupport.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <utility>

namespace {

// The console lets nobody read a file that is open for writing. So the log is
// open only while a line is written: it can be read while the game runs, and
// is whole after a crash.
const char kLog[] = "/switch/homm3/log.txt";

ssize_t writeLog(struct _reent*, void*, const char* text, size_t length)
{
    const int file = open(kLog, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (file >= 0) {
        write(file, text, length);
        close(file);
    }
    // A line that finds the file with a reader is lost, not the stream.
    return static_cast<ssize_t>(length);
}

void openLog()
{
    static devoptab_t device = {};
    device.name = "log";
    device.write_r = writeLog;
    unlink(kLog);
    devoptab_list[STD_ERR] = &device;
    std::setvbuf(stderr, nullptr, _IOLBF, 4096);
}

// The console's own window for errors, which needs none of the program's.
void showError(const char* title, const char* text)
{
    ErrorApplicationConfig config;
    errorApplicationCreate(&config, title, text);
    errorApplicationShow(&config);
}

// The next character of UTF-8 text, which the system wrote and is whole.
char32_t nextCharacter(const char*& text)
{
    const u8 first = static_cast<u8>(*text++);
    i32 more = first >= 0xf0 ? 3 : first >= 0xe0 ? 2 : first >= 0xc0 ? 1 : 0;
    char32_t character = more == 0 ? first : first & (0x3fu >> more);
    while (more-- > 0 && *text)
        character = (character << 6) | (static_cast<u8>(*text++) & 0x3f);
    return character;
}

void appendUtf8(std::string& text, char32_t character)
{
    if (character < 0x80) {
        text += static_cast<char>(character);
        return;
    }
    i32 more = character < 0x800 ? 1 : character < 0x10000 ? 2 : 3;
    const i32 kFirst[] = { 0, 0xc0, 0xe0, 0xf0 };
    text += static_cast<char>(kFirst[more] | (character >> (6 * more)));
    while (more-- > 0)
        text += static_cast<char>(0x80 | ((character >> (6 * more)) & 0x3f));
}

// The system's keyboard (Platform/ScreenKeyboard.h).
bool editText(std::u32string& text, i32 longest)
{
    SwkbdConfig keyboard;
    if (R_FAILED(swkbdCreate(&keyboard, 0)))
        return false;
    std::string old;
    for (const char32_t character : text)
        appendUtf8(old, character);
    // It writes 500 characters at most.
    longest = std::clamp(longest, 1, 500);
    swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetStringLenMax(&keyboard, static_cast<u32>(longest));
    swkbdConfigSetReturnButtonFlag(&keyboard, 0);
    swkbdConfigSetInitialText(&keyboard, old.c_str());
    swkbdConfigSetInitialCursorPos(&keyboard, 1);  // behind the text
    std::string edited(static_cast<std::size_t>(longest) * 4 + 1, '\0');
    const bool done = R_SUCCEEDED(swkbdShow(&keyboard, edited.data(), edited.size()));
    swkbdClose(&keyboard);
    platform::controls::comeBackFromKeyboard();
    platform::touch::comeBackFromKeyboard();
    if (!done)
        return false;
    text.clear();
    for (const char* at = edited.c_str(); *at;)
        text += nextCharacter(at);
    return true;
}

void countPicture()
{
    platform::console::countPicture();
    platform::console::tellOverlay();
}

// With automatic brightness the light differs from the player's setting, so this
// is what the display has. It is asked once a second.
float displayBrightness()
{
    static const bool ready = R_SUCCEEDED(lblInitialize());
    static float light = 1;
    static u64 asked = 0;
    const u64 now = armTicksToNs(armGetSystemTick());
    if (!ready || (asked && now - asked < 1000000000))
        return light;
    const bool first = !asked;
    asked = now;
    float value = 1;
    if (appletGetOperationMode() == AppletOperationMode_Handheld
        && R_FAILED(lblGetBrightnessSettingAppliedToBacklight(&value)))
        value = 1;
    light = std::clamp(value, 0.0f, 1.0f);
    if (first)
        std::fprintf(stderr, "[homm3] the display's light is %.2f\n", static_cast<double>(light));
    return light;
}

// The folder of the player's profile in the one of the saved games, or none
// when the player chose none.
std::optional<std::string> profileFolder(const std::string& saves)
{
    const std::optional<platform::console::Profile> profile = platform::console::chooseProfile();
    if (!profile)
        return std::nullopt;
    const std::string folder = saves + "/" + profile->id;
    mkdir(folder.c_str(), 0777);
    // The folder's name tells a person nothing.
    if (std::FILE* file = std::fopen((folder + "/profile.txt").c_str(), "w")) {
        std::fprintf(file, "%s\n", profile->nickname.c_str());
        std::fclose(file);
    }
    return folder;
}

// Sees every event before it is queued.
bool SDLCALL filterEvent(void*, SDL_Event* event)
{
    static bool quit = false;
    if (event->type != SDL_EVENT_QUIT)
        return true;
    // SDL repeats it at every poll once the console wants the program to end.
    return !std::exchange(quit, true);
}

}

namespace platform::system {

// SDL makes the window as large as the display: 1280 x 720 in the hand and
// 1920 x 1080 in the dock. Its driver has no window without OpenGL.
const WindowKind kWindow = { SDL_WINDOW_FULLSCREEN | SDL_WINDOW_OPENGL,
                             FullScreen::ByPlayer, ScreenShape::Window,
                             Showing::WaitsForDisplay };

void sleepUntil(std::chrono::steady_clock::time_point moment)
{
    std::this_thread::sleep_until(moment);
}

// The system runs beside the program and needs no turn.
void giveTurn() { console::tellOverlay(); }

// main, below, has named both folders.
std::string playerFolder() { return host::environment("HOMM3_USER_DATA"); }
std::optional<std::string> installedGame(Ask) { return std::nullopt; }

// The card's names are Unicode.
std::string hostName(const std::string& gameName) { return files::utf8Name(gameName); }
std::string gameName(const std::string& hostName) { return files::nameFromUtf8(hostName); }

void setSdlHints()
{
    // The driver's own kind of context. For another, SDL makes the window again
    // at 800 x 600, and the driver does not enlarge its surface to the full screen.
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");
    SDL_SetEventFilter(filterEvent, nullptr);
    platform::editText = ::editText;
    pictureShown = countPicture;
    displayBrightness = ::displayBrightness;
}

audio::SoundPointer movieSound(movie::Movie& movie) { return movie.sound(); }

// The console's system writes its own crash reports.
void installCrashHandler(const std::string&, const std::string&) {}
void writeBacktrace(std::FILE*) {}
void callers(void**, i32) {}

}

// The linker sends every call of these six functions here (Platform.cmake),
// and __real_ is the library's own.
extern "C" {

int __real_main(int argc, char** argv);
int __wrap_main(int argc, char** argv)
{
    // Beside the game, for what goes wrong before and after its window.
    mkdir("/switch", 0777);
    mkdir("/switch/homm3", 0777);
    openLog();
    platform::console::openOverlay();
    mkdir("/switch/homm3-saves", 0777);
    setenv("HOMM3_DATA", "/switch/homm3", 1);
    // The card is slow to write to, so sessions are not recorded.
    setenv("HOMM3_INPUT_RECORD", "off", 1);
    struct stat status;
    if (stat("/switch/homm3/Data/H3bitmap.lod", &status) != 0) {
        showError("Heroes III Complete is not on the SD card.",
                  "Copy its folders Data, Maps and Mp3 to sdmc:/switch/homm3/.");
        return 1;
    }
    const std::optional<std::string> player = profileFolder("/switch/homm3-saves");
    if (!player) {
        showError("No user was chosen.",
                  "Heroes III keeps the saved games of each user apart.\n"
                  "Start it again and choose one.");
        return 1;
    }
    platform::console::bringBackFiles(*player);
    platform::console::bringBackFiles(*player + "/Games");
    setenv("HOMM3_USER_DATA", player->c_str(), 1);
    return __real_main(argc, argv);
}

// The program's static objects fill the 32 places of the library's atexit
// before main starts, so exit calls the host's function itself.
static bool g_started = false;
int __real_atexit(void (*function)());
int __wrap_atexit(void (*function)())
{
    if (function != platform::host::shutdown)
        return __real_atexit(function);
    g_started = true;
    return 0;
}

[[noreturn]] void __real_exit(int status);
[[noreturn]] void __wrap_exit(int status)
{
    if (g_started) {
        g_started = false;
        platform::host::shutdown();
    }
    __real_exit(status);
}

// The console takes the program's memory away when it ends, and not its threads:
// SDL's, which plays the sound, would go on in nothing and crash. The end of a
// replay comes here without a shutdown.
[[noreturn]] void __real__Exit(int status);
[[noreturn]] void __wrap__Exit(int status)
{
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    __real__Exit(status);
}

// The console renames no file over another.
int __real_rename(const char* from, const char* to);
int __wrap_rename(const char* from, const char* to)
{
    return platform::console::replaceFile(from, to, __real_rename);
}

// SDL has no message box on the console.
bool __wrap_SDL_ShowSimpleMessageBox(SDL_MessageBoxFlags, const char* title, const char* text,
                                     SDL_Window*)
{
    showError(title, text);
    return true;
}

// The console's C library declares pread and lacks it. The game's threads
// take turns, so nobody sees the descriptor moved.
ssize_t pread(int descriptor, void* data, size_t size, off_t offset)
{
    const off_t before = lseek(descriptor, 0, SEEK_CUR);
    if (before < 0 || lseek(descriptor, offset, SEEK_SET) < 0)
        return -1;
    const ssize_t got = read(descriptor, data, size);
    lseek(descriptor, before, SEEK_SET);
    return got;
}

}
