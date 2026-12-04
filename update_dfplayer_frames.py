from __future__ import annotations

import argparse
import re
from pathlib import Path

from docx import Document
from docx.enum.table import WD_ALIGN_VERTICAL, WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Cm, Pt, RGBColor
from docx.table import Table


NAVY = "173B4D"
TEAL = "176B73"
TEAL_LIGHT = "EAF4F4"
GRAY_MID = "D9E0E5"
WHITE = "FFFFFF"
TEXT = "263238"


def make_frame(cmd: int, param: int = 0x0000, feedback: int = 0) -> str:
    payload = [
        0xFF,
        0x06,
        cmd,
        feedback,
        (param >> 8) & 0xFF,
        param & 0xFF,
    ]
    checksum = (0x10000 - sum(payload)) & 0xFFFF
    frame = [0x7E, *payload, checksum >> 8, checksum & 0xFF, 0xEF]
    frame_text = " ".join(f"{byte:02X}" for byte in frame)
    verify_frame(frame_text)
    return frame_text


def verify_frame(frame_text: str) -> None:
    data = bytes.fromhex(frame_text)
    assert len(data) == 10, frame_text
    assert data[0] == 0x7E and data[9] == 0xEF, frame_text
    assert data[1] == 0xFF and data[2] == 0x06, frame_text
    checksum = (0x10000 - sum(data[1:7])) & 0xFFFF
    assert data[7] == (checksum >> 8), frame_text
    assert data[8] == (checksum & 0xFF), frame_text
    assert (sum(data[1:7]) + checksum) & 0xFFFF == 0, frame_text


def command_from_text(text: str) -> int | None:
    match = re.search(r"0x([0-9A-Fa-f]{2})", text)
    return int(match.group(1), 16) if match else None


def replace_text_preserving_run(cell, text: str) -> None:
    paragraphs = cell.paragraphs
    paragraph = paragraphs[0]
    runs = paragraph.runs
    if not runs:
        run = paragraph.add_run(text)
        run.font.name = "微软雅黑"
        run._element.get_or_add_rPr().rFonts.set(qn("w:eastAsia"), "微软雅黑")
        run.font.size = Pt(8)
    else:
        runs[0].text = text
        for run in runs[1:]:
            run.text = ""
    for extra in paragraphs[1:]:
        cell._tc.remove(extra._p)


def add_frame_paragraph(cell, frame: str, *, replacement_note: str | None = None) -> None:
    paragraph = cell.add_paragraph()
    paragraph.paragraph_format.space_before = Pt(2)
    paragraph.paragraph_format.space_after = Pt(0)
    paragraph.paragraph_format.line_spacing = 1.0
    paragraph.paragraph_format.keep_together = True

    if replacement_note is not None:
        run = paragraph.add_run(replacement_note)
        run.font.name = "微软雅黑"
        run._element.get_or_add_rPr().rFonts.set(qn("w:eastAsia"), "微软雅黑")
        run.font.size = Pt(7.2)
        run.font.color.rgb = RGBColor.from_string(TEAL)
        return

    frame_run = paragraph.add_run(frame)
    frame_run.font.name = "Consolas"
    frame_run.font.size = Pt(7.4)
    frame_run.font.color.rgb = RGBColor.from_string(NAVY)


def set_repeat_header(row) -> None:
    tr_pr = row._tr.get_or_add_trPr()
    if tr_pr.find(qn("w:tblHeader")) is None:
        header = OxmlElement("w:tblHeader")
        header.set(qn("w:val"), "true")
        tr_pr.append(header)


def prevent_row_split(row) -> None:
    tr_pr = row._tr.get_or_add_trPr()
    if tr_pr.find(qn("w:cantSplit")) is None:
        tr_pr.append(OxmlElement("w:cantSplit"))


def set_cell_shading(cell, fill: str) -> None:
    tc_pr = cell._tc.get_or_add_tcPr()
    for old in tc_pr.findall(qn("w:shd")):
        tc_pr.remove(old)
    shading = OxmlElement("w:shd")
    shading.set(qn("w:fill"), fill)
    tc_pr.append(shading)


def set_cell_margins(cell, top=70, start=85, bottom=70, end=85) -> None:
    tc_pr = cell._tc.get_or_add_tcPr()
    margins = tc_pr.first_child_found_in("w:tcMar")
    if margins is None:
        margins = OxmlElement("w:tcMar")
        tc_pr.append(margins)
    for side, value in (
        ("top", top),
        ("start", start),
        ("bottom", bottom),
        ("end", end),
    ):
        node = margins.find(qn(f"w:{side}"))
        if node is None:
            node = OxmlElement(f"w:{side}")
            margins.append(node)
        node.set(qn("w:w"), str(value))
        node.set(qn("w:type"), "dxa")


