// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SIZELIMIT_H
#define SIZELIMIT_H

#include <QtGlobal>

namespace QInkDoc
{

class LoadProgress;

// How large a document is, and whether QInk opens it (ADR 0036): past a size it asks first, and
// one needing more than half the machine's memory is not opened at all. Save warns before writing
// such a document.
namespace SizeLimit
{

// What a document needs in memory, for each byte of its page XML: points, buffers and undo
// history take several times the XML they come from. Measured on the stress benchmark
// (2026-12-12): file A opened at 6.25 times its XML (besides its pictures and PDF), file E at 5.4;
// rounded up, to be strict.
inline constexpr qint64 XmlFactor = 7;
// Past this much unpacked, opening asks first: 1 GiB.
inline constexpr qint64 DefaultAskAbove = qint64(1) << 30;
// The memory assumed when the machine's cannot be read: a common laptop's.
inline constexpr qint64 FallbackMemory = qint64(8) << 30;

struct Size {
    qint64 xml = 0; // page XML, unpacked
    qint64 other = 0; // pictures, PDFs and anything else, as they are
    qint64 unpacked() const
    {
        return xml + other;
    }
    // The memory the document is estimated to need.
    qint64 needed() const
    {
        return XmlFactor * xml + other;
    }
    bool operator==(const Size &) const = default;
};

enum class Verdict { Open, Ask, Stop };

// The machine's total physical memory: the same answer every time, unlike its free memory.
qint64 machineMemory();
// Past this much unpacked, opening asks first.
qint64 askAbove();
// A document needing more than this is not opened: half the machine's memory, the rest being
// for the system and the other programs.
qint64 stopAbove();
Verdict verdict(const Size &size);

// For tests: the machine's memory and the question's size; 0 gives back the real ones.
void setMachineMemoryForTests(qint64 bytes);
void setAskAboveForTests(qint64 bytes);

// Decides, as a document's size becomes known, whether reading it goes on: past askAbove() it
// asks progress's askToOpenLarge, once a document; past stopAbove() it stops without asking.
class Gate
{
public:
    explicit Gate(LoadProgress *progress);
    // False if reading is to stop: progress is then stoppedForSize, or cancelled (a No, or nobody
    // to ask). The size is kept in progress's measured. Without a progress, a document past
    // askAbove() is refused, as with nobody to ask.
    bool allow(const Size &size);

private:
    LoadProgress *m_progress;
    bool m_asked = false;
};

}

}

#endif // SIZELIMIT_H
