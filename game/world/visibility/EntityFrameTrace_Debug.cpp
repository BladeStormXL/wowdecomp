#include "WoW/Source/DebugFeatures.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <vector>
#include "Engine/Source/ConsoleBase/ConsoleCommand.h"
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/IConsole.h"
#include "Engine/Source/Os/OsFile.h"
#include "Engine/Source/Storm/H/storm.h"
#include "WoW/Source/Ui/WorldFrame.h"
#include "WoW/Source/WorldClient/CMap.h"
#include "WoW/Source/WorldClient/CMapBaseObjLink.h"
#include "WoW/Source/WorldClient/MapEntity.h"
#include "WoW/Source/WorldClient/World.h"

#ifdef WOWDECOMP_DEBUG_FEATURES

// Debug feature: the entity frame trace (console command "entityFrameTrace", variable "entityLogicDeferred").
// Port addition, no counterpart in any client.
//
// CWorldScene's cull puts the entities it accepts in a set and their callbacks (game logic) run afterwards, where the
// original ran each callback in the middle of the cull. The callbacks have side effects, so both routes cannot run in
// the same frame. The trace rebuilds the original decision instead:
// - the cull records one line per entity test, accepted or not, with what the test read: the sphere, the INSIDE,
//   HIDDEN, INVISIBLE_STALKER and ALWAYS_ANIMATE flags, the cull state before the test, the model, the parent groups;
// - the original tested line N after the callbacks of the entities accepted before N. The callback pass is at that
//   very point just before it runs the next callback, so each line is read again there. Same values: the original
//   takes the same decision, since the callbacks do not touch the frustums, the portals or the occlusion buffer.
//   Other values, or a callback run out of the cull's order: a mismatch;
// - a tripwire logs the callers that read the cull state of an entity while the callbacks run.
// A line of the hidden set (the entities the cull left out, CWorldScene::UpdateSortedModels) is a mismatch only when
// the flags its callback gets, or whether its model animates, would differ.
// A line of an entity that was already accepted (an interior test the cull skips) only has its cull state read again:
// the entity's own callback may move it, and the original skipped that test whatever the sphere.

namespace {

const uint32_t DETAIL_LIMIT = 32;
const uint32_t CULLED_CHANGED = 0x100;

struct TraceInputs {
    float m_sphere[4];
    uint32_t m_staticFlags;
    uint32_t m_culled;
    uint32_t m_hasModel;
    uint32_t m_parentCount;
    uint64_t m_parents;
};

struct TraceLine {
    CMapEntity* m_entity;
    uint64_t m_guid;
    TraceInputs m_inputs;
    uint32_t m_slot;
    uint8_t m_set;
    uint8_t m_accepted;
    uint8_t m_callFlags;
    uint8_t m_gone;
    uint8_t m_culledAtLogic;
};

struct TraceDetail {
    char m_text[512];
};

struct TraceRun {
    uint32_t m_number;
    uint32_t m_framesDeferred;
    uint32_t m_framesInline;
    uint64_t m_tests;
    uint64_t m_accepted[2];
    uint64_t m_calls;
    uint64_t m_mismatchInputs;
    uint64_t m_mismatchOrder;
    uint64_t m_tripwire;
    uint64_t m_freed;
    uint64_t m_created;
};

bool s_active;
bool s_frameOn;
bool s_frameInline;
bool s_inLogic;
uint32_t s_cursor;
uint64_t s_lastGuid;
void* s_lastFunc;
TraceRun s_run;
CVar* s_cvDeferred;
std::vector<TraceLine> s_lines;
std::vector<TraceDetail> s_mismatchDetails;
std::vector<TraceDetail> s_tripwireDetails;
std::vector<TraceDetail> s_acceptedDetails;
std::vector<void*> s_tripwireCallers;

const char* const s_setNames[2] = { "visible", "hidden" };

void AddDetail(std::vector<TraceDetail>& list, const char* format, ...) {
    if (list.size() >= DETAIL_LIMIT) {
        return;
    }

    TraceDetail detail;
    va_list args;
    va_start(args, format);
    vsnprintf(detail.m_text, sizeof(detail.m_text), format, args);
    va_end(args);
    list.push_back(detail);
}

uint64_t Hash(const void* data, size_t size, uint64_t hash) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);

    for (size_t i = 0; i < size; i++) {
        hash = (hash ^ bytes[i]) * 0x100000001B3ull;
    }

    return hash;
}

