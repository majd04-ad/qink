// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/sizelimit.h"
#include "core/formats/loadprogress.h"

#include <atomic>
#include <utility>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_UNIX)
#include <unistd.h>
#endif

namespace QInkDoc::SizeLimit
{

namespace
{

// Read on reading threads, set by tests.
std::atomic<qint64> s_memoryForTests = 0;
std::atomic<qint64> s_askAboveForTests = 0;

qint64 physicalMemory()
{
#if defined(Q_OS_WIN)
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status)) {
        return qint64(status.ullTotalPhys);
    }
    return 0;
#elif defined(Q_OS_UNIX)
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long pageSize = sysconf(_SC_PAGE_SIZE);
    return pages > 0 && pageSize > 0 ? qint64(pages) * qint64(pageSize) : 0;
#else
    return 0;
#endif
}

}

qint64 machineMemory()
{
    if (const qint64 forTests = s_memoryForTests; forTests > 0) {
        return forTests;
    }
    static const qint64 memory = [] {
        const qint64 bytes = physicalMemory();
        return bytes > 0 ? bytes : FallbackMemory;
    }();
    return memory;
}

qint64 askAbove()
{
    const qint64 forTests = s_askAboveForTests;
    return forTests > 0 ? forTests : DefaultAskAbove;
}

qint64 stopAbove()
{
    return machineMemory() / 2;
}

Verdict verdict(const Size &size)
{
    if (size.needed() > stopAbove()) {
        return Verdict::Stop;
    }
    // Or more memory than any document that unpacks to less may need.
    return size.unpacked() > askAbove() || size.needed() > XmlFactor * askAbove() ? Verdict::Ask : Verdict::Open;
}

void setMachineMemoryForTests(qint64 bytes)
{
    s_memoryForTests = bytes;
}

void setAskAboveForTests(qint64 bytes)
{
    s_askAboveForTests = bytes;
}

Gate::Gate(LoadProgress *progress)
    : m_progress(progress)
{
}

bool Gate::allow(const Size &size)
{
    const std::lock_guard lock(m_mutex);
    m_size = size;
    return allowed();
}

bool Gate::add(const Size &more)
{
    const std::lock_guard lock(m_mutex);
    m_added = {m_added.xml + more.xml, m_added.other + more.other, m_added.pixels + more.pixels, m_added.objects + more.objects};
    return allowed();
}

bool Gate::cancelled() const
{
    return m_progress && m_progress->cancelled();
}

ObjectCount::ObjectCount(Gate &gate)
    : m_gate(gate)
{
}

bool ObjectCount::addOne()
{
    constexpr int Batch = 1024; // the gate is shared by the threads: not asked for each
    ++m_waiting;
    return m_waiting < Batch ? !m_gate.cancelled() : flush();
}

bool ObjectCount::flush()
{
    return m_gate.add({0, 0, 0, ObjectBytes * std::exchange(m_waiting, 0)}) && !m_gate.cancelled();
}

bool Gate::allowed()
{
    if (m_stopped) {
        return false; // answered on another thread: not asked again
    }
    const Size size{m_size.xml + m_added.xml, m_size.other + m_added.other, m_size.pixels + m_added.pixels, m_size.objects + m_added.objects};
    m_stopped = true; // unless it goes on
    if (m_progress) {
        m_progress->measured = size;
    }
    switch (verdict(size)) {
    case Verdict::Open:
        m_stopped = false;
        return true;
    case Verdict::Stop:
        if (m_progress) {
            m_progress->stoppedForSize = true;
        }
        return false;
    case Verdict::Ask:
        break;
    }
    if (m_asked) {
        m_stopped = false;
        return true;
    }
    if (!m_progress) {
        return false;
    }
    m_asked = true;
    if (!m_progress->askToOpenLarge || !m_progress->askToOpenLarge(size)) {
        m_progress->cancel();
        return false;
    }
    m_stopped = false;
    return true;
}

}