def set_table_borders(table, color: str = GRAY_MID, size: str = "4") -> None:
    tbl_pr = table._tbl.tblPr
    borders = tbl_pr.first_child_found_in("w:tblBorders")
    if borders is None:
        borders = OxmlElement("w:tblBorders")
        tbl_pr.append(borders)
    for edge in ("top", "left", "bottom", "right", "insideH", "insideV"):
        element = borders.find(qn(f"w:{edge}"))
        if element is None:
            element = OxmlElement(f"w:{edge}")
            borders.append(element)
        element.set(qn("w:val"), "single")
        element.set(qn("w:sz"), size)
        element.set(qn("w:space"), "0")
        element.set(qn("w:color"), color)


def set_run_font(run, name: str, size: float, *, bold: bool = False, color: str = TEXT) -> None:
    run.font.name = name
    run._element.get_or_add_rPr().rFonts.set(qn("w:eastAsia"), "微软雅黑")
    run.font.size = Pt(size)
    run.font.bold = bold
    run.font.color.rgb = RGBColor.from_string(color)


def format_table_cell(cell, text: str, *, code: bool = False, header: bool = False) -> None:
    cell.vertical_alignment = WD_ALIGN_VERTICAL.TOP if not header else WD_ALIGN_VERTICAL.CENTER
    set_cell_margins(cell)
    paragraph = cell.paragraphs[0]
    paragraph.paragraph_format.space_after = Pt(0)
    paragraph.paragraph_format.line_spacing = 1.05
    run = paragraph.add_run(text)
    if header:
        set_run_font(run, "微软雅黑", 8.3, bold=True, color=WHITE)
    elif code:
        set_run_font(run, "Consolas", 7.4, color=NAVY)
    else:
        set_run_font(run, "微软雅黑", 8.0, color=TEXT)


def make_playback_table(doc: Document) -> Table:
    table = doc.add_table(rows=1, cols=4)
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    table.autofit = False
    table.style = doc.tables[14].style
    set_table_borders(table)
    widths = [2.2, 2.5, 3.3, 8.4]
    headers = ["序号", "文件前缀", "16 位参数", "完整帧（Feedback=00）"]

    header_row = table.rows[0]
    set_repeat_header(header_row)
    prevent_row_split(header_row)
    for index, (text, width) in enumerate(zip(headers, widths)):
        cell = header_row.cells[index]
        cell.width = Cm(width)
        set_cell_shading(cell, NAVY)
        format_table_cell(cell, text, header=True)

    for track in range(1, 17):
        param = 0x0100 | track
        frame = make_frame(0x0F, param, 0)
        values = [f"第 {track} 首", f"{track:03d}", f"0x{param:04X}", frame]
        row = table.add_row()
        prevent_row_split(row)
        for column, (value, width) in enumerate(zip(values, widths)):
            cell = row.cells[column]
            cell.width = Cm(width)
            if track % 2 == 0:
                set_cell_shading(cell, "F8FAFB")
            format_table_cell(
                cell,
                value,
                code=column in {1, 2, 3},
                header=False,
            )
    return table


def find_table_by_header(doc: Document, expected: list[str]) -> Table:
    for table in doc.tables:
        if not table.rows:
            continue
        header = [cell.text.strip() for cell in table.rows[0].cells]
        if header == expected:
            return table
    raise ValueError(f"Table with header not found: {expected}")


def set_update_fields(doc: Document) -> None:
    settings = doc.settings.element
    update_fields = settings.find(qn("w:updateFields"))
    if update_fields is None:
        update_fields = OxmlElement("w:updateFields")
        settings.append(update_fields)
    update_fields.set(qn("w:val"), "true")