void CaptureInputs(TraceInputs& inputs, CMapEntity* entity, uint32_t culled) {
    memset(&inputs, 0, sizeof(inputs));
    inputs.m_sphere[0] = entity->sphere.c.x;
    inputs.m_sphere[1] = entity->sphere.c.y;
    inputs.m_sphere[2] = entity->sphere.c.z;
    inputs.m_sphere[3] = entity->sphere.r;
    inputs.m_staticFlags = entity->staticFlags & (MAP_STATIC_FLAGS::MAP_STATIC_FLAG_INSIDE | MAP_STATIC_FLAGS::MAP_STATIC_FLAG_HIDDEN | MAP_STATIC_FLAGS::MAP_STATIC_FLAG_INVISIBLE_STALKER | MAP_STATIC_FLAGS::MAP_STATIC_FLAG_ALWAYS_ANIMATE);
    inputs.m_culled = culled;
    inputs.m_hasModel = entity->model != nullptr;
    inputs.m_parents = 0xCBF29CE484222325ull;

    for (CMapBaseObjLink* link = entity->m_parentLinkList.Head(); link; link = entity->m_parentLinkList.Next(link)) {
        inputs.m_parents = Hash(&link->ref, sizeof(link->ref), inputs.m_parents);
        inputs.m_parentCount++;
    }
}

const char* CallbackName(void* func) {
    if (func == reinterpret_cast<void*>(&CGWorldFrame::ObjectEnumProc)) {
        return "CGWorldFrame::ObjectEnumProc";
    }

    if (func == reinterpret_cast<void*>(&CGWorldFrame::MissileEnumProc)) {
        return "CGWorldFrame::MissileEnumProc";
    }

    if (func == reinterpret_cast<void*>(&CGWorldFrame::SpellEffectEnumProc)) {
        return "CGWorldFrame::SpellEffectEnumProc";
    }

    return func ? "another callback" : "none";
}

// The offset of an address in the executable, to look up in the linker map.
uintptr_t ImageOffset(void* address) {
    return address ? reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr)) : 0;
}

uint32_t Frame() {
    return s_run.m_framesDeferred + s_run.m_framesInline + 1;
}

// Reads again what the test of a line read, at the point where the original ran that test.
void Recheck(uint32_t index) {
    TraceLine& line = s_lines[index];

    if (line.m_gone) {
        s_run.m_freed++;
        AddDetail(s_acceptedDetails, "frame %u, line %u: entity %p (GUID %016llX, %s) was freed by an earlier callback before the original would have tested it. Its callback does not run on either route. Last callback: %s, GUID %016llX, image offset %llX.", Frame(), index, line.m_entity, static_cast<unsigned long long>(line.m_guid), line.m_accepted ? "accepted by the cull" : "not accepted", CallbackName(s_lastFunc), static_cast<unsigned long long>(s_lastGuid), static_cast<unsigned long long>(ImageOffset(s_lastFunc)));
        return;
    }

    CMapEntity* entity = line.m_entity;
    TraceInputs now;
    CaptureInputs(now, entity, entity->culled == line.m_culledAtLogic ? line.m_inputs.m_culled : (CULLED_CHANGED | entity->culled));

    // The hidden set: the original read the distance to the camera, not the groups, and only two of the flags.
    if (line.m_set == 1) {
        const uint32_t mask = MAP_STATIC_FLAGS::MAP_STATIC_FLAG_INVISIBLE_STALKER | MAP_STATIC_FLAGS::MAP_STATIC_FLAG_ALWAYS_ANIMATE;
        C3Vector delta = C3Vector(entity->sphere.c.x - CWorldScene::s_activeWorldView.x, entity->sphere.c.y - CWorldScene::s_activeWorldView.y, entity->sphere.c.z - CWorldScene::s_activeWorldView.z);
        bool nearNow = now.m_hasModel && !(now.m_staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_INVISIBLE_STALKER) && delta.x * delta.x + delta.z * delta.z + delta.y * delta.y < 1111.1111f;

        if (nearNow == ((line.m_callFlags & MAP_OBJECT_FUNC_NEAR_CAMERA) != 0) && now.m_hasModel == line.m_inputs.m_hasModel && now.m_culled == line.m_inputs.m_culled && !((now.m_staticFlags ^ line.m_inputs.m_staticFlags) & mask)) {
            return;
        }
    }

    if (!line.m_accepted && line.m_inputs.m_culled == CMapStaticEntity::CULL_VISIBLE) {
        if (now.m_culled == line.m_inputs.m_culled) {
            return;
        }
    } else if (!memcmp(&now, &line.m_inputs, sizeof(now))) {
        return;
    }

    const TraceInputs& old = line.m_inputs;
    s_run.m_mismatchInputs++;
    AddDetail(s_mismatchDetails, "frame %u, line %u: entity %p (GUID %016llX, %s set, %s, call flags %u) changed between the cull and its turn. Hash %016llX then, %016llX now. Sphere (%.3f %.3f %.3f r %.3f) then, (%.3f %.3f %.3f r %.3f) now. Flags %X then, %X now. Cull state %X then, %X now (100: written by a callback). Model %u then, %u now. Parent groups %u (%016llX) then, %u (%016llX) now. Last callback: %s, GUID %016llX, image offset %llX.",
        Frame(), index, entity, static_cast<unsigned long long>(line.m_guid), s_setNames[line.m_set], line.m_accepted ? "accepted" : "not accepted", line.m_callFlags,
        static_cast<unsigned long long>(Hash(&old, sizeof(old), 0xCBF29CE484222325ull)), static_cast<unsigned long long>(Hash(&now, sizeof(now), 0xCBF29CE484222325ull)),
        old.m_sphere[0], old.m_sphere[1], old.m_sphere[2], old.m_sphere[3], now.m_sphere[0], now.m_sphere[1], now.m_sphere[2], now.m_sphere[3],
        old.m_staticFlags, now.m_staticFlags, old.m_culled, now.m_culled, old.m_hasModel, now.m_hasModel,
        old.m_parentCount, static_cast<unsigned long long>(old.m_parents), now.m_parentCount, static_cast<unsigned long long>(now.m_parents),
        CallbackName(s_lastFunc), static_cast<unsigned long long>(s_lastGuid), static_cast<unsigned long long>(ImageOffset(s_lastFunc)));
}

