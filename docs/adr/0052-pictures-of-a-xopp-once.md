# 52. The pictures of a `.xopp` are read once

- Status: Accepted
- Date: 2026-12-25
- Amends: ADR 0036 (what a `.xopp`'s pictures count for), ADR 0039 (what is
  read on threads)

## Context

A `.xopp` writes a picture into its XML, in base64, each time it is shown.
Since ADR 0051 QInk exports such files past 4 GB. It could not open them
again:

- zlib was handed the whole file at once, at most 4 GB of it.
- The XML was held whole, pictures and all, and counted at 7 times its size
  (ADR 0036): 5.2 GiB of XML would "need" 36 GB.
- Each showing was decoded into pixels of its own.

## Decision

**Pictures are taken out of the XML while the file is unpacked, and kept once.**

- `gunzipFile` reads and unpacks the file in chunks, of any size in all.
- `PictureLifter` (`src/core/formats/xopppictures`) takes the chunks. It follows
  the XML just far enough to know a tag from an attribute's value, decodes the
  text of `<image>` and `<teximage>` as it comes, and leaves a token in
  its place: a number after a mark made up for each import, so that no file can
  name a picture by it. The XML that remains is read as before, on threads, cut
  into pieces as if the pictures were in it: decoding them is most of the work
  of a file of photos.
- `LiftedPictures` keeps each picture once, found again by comparing its bytes
  whole. The first showing read decodes it; all showings share those pixels,
  as copies of a picture do.

What cannot be told for certain is left to the XML reader. A picture whose text
has a reference or a tag in it goes back into the XML. From the first comment,
CDATA section or processing instruction on, nothing is lifted. Such pictures are
read as before.

**The size counts what is kept:** the XML without its pictures, each picture's
file once and its pixels once, and 400 bytes for keeping it, as for an element,
so that a file of millions of tiny pictures counts for what it takes. Export measures the same way, so it warns of a
`.xopp` only where importing it would be refused.

## Consequences

- A `.xopp` is judged by what its document takes, not by how often the file
  repeats it.
- A turned picture is exported as a drawing of how it looks, one for each
  angle and size, as the format holds upright pictures only. Those are
  different pictures, and count each.
- More than 4 GB of writing alone still needs about 7 times that in memory, and
  most computers refuse it.
- Unpacking takes the first 30 % of the progress shown (10 % before), as
  pictures' text is decoded in it.
- A plain (not gzipped) `.xopp` past the question's size is asked about while it
  is read, as a gzipped one, with the size found so far.

- A picture's text is no longer checked as XML: invalid UTF-8 or a `]]>` in it
  used to refuse the whole file, and is now passed over like anything else that
  is not base64. So is a control character in it, which used to be named among
  what the import left out.

## Set aside

- **Finding equal pictures by a hash alone.** Comparing the bytes costs less
  than a hash that can be trusted.
- **Reading the XML as it is unpacked, on one thread.** It would hold less,
  and lose the threads (ADR 0039).
