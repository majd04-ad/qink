# 31. `.qink` files are ZIP containers

- Status: Accepted; an unreadable picture no longer refuses the file since ADR
  0046, the 1 GiB limit became a question with ADR 0036, the packages' systems
  changed with ADR 0034
- Date: 2026-12-08
- Changed since: how large a file may be ([ADR 0036](0036-very-large-documents.md));
  at most 100,000 entries, also when writing, stored or deflated only, and
  entries outside `images/` and `pdfs/` are left alone ([ADR 0045](0045-document-version-8.md)).
  Where no file can be made beside it, a file is written in place as
  [ADR 0049](0049-writing-in-place.md) says.
  The format as it is now: [file-format.md](../file-format.md).

## Context

A `.qink` was one gzipped XML document, with pictures in it as base64
text: a third larger than the pictures, and decoded from text on every
open. Autosave (roadmap 13) and PDF annotation (roadmap 14) need more: a
PDF must travel inside the document, and autosave should not have to
re-encode what has not changed. New kinds of content (a thumbnail,
recordings, attachments) need a place of their own. Both format changes
are to land before 1.0, so that older builds lose the ability to open new
files once.

## Decision

**The layout.** A `.qink` saved by QInk is a ZIP archive:

```
note.qink
├── mimetype        first, stored, no extra field: application/x-qink
├── document.xml    deflated: pages, strokes, text, each picture's place
└── images/         each picture as its own PNG or JPEG file, stored
```

`mimetype` sits at offset 30 as in ODF and EPUB, so the file's type shows
in its first bytes; the MIME type file matches it there (`magic`) and
declares it a kind of `application/zip`. Every save writes a ZIP, also
without pictures. Document version 6. Later content gets a folder beside
`images/` (PDFs: `pdfs/`, roadmap 14).

**Pictures never change.** QInk sets a picture's pixels only when it comes
in; moving, turning and stretching change its matrix in the XML. So an
entry is named by its content, `images/<SHA-256 in hex>.png` or `.jpg`,
written as `<image src="..." matrix="..."/>`: the same picture pasted
twice is one entry, and a name always means the same bytes, which
autosave can rely on. A picture read from a file keeps its bytes; a pasted
one is encoded as PNG at its first save, and that PNG and the name are
shared by the picture and all its copies, also those undo made before
(`Image::fileData`, `entryName`, const and locked, so that saving changes
nothing and may run on another thread). A picture with no pixels, as an
older file with broken base64 opens with, is left out when saving.

**Saving** builds the archive in memory and writes it with `QSaveFile`, as
gzipped files were (`writeFileSafely`): the old file is replaced only once
the new one is complete, written in place where no file can be made beside
it. The whole file is written each time.

**Opening.** A file starting with `PK\x03\x04` is a container; gzipped and
plain XML open as before, so older `.qink` and `.moj` files still open and
are saved in the new form. `document.xml` must be there; `mimetype` is
checked when present (another tool may leave it out). Against crafted
files (`QInkDoc::Container::Reader`): at most 10,000 entries; each entry
and all entries read together unpack to at most 1 GiB, counted while
unpacking, never taken from the archive's own sizes; each entry is read
once, and a picture named many times is decoded once, its copies sharing
it. Nothing is unpacked to disk. A named picture that is missing or does
not decode, or a `mimetype` that is not QInk's, refuses the file and
leaves the open document as it was. (Since
[ADR 0046](0046-pictures-in-files.md) such a picture no longer does: a
placeholder is shown, and what the file has of it is kept.)

**Elsewhere.** The clipboard between QInk processes keeps its pictures in
its XML (one piece of data). The side panel's saved drawings (ADR 0030)
are containers too; those kept before still show.

**libzip** reads and writes the archives (`src/core/formats/container`).
It is BSD-3-Clause, which GPL-3.0-or-later accepts, and packaged nearly
everywhere; CMake finds its installed CMake package (`libzip::zip`).
Locally and in distribution packages the system's libzip is used. CI and
the release packages build libzip themselves, the same way on Linux, macOS
and Windows (`.github/scripts/build-libzip.sh`): version 1.11.4, checked
against its SHA-256 (the one Arch's package has), static, deflate only (no
bzip2, lzma, zstd or encryption), for macOS 12 and Apple silicon and Intel
in the release. QInk links it in, so no package carries a libzip library;
as its licence asks, the AppImage, the Windows zip and the macOS app carry
its notice. To move to a newer libzip, change the version and checksum at
the top of the script.

Set aside:

- Embedding minizip: about 5,000 lines of old C to keep secure and free of
  warnings, with no help for safe saving; minizip from the system is a new
  dependency as well. Qt's own ZIP classes (private API), KArchive, and a
  ZIP reader and writer of QInk's own on zlib.
- Homebrew's, Ubuntu's or vcpkg's libzip in the release packages:
  Homebrew's is arm64-only for macOS 15, so the universal macOS 12 app
  could not use it; Ubuntu 22.04's (the AppImage's) brings bzip2, xz, zstd
  and a crypto library along; three sources would mean three versions.
- Writing only what changed (appending to the archive): a crash in the
  middle could damage the only copy. Making autosave cheap is autosave's
  own design.
- Encoding a pasted picture when it is pasted: every paste of a large
  screenshot would wait for it.
- Opening a file without a picture it lacks: the next save would lose it
  for good.
- One XML per page.

## Consequences

- QInk 0.3 and older cannot open files saved from now on, nor show saved
  drawings kept from now on (they skip them).
- Opening a document with pictures is faster: 20 photos (21.6 MB) open in
  474 ms instead of 1,103 ms (a debug build). A document of only ink opens
  as before; its file is about the same size.
- Building QInk needs libzip (README).
- Not limited yet: the pixels of many different pictures, each small in
  the file but large when decoded. Bytes are limited; decoded pixels may
  need a budget with autosave or PDFs. (Limited since
  [ADR 0046](0046-pictures-in-files.md).)
- Tests: `tst_fileformat` (archives built and read, their layout, the
  limits; saving and opening containers, pictures as entries named by
  content, shared and decoded once; damaged, foreign and re-zipped
  containers; pictures with no pixels; the clipboard's pictures inline),
  `tst_settings` (saved drawings as containers, older ones still shown).