void WriteDetails(FILE* file, const char* title, const std::vector<TraceDetail>& list, uint64_t total) {
    if (list.empty()) {
        return;
    }

    fprintf(file, "\n%s (the first %u of %llu):\n", title, static_cast<uint32_t>(list.size()), static_cast<unsigned long long>(total));

    for (const TraceDetail& detail : list) {
        fprintf(file, "  %s\n", detail.m_text);
    }
}

void WriteRun(const char* reason) {
    OsCreateDirectory("Logs", 0);
    FILE* file = fopen("Logs\\EntityFrameTrace.log", "a");

    if (!file) {
        ConsoleWrite("entityFrameTrace: cannot write Logs\\EntityFrameTrace.log", ERROR_COLOR);
        return;
    }

    char stamp[32];
    time_t now = time(nullptr);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", localtime(&now));

    uint64_t mismatches = s_run.m_mismatchInputs + s_run.m_mismatchOrder;
    fprintf(file, "==== Entity frame trace, run %u, %s at %s ====\n", s_run.m_number, reason, stamp);
    fprintf(file, "Frames checked (callbacks deferred):   %u\n", s_run.m_framesDeferred);
    fprintf(file, "Frames on the original inline route:   %u (only the order of the callbacks is checked there)\n", s_run.m_framesInline);
    fprintf(file, "Entity tests recorded:                 %llu\n", static_cast<unsigned long long>(s_run.m_tests));
    fprintf(file, "Entities added to the visible set:     %llu\n", static_cast<unsigned long long>(s_run.m_accepted[0]));
    fprintf(file, "Entities added to the hidden set:      %llu\n", static_cast<unsigned long long>(s_run.m_accepted[1]));
    fprintf(file, "Callback turns taken:                  %llu\n", static_cast<unsigned long long>(s_run.m_calls));
    fprintf(file, "MISMATCHES:                            %llu\n", static_cast<unsigned long long>(mismatches));
    fprintf(file, "  entity changed before its test:      %llu\n", static_cast<unsigned long long>(s_run.m_mismatchInputs));
    fprintf(file, "  callbacks out of the cull's order:   %llu\n", static_cast<unsigned long long>(s_run.m_mismatchOrder));
    fprintf(file, "TRIPWIRE HITS:                         %llu (a callback read the cull state of an entity: look at each caller)\n", static_cast<unsigned long long>(s_run.m_tripwire));
    fprintf(file, "ACCEPTED DIFFERENCES:                  %llu\n", static_cast<unsigned long long>(s_run.m_freed + s_run.m_created));
    fprintf(file, "  entity freed before its turn:        %llu\n", static_cast<unsigned long long>(s_run.m_freed));
    fprintf(file, "  entity created by a callback:        %llu (the original could accept it in the same frame, now it waits for the next one)\n", static_cast<unsigned long long>(s_run.m_created));
    fprintf(file, "Result: %s\n", mismatches || s_run.m_tripwire ? "TO LOOK AT" : (s_run.m_framesDeferred ? "equivalent on the frames checked" : "nothing checked"));
    WriteDetails(file, "Mismatches", s_mismatchDetails, mismatches);
    WriteDetails(file, "Tripwire hits, one line per caller", s_tripwireDetails, s_run.m_tripwire);
    WriteDetails(file, "Accepted differences", s_acceptedDetails, s_run.m_freed + s_run.m_created);
    fprintf(file, "\n");
    fclose(file);

    ConsoleWriteA("entityFrameTrace: run %u, %u frames checked, %llu mismatches, %llu tripwire hits, %llu accepted differences. Written to Logs\\EntityFrameTrace.log", DEFAULT_COLOR, s_run.m_number, s_run.m_framesDeferred, static_cast<unsigned long long>(mismatches), static_cast<unsigned long long>(s_run.m_tripwire), static_cast<unsigned long long>(s_run.m_freed + s_run.m_created));
}

