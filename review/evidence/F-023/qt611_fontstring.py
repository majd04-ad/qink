# Prints what QFont::toString() of this Qt writes, and what its fromString() does with the
# 16-field (Qt 6.0-6.10) and 19-field (Qt 6.11+) forms.
import sys
from PySide6.QtCore import qVersion
from PySide6.QtGui import QGuiApplication, QFont
app = QGuiApplication(sys.argv)
print("Qt", qVersion())
f = QFont("DejaVu Serif", 24, QFont.Weight.Bold, True)
s = f.toString()
print("toString:", s, "| fields:", len(s.split(",")))
print("default :", QFont().toString(), "| fields:", len(QFont().toString().split(",")))
for d in ["DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1",
          "DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1,,0,0",
          "DejaVu Serif,24,-1,5,75,1,0,0,0,0",
          "DejaVu Serif,24,-1,5,75,1,0,0,0,0,Bold Italic"]:
    g = QFont()
    ok = g.fromString(d)
    print("fromString(%d fields) -> %s : %s %s w%d" % (len(d.split(",")), ok, g.family(), g.pointSizeF(), g.weight().value if hasattr(g.weight(), "value") else int(g.weight())))
