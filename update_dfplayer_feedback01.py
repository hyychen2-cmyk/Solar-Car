from __future__ import annotations

import argparse
import re
from pathlib import Path

from docx import Document
from docx.oxml.ns import qn


FRAME_RE = re.compile(
    r"(?<![0-9A-Fa-f])7E(?: [0-9A-F]{2}){8} EF(?![0-9A-Fa-f])"
)


def make_frame(cmd: int, param: int = 0x0000, feedback: int = 0x01) -> str:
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
    return " ".join(f"{byte:02X}" for byte in frame)


def rewrite_frame(frame_text: str) -> str:
    data = bytearray.fromhex(frame_text)
    if len(data) != 10 or data[0] != 0x7E or data[9] != 0xEF:
        raise ValueError(f"Invalid frame structure: {frame_text}")
    data[4] = 0x01
    checksum = (0x10000 - sum(data[1:7])) & 0xFFFF
    data[7] = checksum >> 8
    data[8] = checksum & 0xFF
    return " ".join(f"{byte:02X}" for byte in data)


def update_all_text_nodes(doc: Document) -> int:
    frame_count = 0
    replacements = (
        (
            "FF + 06 + 0F + 00 + 01 + 01 = 0x0116",
            "FF + 06 + 0F + 01 + 01 + 01 = 0x0117",
        ),
        ("~0x0116 = 0xFEE9", "~0x0117 = 0xFEE8"),
        ("0xFEE9 + 0x0001 = 0xFEEA", "0xFEE8 + 0x0001 = 0xFEE9"),
        (
            "参与校验：FF 06 0F 00 01 01",
            "参与校验：FF 06 0F 01 01 01",
        ),
        ("校验结果：FE EA", "校验结果：FE E9"),
        (
            "参与校验：FF 06 06 00 00 14",
            "参与校验：FF 06 06 01 00 14",
        ),
        (
            "参与校验的六字节为 FF 06 0F 00 01 01",
            "参与校验的六字节为 FF 06 0F 01 01 01",
        ),
        (" FF 06 0F 00 01 01", " FF 06 0F 01 01 01"),
        ("校验结果：FE E1", "校验结果：FE E0"),
        ("完整帧（feedback=0）", "完整帧（Feedback=01）"),
        ("Feedback=0x00", "Feedback=0x01"),
        ("Feedback=00", "Feedback=01"),
        ("Feedback=1", "Feedback=0x01"),
        ("FB=00", "FB=01"),
        ("FB=01  —（保留命令，不发送）", "—（保留命令，不发送）"),
    )

    for node in doc.element.iter(qn("w:t")):
        text = node.text or ""
        for old, new in replacements:
            text = text.replace(old, new)
        text, count = FRAME_RE.subn(lambda match: rewrite_frame(match.group(0)), text)
        frame_count += count
        node.text = text
    return frame_count


def update_intro_and_notes(doc: Document) -> None:
    for table in doc.tables:
        for row in table.rows:
            for cell in row.cells:
                for paragraph in cell.paragraphs:
                    if paragraph.text.strip() == "FB=01  —（保留命令，不发送）":
                        paragraph.runs[0].text = "—（保留命令，不发送）"
                        for run in paragraph.runs[1:]:
                            run.text = ""

    feedback_note = next(
        paragraph
        for paragraph in doc.paragraphs
        if paragraph.text.startswith("若把 Feedback")
    )
    feedback_note.runs[0].text = "表中的命令统一使用"
    feedback_note.runs[1].text = " Feedback=0x01"
    feedback_note.runs[2].text = "；反馈字节参与校验，因此不能只改第"
    feedback_note.runs[3].text = " 4 "
    feedback_note.runs[4].text = "字节而忘记重算校验。"
    for run in feedback_note.runs[5:]:
        run.text = ""

    intro = next(
        paragraph
        for paragraph in doc.paragraphs
        if paragraph.text.startswith("本章按 Feedback=")
    )
    if len(intro.runs) < 7:
        raise ValueError("The chapter introduction has an unexpected run structure")
    intro.runs[1].text = " Feedback=0x01 "
    intro.runs[2].text = (
        "给出全部可发送命令的完整帧；这些帧均要求模块返回 ACK。"
        "驱动默认也使用"
    )
    intro.runs[3].text = " 0x01"
    intro.runs[4].text = "，手工修改"
    intro.runs[5].text = " Feedback "
    intro.runs[6].text = "时必须同步重算校验。"

    playback_note = next(
        paragraph
        for paragraph in doc.paragraphs
        if paragraph.text.startswith("上述 16 条命令均为 DFPlayer Mini")
    )
    if len(playback_note.runs) < 16:
        raise ValueError("The playback note has an unexpected run structure")
    playback_note.runs[7].text = " Feedback=0x01"
    playback_note.runs[15].text = "01"

    source_note = next(
        paragraph
        for paragraph in doc.paragraphs
        if paragraph.text.startswith("本教程依据《Mini MP3 Playe")
    )
    if len(source_note.runs) < 21:
        raise ValueError("The source note has an unexpected run structure")
    source_note.runs[14].text = (
        "；把原示例的 Feedback 字节由 0x00 改为 0x01 后，对应帧为"
    )
    for index in range(15, 19):
        source_note.runs[index].text = ""
    source_note.runs[19].text = source_note.runs[19].text.strip()
    source_note.runs[20].text = "。原示例的校验 FE EA 不能沿用。"