int32_t ConsoleCommand_EntityFrameTrace(const char* command, const char* arguments) {
    if (arguments && !SStrCmpI(arguments, "start", STORM_MAX_STR)) {
        uint32_t number = s_run.m_number + 1;
        memset(&s_run, 0, sizeof(s_run));
        s_run.m_number = number;
        s_mismatchDetails.clear();
        s_tripwireDetails.clear();
        s_acceptedDetails.clear();
        s_tripwireCallers.clear();
        s_active = true;
        ConsoleWriteA("entityFrameTrace: run %u started", DEFAULT_COLOR, number);
    } else if (arguments && !SStrCmpI(arguments, "stop", STORM_MAX_STR) && s_active) {
        s_active = false;
        WriteRun("stopped");
    } else if (arguments && !SStrCmpI(arguments, "dump", STORM_MAX_STR) && s_active) {
        WriteRun("still running");
    } else {
        ConsoleWriteA("entityFrameTrace start | stop | dump. The trace is %s.", DEFAULT_COLOR, s_active ? "running" : "stopped");
    }

    return 1;
}

}

void EntityFrameTraceRegisterConsoleCommands() {
    ConsoleCommandRegister("entityFrameTrace", ConsoleCommand_EntityFrameTrace, CATEGORY_DEBUG, "start | stop | dump: checks the deferred entity callbacks against the original order, into Logs\\EntityFrameTrace.log");
    s_cvDeferred = CVar::Register("entityLogicDeferred", "1: the entity callbacks run after the cull. 0: in the middle of it, as in the original", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_DEBUG, false, nullptr, false);
    // Register archives every variable; a route left at 0 must not come back in the next session.
    s_cvDeferred->m_flags &= ~CVAR_FLAGS::CVAR_ARCHIVE;
}

void EntityFrameTraceBeginFrame() {
    s_frameInline = s_cvDeferred && !s_cvDeferred->m_intValue;
    s_frameOn = s_active;
    s_inLogic = false;
    s_lines.clear();
    s_cursor = 0;
    s_lastGuid = 0;
    s_lastFunc = nullptr;
}

// The route of this frame: read once a frame, so that a frame never mixes both.
bool EntityFrameTraceInline() {
    return s_frameInline;
}

// One line per entity test of the cull, before the test writes anything.
void EntityFrameTraceTest(CMapEntity* entity) {
    if (!s_frameOn) {
        return;
    }

    TraceLine line = {};
    line.m_entity = entity;
    line.m_guid = entity->funcParam64;
    CaptureInputs(line.m_inputs, entity, entity->culled);
    s_lines.push_back(line);
    s_run.m_tests++;
}

void EntityFrameTraceAccepted(CMapEntity* entity, uint32_t set, uint32_t slot, uint32_t callFlags) {
    if (!s_frameOn) {
        return;
    }

    // The hidden set is filled without a test of the cull: its lines are always their own.
    if (set == 1 || s_lines.empty() || s_lines.back().m_entity != entity || s_lines.back().m_accepted) {
        TraceLine line = {};
        line.m_entity = entity;
        line.m_guid = entity->funcParam64;
        CaptureInputs(line.m_inputs, entity, entity->culled);
        s_lines.push_back(line);
        s_run.m_tests++;
    }

    TraceLine& line = s_lines.back();
    line.m_set = static_cast<uint8_t>(set);
    line.m_slot = slot;
    line.m_accepted = 1;
    line.m_callFlags = static_cast<uint8_t>(callFlags);
    s_run.m_accepted[set]++;
}

// The cull is over and the callbacks start: the cull state every line must still have at its turn.
void EntityFrameTraceBeginLogic() {
    if (!s_frameOn) {
        return;
    }

    for (TraceLine& line : s_lines) {
        if (!line.m_gone) {
            line.m_culledAtLogic = line.m_entity->culled;
        }
    }

    s_inLogic = true;
}

