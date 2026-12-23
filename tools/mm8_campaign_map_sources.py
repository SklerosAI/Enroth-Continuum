"""Read fixed item placements from MM8 map deltas."""

import struct


class MapCursor:
    def __init__(self, data):
        self.data = memoryview(data)
        self.offset = 0

    def take(self, size):
        end = self.offset + size
        if size < 0 or end > len(self.data):
            raise ValueError("Invalid MM8 map section size")
        section = self.data[self.offset:end]
        self.offset = end
        return section

    def count(self):
        return struct.unpack("<I", self.take(4))[0]

    def records(self, stride):
        return self.take(self.count() * stride)


def delta_inventory_offset(base, indoor):
    cursor = MapCursor(base)
    # The strides and field offsets follow MM8MapDecode.cpp and EntitySnapshots.h.
    if indoor:
        face_data, sector_data, sector_lights = struct.unpack_from("<3i", cursor.take(136), 104)
        cursor.records(6)
        faces = len(cursor.records(96)) // 96
        cursor.take(face_data)
        cursor.take(faces * 10)
        extras = len(cursor.records(36)) // 36
        cursor.take(extras * 10)
        cursor.records(120)
        cursor.take(sector_data)
        cursor.take(sector_lights)
        cursor.take(4)
    else:
        cursor.take(180 + 3 * 128 * 128)
        normals = cursor.count()
        cursor.take(128 * 128 * 2 * 6 + normals * 12)
        models = cursor.records(188)
        faces = 0
        for offset in range(0, len(models), 188):
            vertices, model_faces, nodes = (struct.unpack_from("<I", models, offset + field)[0] for field in (68, 76, 92))
            cursor.take(vertices * 12 + model_faces * (308 + 2 + 10) + nodes * 8)
            faces += model_faces
    decorations = cursor.count()
    return 40 + (875 if indoor else 2 * 88 * 11) + faces * 4 + decorations * 2


def item_placements(archive, filename):
    """Yield native item ID, storage kind, record index and physical slot."""
    indoor = filename.endswith(".blv")
    delta = archive.read(filename[:-4] + (".dlv" if indoor else ".ddm"))
    cursor = MapCursor(delta)
    cursor.take(delta_inventory_offset(archive.read(filename), indoor))
    actors = cursor.records(972)
    objects = cursor.records(112)
    chests = cursor.records(5324)
    for index, offset in enumerate(range(0, len(actors), 972)):
        carried, = struct.unpack_from("<H", actors, offset + 188)
        if carried:
            yield carried, "actor-carried", index, 0
        for slot in range(4):
            item, = struct.unpack_from("<i", actors, offset + 700 + slot * 36)
            if item > 0:
                yield item, "actor-inventory", index, slot
    for index, offset in enumerate(range(0, len(objects), 112)):
        item, = struct.unpack_from("<i", objects, offset + 36)
        if item > 0:
            yield item, "ground", index, 0
    for index, offset in enumerate(range(0, len(chests), 5324)):
        for slot in range(140):
            item, = struct.unpack_from("<i", chests, offset + 4 + slot * 36)
            if item > 0:
                yield item, "chest", index, slot
