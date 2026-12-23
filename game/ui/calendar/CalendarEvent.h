#ifndef WOW_SOURCE_UI_CALENDAREVENT_H
#define WOW_SOURCE_UI_CALENDAREVENT_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/world/time/WowTime.h"
#include "game/entities/objects/WGUID.h"

class CDataStore;

// Invite status; names follow s_eventStatusStrings.
enum CALENDAR_STATUS : uint32_t {
    CALENDAR_STATUS_INVITED = 0,
    CALENDAR_STATUS_ACCEPTED = 1,
    CALENDAR_STATUS_DECLINED = 2,
    CALENDAR_STATUS_CONFIRMED = 3,
    CALENDAR_STATUS_OUT = 4,
    CALENDAR_STATUS_STANDBY = 5,
    CALENDAR_STATUS_SIGNEDUP = 6,
    CALENDAR_STATUS_NOT_SIGNEDUP = 7,
    CALENDAR_STATUS_TENTATIVE = 8,
    NUM_CALENDAR_STATUS_STRINGS = 9,
    // Server-only removal status in invite-removed alerts; has no display string.
    CALENDAR_STATUS_REMOVED = 9,
};

// Invitee moderation rank; names follow the strings the calendar Lua API returns.
enum CALENDAR_MODERATOR_STATUS : uint8_t {
    CALENDAR_MODERATOR_STATUS_NONE = 0,
    CALENDAR_MODERATOR_STATUS_MODERATOR = 1, // "MODERATOR"
    CALENDAR_MODERATOR_STATUS_CREATOR = 2, // "CREATOR"
};

// Invite kind; Lua reports it one-based.
enum CALENDAR_INVITE_TYPE : uint8_t {
    CALENDAR_INVITE_TYPE_NORMAL = 0,
    CALENDAR_INVITE_TYPE_GUILD = 1, // Guild event entry: CALENDAR_DAY_FLAG_GUILD_INVITE, cannot be moderated.
};

class EventInviteInfo {
    public:
    uint64_t m_inviteID;
    WOWGUID m_guid;
    uint32_t m_responseTime;
    uint8_t m_level;
    uint8_t m_status;
    uint8_t m_moderatorStatus; // CALENDAR_MODERATOR_STATUS
    uint8_t m_inviteType; // CALENDAR_INVITE_TYPE
    char m_notes[128];

    EventInviteInfo();
};

inline EventInviteInfo::EventInviteInfo() {
    this->m_inviteID = 0;
    this->m_guid = WOWGUID();
    this->m_responseTime = 0;
    this->m_level = 0;
    this->m_status = CALENDAR_STATUS::CALENDAR_STATUS_INVITED;
    this->m_moderatorStatus = CALENDAR_MODERATOR_STATUS_NONE;
    this->m_inviteType = CALENDAR_INVITE_TYPE_NORMAL;
    this->m_notes[0] = '\0';
}

// Invite list sort keys; names follow the CalendarEventSortInvites criterion strings.
enum INVITE_SORT_CRITERION : uint32_t {
    INVITE_SORT_NAME = 0, // "name"
    INVITE_SORT_LEVEL = 1, // "level"
    INVITE_SORT_CLASS = 2, // "class"
    INVITE_SORT_STATUS = 3, // "status"
    INVITE_SORT_PARTY = 4, // "party"
    INVITE_SORT_NOTES = 5, // "notes"
    NUM_INVITE_SORT_CRITERIA = 6,
};

struct InviteSortCriterion {
    uint32_t m_criterion; // INVITE_SORT_CRITERION
    uint8_t m_reverse;
};

// Editable event type (CGCalendarEvent::m_type); names follow s_eventTypeStrings.
enum CALENDAR_TYPE : uint32_t {
    CALENDAR_TYPE_RAID = 0,
    CALENDAR_TYPE_DUNGEON = 1,
    CALENDAR_TYPE_PVP = 2,
    CALENDAR_TYPE_MEETING = 3,
    CALENDAR_TYPE_OTHER = 4,
    NUM_CALENDAR_TYPES = 5,
};

