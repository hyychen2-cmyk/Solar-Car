from pathlib import Path

from docx import Document
from docx.enum.table import WD_ALIGN_VERTICAL, WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Cm, Pt, RGBColor


DOC_PATH = Path(
    r"C:\Users\cjl\Desktop\STM32Project\语音识别+播报\DFPlayer Mini软件使用教程.docx"
)

NAVY = "173B4D"
TEAL = "176B73"
TEAL_LIGHT = "EAF4F4"
GRAY_MID = "D9E0E5"
WHITE = "FFFFFF"
TEXT = "263238"


def make_frame(cmd: int, param: int = 0, feedback: int = 1) -> str:
    payload = [0xFF, 0x06, cmd, feedback, (param >> 8) & 0xFF, param & 0xFF]
    checksum = (0x10000 - sum(payload)) & 0xFFFF
    frame = [0x7E, *payload, checksum >> 8, checksum & 0xFF, 0xEF]
    return " ".join(f"{b:02X}" for b in frame)


def verify_frame(frame_text: str) -> None:
    data = bytes.fromhex(frame_text)
    assert len(data) == 10, frame_text
    assert data[0] == 0x7E and data[9] == 0xEF, frame_text
    checksum = (0x10000 - sum(data[1:7])) & 0xFFFF
    assert data[7] == (checksum >> 8), frame_text
    assert data[8] == (checksum & 0xFF), frame_text


def set_cell_shading(cell, fill: str) -> None:
    tc_pr = cell._tc.get_or_add_tcPr()
    for old in tc_pr.findall(qn("w:shd")):
        tc_pr.remove(old)
    shd = OxmlElement("w:shd")
    shd.set(qn("w:fill"), fill)
    tc_pr.append(shd)


def set_cell_margins(cell, top=65, start=80, bottom=65, end=80) -> None:
    tc_pr = cell._tc.get_or_add_tcPr()
    tc_mar = tc_pr.first_child_found_in("w:tcMar")
    if tc_mar is None:
        tc_mar = OxmlElement("w:tcMar")
        tc_pr.append(tc_mar)
    for margin, value in (
        ("top", top),
        ("start", start),
        ("bottom", bottom),
        ("end", end),
    ):
        node = tc_mar.find(qn(f"w:{margin}"))
        if node is None:
            node = OxmlElement(f"w:{margin}")
            tc_mar.append(node)
        node.set(qn("w:w"), str(value))
        node.set(qn("w:type"), "dxa")


def set_table_borders(table, color=GRAY_MID, size="4") -> None:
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


def repeat_header(row) -> None:
    tr_pr = row._tr.get_or_add_trPr()
    header = OxmlElement("w:tblHeader")
    header.set(qn("w:val"), "true")
    tr_pr.append(header)


def prevent_row_split(row) -> None:
    tr_pr = row._tr.get_or_add_trPr()
    if tr_pr.find(qn("w:cantSplit")) is None:
        tr_pr.append(OxmlElement("w:cantSplit"))


def add_frame_table(doc: Document, headers, rows, widths, code_columns):
    table = doc.add_table(rows=1, cols=len(headers))
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    table.autofit = False
    set_table_borders(table)

    header_row = table.rows[0]
    repeat_header(header_row)
    prevent_row_split(header_row)
    for i, text in enumerate(headers):
        cell = header_row.cells[i]
        cell.width = Cm(widths[i])
        set_cell_shading(cell, NAVY)
        set_cell_margins(cell)
        cell.vertical_alignment = WD_ALIGN_VERTICAL.CENTER
        p = cell.paragraphs[0]
        p.paragraph_format.space_after = Pt(0)
        run = p.add_run(text)
        run.font.name = "微软雅黑"
        run._element.get_or_add_rPr().rFonts.set(qn("w:eastAsia"), "微软雅黑")
        run.font.size = Pt(8.5)
        run.font.bold = True
        run.font.color.rgb = RGBColor.from_string(WHITE)

    for row_index, values in enumerate(rows):
        row = table.add_row()
        prevent_row_split(row)
        for col_index, value in enumerate(values):
            cell = row.cells[col_index]
            cell.width = Cm(widths[col_index])
            set_cell_margins(cell)
            cell.vertical_alignment = WD_ALIGN_VERTICAL.TOP
            if row_index % 2 == 1:
                set_cell_shading(cell, "F8FAFB")
            p = cell.paragraphs[0]
            p.paragraph_format.space_after = Pt(0)
            p.paragraph_format.line_spacing = 1.12
            run = p.add_run(value)
            if col_index in code_columns:
                run.font.name = "Consolas"
                font_size = 7.4
            else:
                run.font.name = "Aptos"
                run._element.get_or_add_rPr().rFonts.set(qn("w:eastAsia"), "微软雅黑")
                font_size = 8.2
            run.font.size = Pt(font_size)
            run.font.color.rgb = RGBColor.from_string(TEXT)
    return table


