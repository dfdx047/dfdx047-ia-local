#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

"""
DFDX047 on-demand Office/PDF export worker.
Reads JSON payload from stdin, writes .pdf / .docx / .xlsx, and exits immediately (0 MiB idle RAM).
"""

import argparse
import csv
import io
import json
import os
import sys
import zipfile
from xml.sax.saxutils import escape


def parse_csv_rows(text: str):
    reader = csv.reader(io.StringIO(text.strip()))
    rows = [row for row in reader if any(cell.strip() for cell in row)]
    if not rows and text.strip():
        rows = [[line] for line in text.splitlines()]
    return rows


def export_docx(content: str, title: str, out_path: str):
    try:
        import docx  # type: ignore

        doc = docx.Document()
        if title:
            doc.add_heading(title, level=1)
        for raw_line in content.splitlines():
            line = raw_line.rstrip()
            if line.startswith("### "):
                doc.add_heading(line[4:].strip(), level=3)
            elif line.startswith("## "):
                doc.add_heading(line[3:].strip(), level=2)
            elif line.startswith("# "):
                doc.add_heading(line[2:].strip(), level=1)
            elif line.startswith("- ") or line.startswith("* "):
                doc.add_paragraph(line[2:].strip(), style="List Bullet")
            elif line:
                doc.add_paragraph(line)
        doc.save(out_path)
        return True, "Exportado via python-docx"
    except ImportError:
        pass

    # Pure stdlib OOXML .docx fallback (valid Word / LibreOffice Writer document)
    paragraphs = []
    if title:
        paragraphs.append(
            f'<w:p><w:pPr><w:pStyle w:val="Heading1"/></w:pPr>'
            f'<w:r><w:rPr><w:b/><w:sz w:val="32"/></w:rPr>'
            f'<w:t xml:space="preserve">{escape(title)}</w:t></w:r></w:p>'
        )

    for raw_line in content.splitlines():
        line = raw_line.rstrip()
        if line.startswith("### "):
            txt = escape(line[4:].strip())
            paragraphs.append(
                f'<w:p><w:r><w:rPr><w:b/><w:sz w:val="24"/></w:rPr>'
                f'<w:t xml:space="preserve">{txt}</w:t></w:r></w:p>'
            )
        elif line.startswith("## "):
            txt = escape(line[3:].strip())
            paragraphs.append(
                f'<w:p><w:r><w:rPr><w:b/><w:sz w:val="28"/></w:rPr>'
                f'<w:t xml:space="preserve">{txt}</w:t></w:r></w:p>'
            )
        elif line.startswith("# "):
            txt = escape(line[2:].strip())
            paragraphs.append(
                f'<w:p><w:r><w:rPr><w:b/><w:sz w:val="32"/></w:rPr>'
                f'<w:t xml:space="preserve">{txt}</w:t></w:r></w:p>'
            )
        elif line.startswith("- ") or line.startswith("* "):
            txt = escape("• " + line[2:].strip())
            paragraphs.append(
                f'<w:p><w:r><w:t xml:space="preserve">{txt}</w:t></w:r></w:p>'
            )
        else:
            txt = escape(line)
            paragraphs.append(
                f'<w:p><w:r><w:t xml:space="preserve">{txt}</w:t></w:r></w:p>'
            )

    doc_xml = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main">'
        '<w:body>'
        + "".join(paragraphs)
        + '<w:sectPr><w:pgSz w:w="11906" w:h="16838"/>'
        '<w:pgMar w:top="1440" w:right="1440" w:bottom="1440" w:left="1440"/></w:sectPr>'
        '</w:body></w:document>'
    )
    content_types = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
        '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        '<Default Extension="xml" ContentType="application/xml"/>'
        '<Override PartName="/word/document.xml" '
        'ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/>'
        '</Types>'
    )
    rels = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" '
        'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" '
        'Target="word/document.xml"/>'
        '</Relationships>'
    )

    with zipfile.ZipFile(out_path, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("[Content_Types].xml", content_types)
        zf.writestr("_rels/.rels", rels)
        zf.writestr("word/document.xml", doc_xml)
    return True, "Exportado via gerador OOXML nativo"


def col_letter(idx: int) -> str:
    res = ""
    n = idx + 1
    while n > 0:
        n, rem = divmod(n - 1, 26)
        res = chr(65 + rem) + res
    return res


def export_xlsx(content: str, title: str, out_path: str):
    rows = parse_csv_rows(content)
    try:
        import openpyxl  # type: ignore

        wb = openpyxl.Workbook()
        ws = wb.active
        ws.title = (title or "Dados")[:31]
        for row in rows:
            ws.append(row)
        wb.save(out_path)
        return True, "Exportado via openpyxl"
    except ImportError:
        pass

    # Pure stdlib OOXML .xlsx fallback (valid Excel / LibreOffice Calc workbook)
    sheet_rows_xml = []
    for r_idx, row in enumerate(rows, start=1):
        cells = []
        for c_idx, val in enumerate(row):
            ref = f"{col_letter(c_idx)}{r_idx}"
            val_str = str(val).strip()
            is_num = False
            try:
                float(val_str)
                if val_str and not val_str.startswith("0") or val_str == "0":
                    is_num = True
            except ValueError:
                is_num = False
            if is_num:
                cells.append(f'<c r="{ref}"><v>{escape(val_str)}</v></c>')
            else:
                cells.append(f'<c r="{ref}" t="inlineStr"><is><t>{escape(str(val))}</t></is></c>')
        sheet_rows_xml.append(f'<row r="{r_idx}">{"".join(cells)}</row>')

    sheet_xml = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
        '<sheetData>' + "".join(sheet_rows_xml) + '</sheetData></worksheet>'
    )
    sheet_name = escape((title or "Dados")[:31].replace("/", "_").replace("\\", "_"))
    workbook_xml = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" '
        'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">'
        f'<sheets><sheet name="{sheet_name}" sheetId="1" r:id="rId1"/></sheets>'
        '</workbook>'
    )
    wb_rels = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" '
        'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" '
        'Target="worksheets/sheet1.xml"/>'
        '</Relationships>'
    )
    root_rels = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" '
        'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" '
        'Target="xl/workbook.xml"/>'
        '</Relationships>'
    )
    content_types = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
        '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        '<Default Extension="xml" ContentType="application/xml"/>'
        '<Override PartName="/xl/workbook.xml" '
        'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>'
        '<Override PartName="/xl/worksheets/sheet1.xml" '
        'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>'
        '</Types>'
    )

    with zipfile.ZipFile(out_path, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("[Content_Types].xml", content_types)
        zf.writestr("_rels/.rels", root_rels)
        zf.writestr("xl/workbook.xml", workbook_xml)
        zf.writestr("xl/_rels/workbook.xml.rels", wb_rels)
        zf.writestr("xl/worksheets/sheet1.xml", sheet_xml)
    return True, "Exportado via gerador OOXML nativo"


def export_pdf(content: str, title: str, kind: str, out_path: str):
    try:
        import weasyprint  # type: ignore

        html = content if kind == "html" else (
            f"<html><head><meta charset='utf-8'><style>"
            f"body{{font-family:sans-serif;line-height:1.55;margin:32px;color:#111;}}"
            f"pre{{background:#f4f4f6;padding:12px;border-radius:6px;white-space:pre-wrap;}}"
            f"</style></head><body><h1>{escape(title)}</h1><pre>{escape(content)}</pre></body></html>"
        )
        weasyprint.HTML(string=html).write_pdf(out_path)
        return True, "Exportado via weasyprint"
    except ImportError:
        pass

    try:
        from reportlab.lib.pagesizes import A4  # type: ignore
        from reportlab.pdfgen import canvas  # type: ignore

        c = canvas.Canvas(out_path, pagesize=A4)
        width, height = A4
        y = height - 48
        if title:
            c.setFont("Helvetica-Bold", 15)
            c.drawString(48, y, title[:100])
            y -= 26
        c.setFont("Helvetica", 10)
        for line in content.splitlines():
            if y < 48:
                c.showPage()
                c.setFont("Helvetica", 10)
                y = height - 48
            c.drawString(48, y, line[:110])
            y -= 14
        c.save()
        return True, "Exportado via reportlab"
    except ImportError:
        return False, "MISSING_PDF_LIB: weasyprint ou reportlab nao instalado"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--format", required=True, choices=["pdf", "docx", "xlsx"])
    parser.add_argument("--output", required=True)
    args = parser.parse_args()

    raw = sys.stdin.read()
    try:
        payload = json.loads(raw) if raw.strip() else {}
    except json.JSONDecodeError as exc:
        print(json.dumps({"ok": False, "message": f"JSON invalido: {exc}"}))
        return 1

    content = payload.get("content", "")
    title = payload.get("title", "")
    kind = payload.get("kind", "markdown")

    os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)

    if args.format == "docx":
        ok, msg = export_docx(content, title, args.output)
    elif args.format == "xlsx":
        ok, msg = export_xlsx(content, title, args.output)
    else:
        ok, msg = export_pdf(content, title, kind, args.output)

    print(json.dumps({"ok": ok, "message": msg, "path": args.output}))
    return 0 if ok else (3 if "MISSING_PDF_LIB" in msg else 2)


if __name__ == "__main__":
    sys.exit(main())