// Event repeat option; names follow s_eventRepeatStrings.
enum CALENDAR_REPEAT : uint32_t {
    CALENDAR_REPEAT_NEVER = 0,
    CALENDAR_REPEAT_WEEKLY = 1,
    CALENDAR_REPEAT_BIWEEKLY = 2,
    CALENDAR_REPEAT_MONTHLY = 3,
    NUM_CALENDAR_REPEATS = 4,
};

class CGCalendarEvent {
    public:
    // Deferred name-cache notification selector; reconstructed names.
    enum INVITE_SIGNAL_TYPE : uint32_t {
        INVITE_SIGNAL_LIST_UPDATE = 0,
        INVITE_SIGNAL_LIST_UPDATE_INITIAL = 1,
        INVITE_SIGNAL_NEW_EVENT = 2,
        INVITE_SIGNAL_NEW_EVENT_COPY = 3,
        INVITE_SIGNAL_OPEN_EVENT = 4,
    };

    uint64_t m_eventID;
    TSGrowableArray<EventInviteInfo*> m_invites;
    uint32_t m_numInvites;
    uint64_t m_selectedInviteID;
    uint64_t m_moderatorInviteID;
    char m_title[128];
    char m_description[1024];
    uint32_t m_type;
    uint32_t m_repeatOption;
    uint32_t m_maxSize;
    WowTime m_date;
    WowTime m_lockoutDate;
    uint32_t m_flags;
    uint8_t m_new;
    uint8_t m_changed;
    WOWGUID m_creatorGUID;
    int32_t m_textureID;
    InviteSortCriterion m_sortCriteria[NUM_INVITE_SORT_CRITERIA];
    uint32_t m_sortType; // INVITE_SORT_CRITERION
    uint32_t m_pendingNames;
    INVITE_SIGNAL_TYPE m_signalType;
    uint32_t m_guildID;

    CGCalendarEvent();
    CGCalendarEvent(WOWGUID guid, uint8_t level, int32_t calendarType);
    ~CGCalendarEvent();
    void Clear();
    void SetTitle(const char* title);
    void SetDescription(const char* description);
    void SetType(uint32_t type);
    void SetRepeatOption(uint32_t repeatOption);
    void SetSize(uint32_t size);
    bool SetDate(uint32_t month, uint32_t monthDay, uint32_t year);
    bool SetTime(uint32_t hour, uint32_t minute);
    bool SetLockoutDate(uint32_t month, uint32_t monthDay, uint32_t year);
    bool SetLockoutTime(uint32_t hour, uint32_t minute);
    void SetTextureID(int32_t textureID);
    void SetFlag(uint32_t flag);
    void ClearFlag(uint32_t flag);
    void SetSignalType(INVITE_SIGNAL_TYPE signalType);
    bool ProcessUpdateEvent(CDataStore* msg);
    void InviteRemoved(WOWGUID guid);
    void UpdateInviteStatus(WOWGUID guid, uint8_t status, uint32_t responseTime);
    void UpdateInviteNotes(WOWGUID guid, const char* notes);
    bool CanModerate(uint32_t index);
    bool SortInvites(uint32_t criterion, bool toggle);
    void SelectInvite(uint32_t index);
    bool IsModerator();
    bool AddEvent();
    bool RemoveEvent();
    bool Update();
    bool Invite(const char* name);
    bool RemoveInvite(uint32_t index);
    bool RemoveInviteByGUID(WOWGUID guid);
    bool InviteRSVP(uint32_t status);
    bool SignUp(uint8_t tentative);
    void UpdateInviteModeratorStatus(WOWGUID guid, uint8_t status);
    bool CanSetInviteStatus(uint32_t index, uint32_t status);
    void SetInviteStatus(uint32_t index, uint32_t status);
    void SetModeratorStatus(uint32_t index, uint32_t status);
    bool ProcessGetEvent(CDataStore* msg, int32_t* status);
    bool ProcessInitialInviteList(CDataStore* msg);
    void AddInvite(uint64_t inviteID, WOWGUID guid, uint8_t level, uint8_t status, uint8_t inviteType, uint32_t responseTime);
    EventInviteInfo* GetInvite(WOWGUID guid);
    int32_t GetInviteIndex(WOWGUID guid);
    int32_t GetSelectedInviteIndex();
};

const char* GetEventStatusString(uint32_t status);

#endif
