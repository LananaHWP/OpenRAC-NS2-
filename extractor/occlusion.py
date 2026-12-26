"""Baked PVS export of RAC1 and Deadlocked; layouts documented in docs/engine/formats/OCCLUSION.md.

Only local disc data is written. Unknown/stale object mappings remain always visible.
"""
import json
import struct
from pathlib import Path

from formats import span, unpack
import games

# Beside the levels when each one has its visibility (or has none to have): the launcher adds it to
# an export made before it was written (launcher/actions.json, port-levels-visibility). The number
# goes up when what export_pvs writes changes, so older exports get it again.
STAMP = "visibility-1.json"


def write_stamp(levels: Path) -> None:
    (levels / STAMP).write_text(json.dumps({"format": 1}) + "\n", encoding="utf-8", newline="\n")


def word(bit):
    """A mask bit as the game keeps it: the mask's byte, then the bit in it; 0x7f80 always shows."""
    return (bit >> 3) << 8 | 1 << (bit & 7) if 0 <= bit < 1023 else 0x7f80


def mapping_sections(data: bytes, offset: int) -> list[list[tuple[int, int]]]:
    """The (bit, key) records of the terrain, the ties and the mobys."""
    counts = unpack("<3I", data, offset)
    records = list(struct.iter_unpack("<ii", span(data, offset + 16, sum(counts) * 8)))
    sections, start = [], 0
    for count in counts:
        sections.append(records[start:start + count])
        start += count
    return sections


# Deadlocked's art instances file: where its header names the mappings.
ART_MAPPINGS = 0x1c


def export_tie_words(level, directory: Path):
    """Deadlocked: the ties' words alone. The port reads the terrain's and the mobys' words and the
    camera's mask from the running game, which keeps no list of ties it could read."""
    if not level.art or len(level.art) < ART_MAPPINGS + 4:
        return
    offset, = unpack("<I", level.art, ART_MAPPINGS)
    if not offset:
        return
    records = mapping_sections(level.art, offset)[1]
    ties = {}
    for bit, ident in records:
        ties.setdefault(str(ident), word(bit))
    fmt = games.of(level)
    start, = unpack("<I", level.art, fmt.ties)
    count, = unpack("<I", level.art, start) if start else (0,)
    keys = [unpack("<i", level.art, start + 16 + i * fmt.tie_record + 12)[0] for i in range(count)]
    # By place while every key agrees, as the game's loader does, else by key.
    if [key & 0xffff for key in keys] == [ident & 0xffff for _, ident in records]:
        words = [word(bit) for bit, _ in records]
    else:
        words = [ties.get(str(key), 0x7f80) for key in keys]
    document = {"format": 1, "game": fmt.game, "version": level.version, "level": level.id,
                "ties": ties, "tie_words": words}
    (directory / "pvs.json").write_text(json.dumps(document, separators=(',', ':')) + '\n', encoding="utf-8", newline="\n")


def export_pvs(level, directory: Path):
    if games.of(level).game == "rac4":
        export_tie_words(level, directory)
        return
    if games.of(level).game != "rac1" or len(level.gameplay) < 0x90:
        return
    grid_offset, = unpack("<I", level.index, 0x0c)
    mapping_offset, = unpack("<I", level.gameplay, 0x8c)
    if not grid_offset or not mapping_offset:
        return
    grid = level.block(grid_offset)
    sections = mapping_sections(level.gameplay, mapping_offset)
    counts = [len(section) for section in sections]
    terrain_offset, = unpack("<I", level.index, 8)
    terrain = level.block(terrain_offset)
    table, count = unpack("<2I", terrain)
    terrain_words = [0x7f80] * count
    if count == counts[0] and all(terrain[table + i * 0x40 + 0x3d] == ident
                                  for i, (_, ident) in enumerate(sections[0])):
        terrain_words = [word(bit) for bit, _ in sections[0]]
    # Runtime ties match the instance's key, not its class or output-list index.
    ties = {}
    for bit, ident in sections[1]:
        ties.setdefault(str(ident), word(bit))
    tie_words = []
    tie_offset, = unpack("<I", level.gameplay, 0x34)
    if tie_offset:
        tie_count, = unpack("<I", level.gameplay, tie_offset)
        keys = [unpack("<i", level.gameplay, tie_offset + 16 + i * 0xe0 + 12)[0]
                for i in range(tie_count)]
        if tie_count == counts[1] and all(key == record[1] for key, record in zip(keys, sections[1])):
            tie_words = [word(bit) for bit, _ in sections[1]]
        else:
            tie_words = [ties.get(str(key), 0x7f80) for key in keys]
    mobys = {}
    for bit, ident in sections[2]:
        mobys.setdefault(str(ident), word(bit))
    document = {"format": 1, "game": "rac1", "version": level.version, "level": level.id,
                "grid": "pvs.bin", "terrain": terrain_words, "ties": ties,
                "tie_words": tie_words, "mobys": mobys}
    (directory / "pvs.bin").write_bytes(grid)
    (directory / "pvs.json").write_text(json.dumps(document, separators=(',', ':')) + '\n', encoding="utf-8", newline="\n")


if __name__ == '__main__':
    import argparse
    from disc import Disc
    from level import load_level
    parser = argparse.ArgumentParser(description="Add PVS metadata to existing RAC1 port exports")
    parser.add_argument('image', type=Path)
    parser.add_argument('levels', type=Path)
    args = parser.parse_args()
    import progress_line
    with Disc(args.image) as disc:
        found = [info for info in disc.survey()['levels']
                 if (args.levels / f"level_{info['id']:02}" / 'manifest.json').is_file()]
        for info in progress_line.counted("visibility", found, lambda info: info['id']):
            directory = args.levels / f"level_{info['id']:02}"
            manifest = directory / 'manifest.json'
            identity = json.loads(manifest.read_text(encoding="utf-8"))
            if (identity.get('game'), identity.get('version'), identity.get('level')) != (
                    'rac1', disc.version.key, info['id']):
                raise ValueError(f"export/disc identity mismatch: {directory}")
            export_pvs(load_level(disc, info), directory)
            print(f"PVS: {directory}", flush=True)
    write_stamp(args.levels)
