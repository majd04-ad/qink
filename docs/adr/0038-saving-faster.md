# 38. Saving faster

- Status: Accepted; the XML and the archive are no longer held whole since
  [ADR 0051](0051-files-written-as-they-are-made.md)
- Date: 2026-12-15

## Context

Saving the stress file A (1.17 million strokes, 862 MB of XML) took
94 s, and its recovery copy 91 s. Measured, a quarter of that was
writing the XML, mostly turning numbers into text through a `QString`
each, and three quarters was compressing it: libzip's default deflate
level is zlib's slowest, 9. On A's XML, level 9 takes 78 s for 324 MB,
level 6 23 s for 328 MB, level 1 7.4 s for 509 MB.

What QInk writes must not change: the same text, character for
character, as earlier versions wrote.

## Decision

**Deflate at level 6**, zlib's normal level (`Container::build`). Files
are about 1% larger. The ZIP header records the level (general purpose
bits 1-2, now 00 "normal"), and a test reads it. Reading is not affected.

**Numbers through `NumberText`** (`core/formats/numbertext`): the same
characters as `QString::number(value, 'g', precision)`, written into
bytes without a `QString` each, whatever the system's language.
`Stroke::toXml` (precision 6) and the Xournal++ export (precision 10)
write a stroke's numbers straight into one buffer.

`std::to_chars` was the plan, and it is not used: it rounds an exact half
to even (1234565 at 6 digits: `1.23456e+06`), where Qt, and so every file
QInk has written, rounds it away from zero (`1.23457e+06`); and
libstdc++'s `to_chars` at a given precision is slow. `NumberText` makes
the digits itself: the value is scaled by an exact power of ten so that
the digits wanted are its whole part, and rounded. One rounding of a
number below 10^10 errs by under 2e-6, so a fraction more than 1e-5 from
a half rounds as the exact value would. Anything nearer a half, any value
outside 1e-5 to 1e15, and any precision above 10 is left to
`QString::number`. A test compares it with Qt on 2.5 million values:
random page coordinates, numbers with two decimals, exponents from 2^-30
to 2^30, powers of ten, exact halves and values just outside the window.

The macOS minimum stays 12.0: raising it to 13.3 was only for
`to_chars` of doubles.

## Measured

On A (Intel i7-1360P), before and after:

| | Before | After |
|---|---|---|
| Save | 94.4 s | 37.0 s |
| Recovery copy | 91.3 s | 34.3 s |
| Writing the XML | 26.4 s | 12.4 s |
| Compressing it | 80.2 s | 23.2 s |
| File size | 525,826,945 B | 530,353,471 B (+0.86%) |

Nothing else got slower.

Set aside:

- Level 1: three times faster again, but files half as large again.
- `std::to_chars`: different bytes on exact halves, and macOS 13.3.
- `to_chars` with a check for exact halves: right, but slower than
  `NumberText` and still macOS 13.3.
- Compressing on several threads: needs a deflate that can be split;
  set aside for now.

## Consequences

- Saving a large document is two and a half times as fast; most of what
  is left is compressing, on one thread.
- A hand-written number formatter is QInk's to keep right. Its test
  against Qt is the guard; any change to it must keep that test passing.
- Tests: `tst_fileformat` (`containerDeflatesAtNormalLevel`,
  `numberTextIsQtsText`, `numberTextIgnoresTheSystemLanguage`,
  `strokeXmlIsWrittenAsBefore`), `tst_xopp` (`xoppStrokeIsWrittenAsBefore`).
