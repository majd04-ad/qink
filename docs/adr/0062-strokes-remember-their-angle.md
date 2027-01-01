# 62. Strokes remember their angle

- Status: Accepted
- Date: 2027-01-01

## Context

A turned selection keeps a turned box, and a new selection takes the angle its
elements share. Text and pictures have theirs in their matrix. A stroke has only
its points, which lie where the turn left them, so strokes turned together came
back in an upright box as soon as they were let go of: they could no longer be
stretched along their own sides, or turned back level.

## Decision

- Every stroke has an angle: how far it was turned since it was drawn. A turn
  adds to it, moving and stretching along the box leave it, and a copy, an undo
  step and the parts an eraser leaves keep it.
- A new selection's box takes the angle all its elements share, strokes too. If
  they share none, it is upright, as before.
- The angle is saved as `angle` on `<stroke>`: document version 9. It is left out
  when it is 0, so that strokes never turned take no room. `readversion` stays
  8: QInk 0.5 to 1.0 open the file and show it the same, without the angles.
- Elements that come from the clipboard of another QInk, and saved drawings, take
  their shared angle in the same way. Text and pictures do too now.

Not chosen:

- A matrix on the stroke, as text and pictures have. The points would no longer
  be page positions, and all that reads them (erasing, selecting, drawing) would
  have to map them first.
- Groups: strokes turned together would be tied together, and a stroke drawn
  beside them would not be.
- Finding the angle from the points. Handwriting does not show it.

## Consequences

- An older QInk says that such a file is from a newer version, and does not save
  over it. That is so for every file this version saves, turned or not.
- Strokes turned before this version are not known to be turned.
- `.xopp` has no place for the angle: exported and opened again, the strokes lie
  the same, and their box is upright.