def add_note(doc: Document, label: str, text: str):
    table = doc.add_table(rows=1, cols=1)
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    table.autofit = False
    prevent_row_split(table.rows[0])
    set_table_borders(table)
    cell = table.cell(0, 0)
    cell.width = Cm(16.4)
    set_cell_shading(cell, TEAL_LIGHT)
    set_cell_margins(cell, 90, 130, 90, 130)
    p = cell.paragraphs[0]
    p.paragraph_format.space_after = Pt(2)
    run = p.add_run(label)
    run.font.name = "微软雅黑"
    run._element.get_or_add_rPr().rFonts.set(qn("w:eastAsia"), "微软雅黑")
    run.font.size = Pt(9.2)
    run.font.bold = True
    run.font.color.rgb = RGBColor.from_string(TEAL)
    p2 = cell.add_paragraph()
    p2.paragraph_format.space_after = Pt(0)
    run = p2.add_run(text)
    run.font.name = "宋体"
    run._element.get_or_add_rPr().rFonts.set(qn("w:eastAsia"), "宋体")
    run.font.size = Pt(9.3)
    run.font.color.rgb = RGBColor.from_string(TEXT)
    return table


def main() -> None:
    doc = Document(DOC_PATH)
    chapter9 = next(
        p
        for p in doc.paragraphs
        if p.style.name == "Heading 1" and p.text.startswith("第九章")
    )

    control_commands = [
        (0x01, "下一曲", 0x0000),
        (0x02, "上一曲", 0x0000),
        (0x03, "指定曲目播放：第1首", 0x0001),
        (0x04, "音量加", 0x0000),
        (0x05, "音量减", 0x0000),
        (0x06, "指定音量：20级", 0x0014),
        (0x07, "指定EQ：Normal", 0x0000),
        (0x08, "单曲循环第1首", 0x0001),
        (0x09, "选择TF/microSD卡", 0x0002),
        (0x0A, "进入睡眠", 0x0000),
        (0x0C, "模块复位", 0x0000),
        (0x0D, "播放", 0x0000),
        (0x0E, "暂停", 0x0000),
        (0x0F, "01文件夹第1首", 0x0101),
        (0x10, "扩音开，增益31", 0x011F),
        (0x11, "全部循环开启", 0x0001),
        (0x12, "MP3文件夹第1首", 0x0001),
        (0x13, "插播广告第1首", 0x0001),
        (0x14, "扩展编号：01文件夹第1首", 0x1001),
        (0x15, "停止插播，返回背景音频", 0x0000),
        (0x16, "停止全部播放", 0x0000),
        (0x17, "01文件夹循环播放", 0x0001),
        (0x19, "当前曲目循环开启", 0x0000),
        (0x1A, "DAC输出开启", 0x0000),
    ]
    control_rows = []
    for cmd, meaning, param in control_commands:
        frame = make_frame(cmd, param, 1)
        verify_frame(frame)
        control_rows.append([f"0x{cmd:02X}", meaning, f"0x{param:04X}", frame])
    control_rows.insert(10, ["0x0B", "保留，不要发送", "—", "—"])

    query_commands = [
        (0x3F, "初始化参数/在线设备查询"),
        (0x42, "查询当前状态"),
        (0x43, "查询当前音量"),
        (0x44, "查询当前EQ"),
        (0x45, "查询当前播放模式（资料标注保留）"),
        (0x46, "查询软件版本（资料标注保留）"),
        (0x47, "查询U盘总文件数"),
        (0x48, "查询TF卡总文件数"),
        (0x49, "查询FLASH总文件数"),
        (0x4B, "查询U盘当前曲目"),
        (0x4C, "查询TF卡当前曲目"),
        (0x4D, "查询FLASH当前曲目"),
    ]
    query_rows = []
    for cmd, meaning in query_commands:
        frame = make_frame(cmd, 0x0000, 1)
        verify_frame(frame)
        query_rows.append([f"0x{cmd:02X}", meaning, frame])

    play_rows = []
    for track in range(1, 17):
        param = 0x0100 | track
        frame = make_frame(0x0F, param, 1)
        verify_frame(frame)
        play_rows.append(
            [str(track), f"{track:03d}", f"0x{param:04X}", frame]
        )

    h1 = doc.add_heading("8.5 控制与扩展命令完整帧", level=2)
    p1 = doc.add_paragraph(
        "下表统一使用 Feedback=01，因此发送后可以接收 ACK 或错误帧。"
        "每一条完整帧均由 VER、Len、CMD、Feedback、DH、DL 六字节重新计算校验；"
        "参数改变时必须重新计算校验。"
    )
    table1 = add_frame_table(
        doc,
        ["CMD", "功能", "16位参数", "完整帧（Feedback=01）"],
        control_rows,
        [1.3, 4.2, 2.4, 8.5],
        {0, 2, 3},
    )

    h2 = doc.add_heading("8.6 查询命令完整帧", level=2)
    p2 = doc.add_paragraph(
        "下面用参数 0x0000 和 Feedback=01 给出查询帧。"
        "收到 0x41 表示命令已接收；查询结果由 0x42 等返回帧给出。"
        "资料标明部分旧版本不支持 0x45、0x46 查询。"
    )
    table2 = add_frame_table(
        doc,
        ["CMD", "查询项目", "完整帧（Feedback=01）"],
        query_rows,
        [1.5, 5.4, 9.5],
        {0, 2},
    )

    h3 = doc.add_heading("8.7 播放音频1至16的完整帧", level=2)
    p3 = doc.add_paragraph(
        "以下命令均播放 01 文件夹中的对应曲目。文件前缀分别是 001～016，"
        "但命令低字节必须写十进制编号对应的十六进制值：例如第 10 首是 0x0A，"
        "第 16 首是 0x10。"
    )
    table3 = add_frame_table(
        doc,
        ["序号", "文件前缀", "16位参数", "完整帧（Feedback=01）"],
        play_rows,
        [1.2, 2.0, 2.5, 10.7],
        {1, 2, 3},
    )

    note = add_note(
        doc,
        "校验已经统一核验",
        "本章三张表共列出控制命令 24 条、查询命令 12 条、播放命令 16 条。"
        "每帧均为 10 字节，并已按“六字节和取反加 1”检查：把 CH、CL 与前六字节相加，"
        "结果应为 0x10000。若只把 Feedback 改为 00，校验也一定会变化，不能只改第 5 个字节。",
    )

    for element in (h1, p1, table1, h2, p2, table2, h3, p3, table3, note):
        chapter9._p.addprevious(element._p if hasattr(element, "_p") else element._tbl)

    doc.save(DOC_PATH)

    print("CONTROL_FRAMES")
    for row in control_rows:
        print("\t".join(row))
    print("QUERY_FRAMES")
    for row in query_rows:
        print("\t".join(row))
    print("PLAY_FRAMES")
    for row in play_rows:
        print("\t".join(row))


if __name__ == "__main__":
    main()
