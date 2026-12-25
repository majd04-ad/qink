# 51. Files are written as they are made

- Status: Accepted
- Date: 2026-12-25

## Context

A save made the document's whole XML in memory, then the whole archive, and
only then wrote the file. A `.xopp` export held its XML and the gzip of it the
same way. Two things came of that:

- **Memory.** On a document of 5,421 pages (547 MB of XML), a save took
  1,016 MB more while it ran, a recovery copy 966 MB and an export 783 MB. A
  recovery copy is written while one works, unasked.
- **A limit.** zlib was given the XML in one piece and counts it in 32 bits, so
  an export of more than 4 GB of XML failed. A `.xopp` holds a picture again
  each time it is shown, so that is reached sooner than it sounds: 34 pictures
  shown 482 times make 5.2 GiB of XML.

## Decision

**The XML is made one page at a time, as it is compressed, and what comes out
goes to the disk.**

- `SafeFile` (`src/core/formats/safewrite`) gives a device to write to. It lies
  beside the file and takes its place in `commit()`, once whole. Without
  `commit()` (a full disk, Cancel, no memory, "No" to a large document) the
  file is as it was.
- Where no file can be made beside it, the device lies in the recovery folder,
  and `commit()` writes over the file as ADR 0049 describes. It is not in the
  system's temporary folder, which is memory on many systems; that one is used
  only if the recovery folder cannot be made. While the
  file is written over, that one is whole and has a name (`in-place.qink.` and
  six letters): a crash just then leaves it there, beside the recovery copy.
  `Recovery::prune` deletes it a week later.
- `Container::write` has libzip ask for an entry's bytes piece by piece
  (`Entry::next`) and write the archive to the device. libzip is C: an
  exception thrown meanwhile is kept, and thrown on once libzip has returned.
- `GzipDevice` compresses what is written to it and passes it on. The files are
  byte for byte what they were.

How large a document is (ADR 0036) is looked at as each page is made. It only
grows, so the question whether to save one this machine could not open comes as
soon as it is past the limit, and says how much memory it needs at least.
Saved anyway, it is made again from the start.

## Consequences

- On the document above, a save takes 13 MB more, a recovery copy 14 MB and an
  export 2 MB, in the same time.
- A `.xopp` of any size can be exported.
- The file being made lies beside the document for the whole save, not only its
  last moment. A crash meanwhile can leave it there, named as the document with
  six letters after it. QInk does not delete it: outside its own folders it
  does not judge which files are its own.
- A save in place needs room for the document twice on the disk of the recovery
  folder: for the file being made and for the recovery copy. Without room for
  the first, the save fails with the document untouched, even if the document's
  own disk has room; the log says which folder was full. Without room for the
  second, the first is what a crash leaves. The old content is
  still held in memory while it is written over.
- Pictures pasted since the last save are encoded before anything is written,
  as they are named by their bytes. A Cancel is heeded between pages there too.
- `document.xml` has no known size when its entry is begun, so the archive may
  give its sizes in ZIP64 fields. QInk has always read those, as have the
  usual ZIP programs.

## Set aside

- **Holding only the compressed XML in memory.** Half the saving, for the same
  work.
- **A ZIP writer of our own.** libzip does what is needed.