void EntityFrameTraceCall(CMapEntity* entity) {
    if (!s_frameOn) {
        return;
    }

    s_run.m_calls++;
    uint32_t found = s_cursor;

    while (found < s_lines.size() && !(s_lines[found].m_accepted && !s_lines[found].m_gone && s_lines[found].m_entity == entity)) {
        found++;
    }

    if (found == s_lines.size()) {
        s_run.m_mismatchOrder++;
        AddDetail(s_mismatchDetails, "frame %u: the callback of entity %p (GUID %016llX) runs, and the cull did not add that entity after line %u.", Frame(), entity, static_cast<unsigned long long>(entity->funcParam64), s_cursor);
    } else {
        // The original ran the callbacks of the hidden set after the whole cull as well: nothing to watch from there.
        if (s_lines[found].m_set == 1) {
            s_inLogic = false;
        }

        for (; s_cursor <= found; s_cursor++) {
            if (!s_frameInline) {
                Recheck(s_cursor);
            }

            if (s_cursor < found && s_lines[s_cursor].m_accepted && !s_lines[s_cursor].m_gone) {
                s_run.m_mismatchOrder++;
                AddDetail(s_mismatchDetails, "frame %u, line %u: entity %p (GUID %016llX) was added by the cull and its callback was skipped.", Frame(), s_cursor, s_lines[s_cursor].m_entity, static_cast<unsigned long long>(s_lines[s_cursor].m_guid));
            }
        }
    }

    s_lastGuid = entity->funcParam64;
    s_lastFunc = reinterpret_cast<void*>(entity->m_func);
}

void EntityFrameTraceEndLogic() {
    if (!s_frameOn) {
        return;
    }

    for (; s_cursor < s_lines.size(); s_cursor++) {
        if (!s_frameInline) {
            Recheck(s_cursor);
        }

        if (s_lines[s_cursor].m_accepted && !s_lines[s_cursor].m_gone) {
            s_run.m_mismatchOrder++;
            AddDetail(s_mismatchDetails, "frame %u, line %u: entity %p (GUID %016llX) was added by the cull and its callback never ran.", Frame(), s_cursor, s_lines[s_cursor].m_entity, static_cast<unsigned long long>(s_lines[s_cursor].m_guid));
        }
    }

    if (s_frameInline) {
        s_run.m_framesInline++;
    } else {
        s_run.m_framesDeferred++;
    }

    s_inLogic = false;
    s_frameOn = false;
}

void EntityFrameTraceFreed(CMapEntity* entity) {
    if (!s_frameOn) {
        return;
    }

    for (TraceLine& line : s_lines) {
        if (line.m_entity == entity) {
            line.m_gone = 1;
        }
    }
}

// A callback made an entity. The original could accept it in the same frame, when it landed in a group culled later.
void EntityFrameTraceCreated(CMapEntity* entity) {
    if (!s_inLogic) {
        return;
    }

    s_run.m_created++;
    AddDetail(s_acceptedDetails, "frame %u: entity %p was created during the callbacks and waits for the next frame. Last callback: %s, GUID %016llX, image offset %llX.", Frame(), entity, CallbackName(s_lastFunc), static_cast<unsigned long long>(s_lastGuid), static_cast<unsigned long long>(ImageOffset(s_lastFunc)));
}

// A reader of the cull state. During the callbacks it sees the whole cull, where the original showed it the part
// done so far.
void EntityFrameTraceTripwire(const char* reader) {
    if (!s_inLogic) {
        return;
    }

    s_run.m_tripwire++;
    void* stack[6] = {};
    CaptureStackBackTrace(2, 6, stack, nullptr);

    for (void* caller : s_tripwireCallers) {
        if (caller == stack[0]) {
            return;
        }
    }

    s_tripwireCallers.push_back(stack[0]);
    AddDetail(s_tripwireDetails, "frame %u: %s, during the callback of GUID %016llX (%s). Callers, image offsets: %llX %llX %llX %llX %llX %llX.", Frame(), reader, static_cast<unsigned long long>(s_lastGuid), CallbackName(s_lastFunc),
        static_cast<unsigned long long>(ImageOffset(stack[0])), static_cast<unsigned long long>(ImageOffset(stack[1])), static_cast<unsigned long long>(ImageOffset(stack[2])), static_cast<unsigned long long>(ImageOffset(stack[3])), static_cast<unsigned long long>(ImageOffset(stack[4])), static_cast<unsigned long long>(ImageOffset(stack[5])));
}

#endif