def collect_texts(doc: Document) -> str:
    texts = [paragraph.text for paragraph in doc.paragraphs]
    for table in doc.tables:
        for row in table.rows:
            texts.extend(cell.text for cell in row.cells)
    return "\n".join(texts)


def validate_document(doc: Document) -> dict[str, int]:
    text = collect_texts(doc)
    frames = FRAME_RE.findall(text)
    checksum_errors: list[str] = []
    feedback_errors: list[str] = []
    for frame_text in frames:
        data = bytes.fromhex(frame_text)
        checksum = (0x10000 - sum(data[1:7])) & 0xFFFF
        if (
            len(data) != 10
            or data[0] != 0x7E
            or data[9] != 0xEF
            or data[7] != checksum >> 8
            or data[8] != checksum & 0xFF
            or (sum(data[1:7]) + checksum) & 0xFFFF
        ):
            checksum_errors.append(frame_text)
        if data[4] != 0x01:
            feedback_errors.append(frame_text)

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
    expected_control = {
        make_frame(command, param) for command, param in control_params.items()
    }
    expected_extended = {
        make_frame(0x17, 0x0001),
        make_frame(0x19),
        make_frame(0x1A),
    }
    expected_query = {
        make_frame(command) for command in [*range(0x42, 0x4A), 0x4B, 0x4C, 0x4D]
    }
    expected_playback = {
        make_frame(0x0F, 0x0100 | track) for track in range(1, 17)
    }
    expected = (
        expected_control | expected_extended | expected_query | expected_playback
    )
    present = set(frames)
    missing = sorted(expected - present)

    playback_rows = 0
    playback_frames: list[str] = []
    for table in doc.tables:
        if not table.rows:
            continue
        header = [cell.text.strip() for cell in table.rows[0].cells]
        if header == [
            "序号",
            "文件前缀",
            "16 位参数",
            "完整帧（Feedback=01）",
        ]:
            playback_rows = len(table.rows) - 1
            playback_frames.extend(
                FRAME_RE.findall(row.cells[3].text) for row in table.rows[1:]
            )

    stale_markers = [
        marker
        for marker in (
            "Feedback=0x00",
            "Feedback=00",
            "FB=00",
            "完整帧（feedback=0）",
            "FF 06 0F 00 01 01",
            "FB=01  —（保留命令，不发送）",
        )
        if marker in text
    ]
    feedback_values = re.findall(
        r"(?i)feedback\s*=\s*(0x[0-9A-F]+|[0-9]+)", text
    )
    if any(
        (int(value, 16) if value.lower().startswith("0x") else int(value, 10))
        == 0
        for value in feedback_values
    ):
        stale_markers.append("incorrect Feedback value")
    summary = {
        "frames": len(frames),
        "unique_frames": len(set(frames)),
        "checksum_errors": len(checksum_errors),
        "feedback_errors": len(feedback_errors),
        "expected_missing": len(missing),
        "playback_rows": playback_rows,
        "stale_markers": len(stale_markers),
    }
    if (
        len(frames) != 67
        or len(set(frames)) != 50
        or checksum_errors
        or feedback_errors
        or missing
        or playback_rows != 16
        or stale_markers
    ):
        raise ValueError(
            f"Validation failed: {summary}; missing={missing}; "
            f"checksum_errors={checksum_errors}; feedback_errors={feedback_errors}; "
            f"stale_markers={stale_markers}"
        )
    return summary


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    doc = Document(args.input)
    updated = update_all_text_nodes(doc)
    update_intro_and_notes(doc)
    summary = validate_document(doc)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    doc.save(args.output)

    saved = Document(args.output)
    saved_summary = validate_document(saved)
    print(f"Updated frame occurrences in memory: {updated}")
    print(f"Saved: {args.output}")
    print(f"Validated saved summary: {saved_summary}")
    if updated != 67 or summary != saved_summary:
        raise ValueError("Saved document does not match the validated in-memory document")


if __name__ == "__main__":
    main()
