// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pdffixtures.h"

#include <QFile>
#include <QRandomGenerator>

#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <string>

namespace PdfFixtures
{

namespace
{

std::string number(qreal value)
{
    return QString::number(value, 'f', 3).toStdString();
}

std::string rectangle(const QRectF &rect)
{
    return number(rect.x()) + " " + number(rect.y()) + " " + number(rect.width()) + " " + number(rect.height()) + " re f\n";
}

QPDFObjectHandle box(const QRectF &rect)
{
    return QPDFObjectHandle::newFromRectangle(QPDFObjectHandle::Rectangle(rect.left(), rect.top(), rect.right(), rect.bottom()));
}

}

QByteArray pages(const std::vector<Spec> &specs, const QByteArray &password, Encryption encryption)
{
    QPDF pdf;
    pdf.emptyPDF();
    QPDFPageDocumentHelper document(pdf);
    QPDFObjectHandle font =
        pdf.makeIndirectObject(QPDFObjectHandle::parse("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>"));

    for (const Spec &spec : specs) {
        std::string content;
        if (!spec.redSquare.isEmpty()) {
            content += "1 0 0 rg " + rectangle(spec.redSquare);
        }
        if (!spec.text.isEmpty()) {
            content += "0 0 0 rg BT /F1 12 Tf 20 20 Td (" + spec.text.toStdString() + ") Tj ET\n";
        }

        content += spec.lastOfContent.toStdString();

        QPDFObjectHandle fonts = QPDFObjectHandle::newDictionary();
        fonts.replaceKey("/F1", font);
        QPDFObjectHandle resources = QPDFObjectHandle::newDictionary();
        resources.replaceKey("/Font", fonts);

        QPDFObjectHandle page = QPDFObjectHandle::newDictionary();
        page.replaceKey("/Type", QPDFObjectHandle::newName("/Page"));
        page.replaceKey("/MediaBox", box(QRectF(QPointF(0, 0), spec.size)));
        page.replaceKey("/Resources", resources);
        page.replaceKey("/Contents", QPDFObjectHandle::newStream(&pdf, content));
        if (spec.rotate != 0) {
            page.replaceKey("/Rotate", QPDFObjectHandle::newInteger(spec.rotate));
        }
        if (!spec.cropBox.isEmpty()) {
            page.replaceKey("/CropBox", box(spec.cropBox));
        }
        if (!spec.annotation.isEmpty()) {
            const QRectF bounds(QPointF(0, 0), spec.annotation.size());
            QPDFObjectHandle appearance = QPDFObjectHandle::newStream(&pdf, "0 1 0 rg " + rectangle(bounds));
            appearance.getDict().replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
            appearance.getDict().replaceKey("/Subtype", QPDFObjectHandle::newName("/Form"));
            appearance.getDict().replaceKey("/BBox", box(bounds));
            QPDFObjectHandle appearances = QPDFObjectHandle::newDictionary();
            appearances.replaceKey("/N", appearance);
            QPDFObjectHandle annotation = QPDFObjectHandle::newDictionary();
            annotation.replaceKey("/Type", QPDFObjectHandle::newName("/Annot"));
            annotation.replaceKey("/Subtype", QPDFObjectHandle::newName("/Square"));
            annotation.replaceKey("/Rect", box(spec.annotation));
            annotation.replaceKey("/F", QPDFObjectHandle::newInteger(4)); // printed
            annotation.replaceKey("/AP", appearances);
            QPDFObjectHandle annotations = QPDFObjectHandle::newArray();
            annotations.appendItem(pdf.makeIndirectObject(annotation));
            page.replaceKey("/Annots", annotations);
        }
        if (spec.padding > 0) {
            std::string padding(static_cast<size_t>(spec.padding), '\0');
            QRandomGenerator random(1); // the same bytes every time
            random.fillRange(reinterpret_cast<quint32 *>(padding.data()), padding.size() / sizeof(quint32));
            page.replaceKey("/QInkPadding", pdf.makeIndirectObject(QPDFObjectHandle::newStream(&pdf, padding)));
        }
        document.addPage(QPDFPageObjectHelper(pdf.makeIndirectObject(page)), false);
    }

    QPDFWriter writer(pdf);
    writer.setOutputMemory();
    writer.setStaticID(true); // the same bytes every time
    if (!password.isEmpty() && encryption == Encryption::Aes256) {
        writer.setR6EncryptionParameters(password.constData(), password.constData(), true, true, true, true, true, true, qpdf_r3p_full, true);
    } else if (!password.isEmpty()) {
        writer.setR4EncryptionParametersInsecure(password.constData(), password.constData(), true, true, true, true, true, true, qpdf_r3p_full, true, true);
    }
    writer.write();
    const std::shared_ptr<Buffer> buffer = writer.getBufferSharedPointer();
    return QByteArray(reinterpret_cast<const char *>(buffer->getBuffer()), static_cast<qsizetype>(buffer->getSize()));
}

bool write(const QString &fileName, const QByteArray &data)
{
    QFile file(fileName);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

}
