#include <cstdint>
#include <cstring>
#include "engine/blizzard-core/mpq/SFileArchives.h"
#include "engine/blizzard-core/mpq/MPQGlobals.h"
#include "engine/blizzard-core/system/Process.h"

Blizzard::Lock::ConstructOnce<System_MPQGlobals::Globals> System_MPQGlobals::s_globals;

static System_MPQGlobals::RegisterGlobalStorage s_registerGlobalStorage;

bool System_MPQGlobals::ArchiveLess::operator()(const System_SFile::ARCHIVEREC* a, const System_SFile::ARCHIVEREC* b) const {
    if (a->priority == b->priority) {
        return a->id > b->id;
    }

    return a->priority > b->priority;
}

System_MPQGlobals::Globals::Globals() {
    this->m_mopaq.m_directAccess = 0;

    if (!Blizzard::Process::GetProcessDirectory(this->m_mopaq.m_basePath, sizeof(this->m_mopaq.m_basePath))) {
        this->m_mopaq.m_basePath[0] = '\0';
    }

    this->m_mopaq.m_openCallback = nullptr;
    this->m_mopaq.m_openCallbackParam = nullptr;
}

System_MPQGlobals::ArchiveList* System_MPQGlobals::GetArchiveList() {
    return &s_globals.Get()->m_archives;
}

Blizzard::Lock::RMutex* System_MPQGlobals::GetArchiveLock() {
    return &s_globals.Get()->m_archiveLock;
}

System_MPQGlobals::MopaqGlobals* System_MPQGlobals::GetMopaqGlobals() {
    return &s_globals.Get()->m_mopaq;
}

Blizzard::Lock::RMutex* System_MPQGlobals::GetMopaqGlobalsLock() {
    return &s_globals.Get()->m_mopaqLock;
}

System_MPQGlobals::WorkerPool* System_MPQGlobals::GetWorkerPool() {
    return &s_globals.Get()->m_workerPool;
}

uint32_t System_MPQGlobals::Worker::ThreadProc(void* param) {
    Worker* worker = static_cast<Worker*>(param);

    Blizzard::Lock::EventWaitForever(worker->start.m_event);

    while (worker->m_proc) {
        worker->m_proc(worker->param);
        worker->m_proc = nullptr;
        worker->param = nullptr;
        Blizzard::Lock::EventSet(worker->done.m_event);
        Blizzard::Lock::EventWaitForever(worker->start.m_event);
    }

    return 0;
}

System_MPQGlobals::Worker::Worker() {
    this->m_proc = nullptr;
    this->param = nullptr;
    Blizzard::Thread::Create(ThreadProc, this, &this->thread, "", 0, 0x40000);
}

void System_MPQGlobals::WorkerPool::Acquire(uint32_t count, Worker** workers) {
    uint32_t i = 0;

    if (!count) {
        return;
    }

    Blizzard::Lock::MutexEnter(this->m_mutex.m_mutex);

    for (; i < count && !this->m_workers.empty(); i++) {
        workers[i] = this->m_workers.back();
        this->m_workers.pop_back();
    }

    for (; i < count; i++) {
        workers[i] = new Worker();
    }

    Blizzard::Lock::MutexLeave(this->m_mutex.m_mutex);
}

void System_MPQGlobals::WorkerPool::Release(uint32_t count, Worker** workers) {
    if (!count) {
        return;
    }

    Blizzard::Lock::MutexEnter(this->m_mutex.m_mutex);

    do {
        this->m_workers.push_back(*workers++);
    } while (--count);

    Blizzard::Lock::MutexLeave(this->m_mutex.m_mutex);
}

System_SFile::ARCHIVEREC* System_MPQGlobals::FindArchiveByName(const char* name) {
    ArchiveList* archives = GetArchiveList();

    for (ArchiveList::iterator it = archives->begin(); it != archives->end(); ++it) {
        if (name && *it && !_stricmp(name, (*it)->name)) {
            return *it;
        }
    }

    return nullptr;
}

System_MPQGlobals::Globals::~Globals() = default;

System_MPQGlobals::WorkerPool::~WorkerPool() {
    for (std::vector<Worker*>::iterator it = this->m_workers.begin(); it != this->m_workers.end(); ++it) {
        delete *it;
    }
}

System_MPQGlobals::Worker::~Worker() {
    this->m_proc = nullptr;
    Blizzard::Lock::EventSet(this->start.m_event);
    Blizzard::Thread::WaitForever(this->thread);
    Blizzard::Thread::Close(this->thread);
}

void System_MPQGlobals::RegisterGlobalStorage::Shutdown() {
    if (s_globals.m_constructed) {
        reinterpret_cast<Globals*>(s_globals.m_storage)->~Globals();
        s_globals.m_constructed = false;
        s_globals.m_count.m_value = 0;
    }
}

System_MPQGlobals::RegisterGlobalStorage::RegisterGlobalStorage() : Blizzard::Using::Use("Blizzard::Mopaq") {
    System_Using::Intern(this->m_name)->shutdownproc = System_MPQGlobals::RegisterGlobalStorage::Shutdown;
    Blizzard::Using::DependsOn("Blizzard::Mopaq", "Blizzard::Memory");
    Blizzard::Using::DependsOn("Blizzard::Mopaq", "Blizzard::File");
    Blizzard::Using::DependsOn("Blizzard::Mopaq", "Blizzard::ThreadLocalStorage");
    Blizzard::Using::DependsOn("Blizzard::ThreadLocalStorage", "Blizzard::Memory");
}
