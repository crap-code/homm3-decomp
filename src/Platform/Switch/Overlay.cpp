#include "Overlay.h"

#include "fixed_ints.h"

#include <switch.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <malloc.h>

// The bounds of the heap, which libnx sets.
extern "C" char* fake_heap_start;
extern "C" char* fake_heap_end;

namespace platform::console {
namespace {

// NxFpsSharedBlock of SaltyNX 2.1.5 and Status Monitor 1.4.1, up to the
// counters that only SaltyNX's own games have.
#pragma pack(push, 1)
struct FpsRecord {
    u32 magic;
    u8 pictures;  // in the last second
    float average;
    bool active;  // the overlay clears it, and a living program sets it again
    u8 settings[5];
    u32 ticks[10];  // between the last pictures
    u8 buffers[4];
    u8 displaySync;
    u16 resolutions[2 * 8 * 3];
    bool refreshSettings[3];
    u8 refreshRate;
    float readSpeed;
    u8 lockedDocked;
    u64 number;
};
struct HeapRecord {
    u32 magic;
    u32 size;  // of this record
    u64 used;  // bytes
    u64 total;
};
struct Records {
    FpsRecord fps;
    u8 rest[(4 - sizeof(FpsRecord) % 4) % 4];
    HeapRecord heap;
};
#pragma pack(pop)
static_assert(offsetof(FpsRecord, ticks) == 15 && offsetof(FpsRecord, number) == 165);
static_assert(offsetof(Records, heap) == 176 && sizeof(Records) == 200);

const u32 kFpsMagic = 0x465053;
const u32 kHeapMagic = 0x50414548;  // "HEAP"
const std::size_t kSharedSize = 0x1000;
const u64 kInterval = 1000000000;  // nanoseconds

SharedMemory g_shared;
Records* g_records = nullptr;
u32 g_pictures = 0;
u64 g_since = 0;

// The host's log has not started yet, but the error stream goes to log.txt.
void explain(const char* step, u64 result)
{
    std::fprintf(stderr, "[homm3] overlay: %s: 0x%llx\n", step,
                 static_cast<unsigned long long>(result));
}

// --- SaltyNX's service -----------------------------------------------------

// Its commands look like those of the console's services, but go through a
// port of its own and have a 64-bit result.
enum : u64 { kReserve = 6, kGetHandle = 7 };
struct Request {
    u64 magic;
    u64 command;
    u64 value;
    u64 reserved;
};
struct Reply {
    u64 magic;
    u64 result;
    u64 value;
    u64 reserved;
};

bool ask(Handle session, u64 command, u64 value, u64* answer, Handle* handle)
{
    void* const base = armGetTls();
    HipcMetadata format = {};
    format.type = CmifCommandType_Request;
    format.num_data_words = (16 + sizeof(Request)) / 4;
    format.send_pid = 1;
    const HipcRequest request = hipcMakeRequest(base, format);
    const Request body = { CMIF_IN_HEADER_MAGIC, command, value, 0 };
    std::memcpy(cmifGetAlignedDataStart(request.data_words, base), &body, sizeof(body));
    if (const Result sent = svcSendSyncRequest(session); R_FAILED(sent)) {
        explain(command == kReserve ? "reserving was not sent" : "the handle was not asked for", sent);
        return false;
    }
    const HipcResponse response = hipcParseResponse(base);
    Reply reply;
    std::memcpy(&reply, cmifGetAlignedDataStart(response.data_words, base), sizeof(reply));
    if (reply.magic != CMIF_OUT_HEADER_MAGIC || reply.result != 0) {
        explain(reply.magic != CMIF_OUT_HEADER_MAGIC ? "a strange answer" : "refused",
                reply.magic != CMIF_OUT_HEADER_MAGIC ? reply.magic : reply.result);
        return false;
    }
    if (answer)
        *answer = reply.value;
    if (handle) {
        if (response.num_copy_handles != 1) {
            explain("an answer without the handle", response.num_copy_handles);
            return false;
        }
        *handle = response.copy_handles[0];
    }
    return true;
}

// The records of an earlier run stay until SaltyNX meets another game. Taking
// them again keeps the runs from filling the memory.
Records* recordsOfEarlierRun(u8* memory)
{
    for (std::size_t at = 0; at + sizeof(Records) <= kSharedSize; at += 4) {
        Records* records = reinterpret_cast<Records*>(memory + at);
        if (records->fps.magic == kFpsMagic && records->heap.magic == kHeapMagic)
            return records;
    }
    return nullptr;
}

bool takeRecords(Handle session)
{
    Handle memory;
    if (!ask(session, kGetHandle, 0, nullptr, &memory))
        return false;
    shmemLoadRemote(&g_shared, memory, kSharedSize, Perm_Rw);
    if (const Result mapped = shmemMap(&g_shared); R_FAILED(mapped)) {
        explain("the memory cannot be mapped", mapped);
        shmemClose(&g_shared);
        return false;
    }
    u8* const start = static_cast<u8*>(shmemGetAddr(&g_shared));
    Records* records = recordsOfEarlierRun(start);
    if (!records) {
        // SaltyNX keeps the display's refresh rate in the second byte without
        // reserving it, and leaves the first reservation to its own games,
        // which ask for one byte and get four.
        u64 offset;
        if (!ask(session, kReserve, 1, &offset, nullptr)
            || !ask(session, kReserve, sizeof(Records), &offset, nullptr)
            || offset % 4 != 0 || offset < 4 || offset > kSharedSize - sizeof(Records)) {
            shmemClose(&g_shared);
            return false;
        }
        records = reinterpret_cast<Records*>(start + offset);
    }
    std::memset(records, 0, sizeof(*records));
    records->heap.size = sizeof(HeapRecord);
    records->heap.magic = kHeapMagic;
    records->fps.magic = kFpsMagic;
    g_records = records;
    return true;
}

// Milliseconds.
void rest(u32 time)
{
    svcSleepThread(time * 1000000ll);
}

bool askSaltyNx()
{
    // It serves one program at a time, and the kernel may still be giving back
    // the session of the service manager.
    Handle session;
    Result result = 0;
    for (i32 i = 0; i < 25; ++i) {
        result = svcConnectToNamedPort(&session, "SaltySD");
        if (R_SUCCEEDED(result)) {
            const bool taken = takeRecords(session);
            svcCloseHandle(session);
            return taken;
        }
        if (R_VALUE(result) == KERNELRESULT(NotFound))
            break;
        rest(20);
    }
    explain("no connection to SaltyNX", R_VALUE(result));
    return false;
}

void fill(u64 elapsed)
{
    FpsRecord& fps = g_records->fps;
    // The overlay takes the average from the ticks between pictures.
    const u64 ticks = g_pictures
        ? std::min<u64>(armNsToTicks(elapsed) / g_pictures, 0xffffffffu) : 0xffffffffu;
    std::fill(std::begin(fps.ticks), std::end(fps.ticks), static_cast<u32>(ticks));
    fps.average = static_cast<float>(g_pictures * 1e9 / elapsed);
    fps.pictures = static_cast<u8>(std::min(fps.average + 0.5f, 255.0f));
    // The loader gives the program its memory as one piece, from which the C
    // library allocates, for the graphics driver too.
    g_records->heap.used = mallinfo().uordblks;
    g_records->heap.total = static_cast<u64>(fake_heap_end - fake_heap_start);
}

}

// An application may have one session with a named port at a time (pm's limit
// for its sessions), and libnx keeps it for the service manager:
//
//     sm: ----|            |---- sm:
//             |--SaltySD---|
//
// The services that are open already have sessions of another kind and stay.
void openOverlay()
{
    i32 users = 0;
    while (serviceIsActive(smGetServiceSession())) {
        smExit();
        ++users;
    }
    const bool told = askSaltyNx();
    for (; users > 0; --users) {
        Result result = smInitialize();
        for (i32 i = 0; R_FAILED(result) && i < 250; ++i) {
            rest(20);
            result = smInitialize();
        }
        // Nothing works without it.
        if (R_FAILED(result))
            diagAbortWithResult(result);
    }
    if (told)
        std::fprintf(stderr, "[homm3] the overlay is told of pictures and memory\n");
}

void countPicture()
{
    ++g_pictures;
    if (g_records)
        ++g_records->fps.number;
}

void tellOverlay()
{
    if (!g_records)
        return;
    const u64 now = armTicksToNs(armGetSystemTick());
    g_records->fps.active = true;
    if (g_since == 0) {
        g_pictures = 0;
        g_since = now;
    }
    if (now - g_since < kInterval)
        return;
    fill(now - g_since);
    g_pictures = 0;
    g_since = now;
}

}