def update_document(input_path: Path, output_path: Path) -> None:
    doc = Document(input_path)

    paragraph_texts = [paragraph.text for paragraph in doc.paragraphs]
    if any(text.startswith("8.5 ") for text in paragraph_texts):
        raise ValueError("8.5 already exists; refusing to add duplicate sections")

    intro = next(
        paragraph
        for paragraph in doc.paragraphs
        if paragraph.text.startswith("下面按“播放控制、扩展控制、查询与通知”")
    )
    replace_paragraph_text(intro, (
        "本章按 Feedback=0x00 给出全部可发送命令的完整帧。"
        "驱动默认使用 0x01，并会自动重算校验；手工修改 Feedback 时也不能沿用旧校验。"
        "0x40、0x41 是模块返回码，不是发送命令。"
    ))
    intro.paragraph_format.keep_together = True

    control = find_table_by_header(
        doc, ["CMD", "功能", "参数（16 位）", "解释"]
    )
    replace_text_preserving_run(control.rows[0].cells[2], "参数（示例值）")
    replace_text_preserving_run(control.rows[0].cells[3], "解释 / 完整帧（FB=00）")
    control_params = {
        0x01: 0x0000,
        0x02: 0x0000,
        0x03: 0x0001,
        0x04: 0x0000,
        0x05: 0x0000,
        0x06: 0x0014,
        0x07: 0x0000,
        0x08: 0x0001,
        0x09: 0x0002,
        0x0A: 0x0000,
        0x0B: 0x0000,
        0x0C: 0x0000,
        0x0D: 0x0000,
        0x0E: 0x0000,
        0x0F: 0x0101,
        0x10: 0x011F,
        0x11: 0x0001,
        0x12: 0x0001,
        0x13: 0x0001,
        0x14: 0x1001,
        0x15: 0x0000,
        0x16: 0x0000,
    }
    set_repeat_header(control.rows[0])
    for row in control.rows[1:]:
        cmd = command_from_text(row.cells[0].text)
        if cmd is None:
            continue
        if cmd == 0x0B:
            add_frame_paragraph(row.cells[3], "", replacement_note="FB=00  —（保留命令，不发送）")
        else:
            add_frame_paragraph(row.cells[3], make_frame(cmd, control_params[cmd], 0))
        prevent_row_split(row)

    extended = find_table_by_header(
        doc, ["CMD", "功能", "参数", "解释与风险"]
    )
    replace_text_preserving_run(extended.rows[0].cells[2], "参数（示例值）")
    replace_text_preserving_run(extended.rows[0].cells[3], "解释、风险 / 完整帧（FB=00）")
    extended_params = {
        0x17: 0x0001,
        0x19: 0x0000,
        0x1A: 0x0000,
    }
    set_repeat_header(extended.rows[0])
    for row in extended.rows[1:]:
        cmd = command_from_text(row.cells[0].text)
        if cmd is None:
            continue
        add_frame_paragraph(row.cells[3], make_frame(cmd, extended_params[cmd], 0))
        prevent_row_split(row)

    query = find_table_by_header(
        doc, ["CMD", "查询项目", "返回参数解释"]
    )
    replace_text_preserving_run(query.rows[0].cells[1], "查询 / 通知")
    replace_text_preserving_run(query.rows[0].cells[2], "返回参数 / 发送帧（FB=00）")
    sendable_queries = set(range(0x42, 0x4A)) | {0x4B, 0x4C, 0x4D}
    set_repeat_header(query.rows[0])
    for row in query.rows[1:]:
        cmd = command_from_text(row.cells[0].text)
        if cmd is None:
            continue
        if cmd in sendable_queries:
            add_frame_paragraph(row.cells[2], make_frame(cmd, 0x0000, 0))
        elif cmd in {0x40, 0x41}:
            add_frame_paragraph(
                row.cells[2],
                "",
                replacement_note="模块返回码，不生成发送帧。",
            )
        elif cmd == 0x4A:
            add_frame_paragraph(row.cells[2], "", replacement_note="保留命令，不发送。")
        else:
            add_frame_paragraph(
                row.cells[2],
                "",
                replacement_note="模块上报状态，不生成发送帧。",
            )
        prevent_row_split(row)

    chapter_nine = next(
        paragraph
        for paragraph in doc.paragraphs
        if paragraph.style.name == "Heading 1" and paragraph.text.startswith("第九章")
    )
    blank_before_chapter = chapter_nine._p.getprevious()
    target = blank_before_chapter if blank_before_chapter is not None else chapter_nine._p

    heading = doc.add_heading("8.5 播放音频 1 至 16 的完整帧", level=2)
    intro_play = doc.add_paragraph(
        "以下命令均播放 01 文件夹中的对应音频，文件名为 001_mark01.mp3 至 "
        "016_mark16.mp3。第 10 至 16 首的参数低字节分别是 0A 至 10，"
        "不能把十进制数字直接抄进十六进制帧。"
    )
    caption = doc.add_paragraph("表 8-3  播放音频 1 至 16 的完整帧")
    caption.alignment = WD_ALIGN_PARAGRAPH.CENTER
    set_run_font(caption.runs[0], "微软雅黑", 8.5, color="5E6B73")
    playback_table = make_playback_table(doc)
    note = doc.add_paragraph(
        "上述 16 条命令均为 DFPlayer Mini 标准 10 字节帧，统一使用 Feedback=0x00。"
        "校验按 FF、06、CMD、00、DH、DL 六字节求和后取反加 1；"
        "把两个校验字节与这六字节相加，低 16 位应等于 0x0000。"
    )

    for element in (heading, intro_play, caption, playback_table, note):
        target.addprevious(element._p if hasattr(element, "_p") else element._tbl)

    set_update_fields(doc)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    doc.save(output_path)

    print(f"Saved: {output_path}")
    print(f"Control sendable commands with frames: {len(control_params) - 1}")
    print(f"Extended sendable commands with frames: {len(extended_params)}")
    print(f"Sendable query commands with frames: {len(sendable_queries)}")
    print("Playback frames:")
    for track in range(1, 17):
        param = 0x0100 | track
        print(f"  {track:02d}  0x{param:04X}  {make_frame(0x0F, param, 0)}")


def replace_paragraph_text(paragraph, text: str) -> None:
    runs = paragraph.runs
    if not runs:
        paragraph.add_run(text)
        return
    runs[0].text = text
    for run in runs[1:]:
        run.text = ""


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    update_document(args.input, args.output)


if __name__ == "__main__":
    main()
