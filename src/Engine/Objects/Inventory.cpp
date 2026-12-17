#include "Inventory.h"

#include <cassert>
#include <utility>

#include "Utility/Exception.h"

#include "Engine/Tables/ItemTable.h"

static bool matchesGeometry(const Item &item, const InventoryItemGeometry &geometry) {
    return item.itemId >= ITEM_FIRST_VALID && geometry.itemId == item.itemId && geometry.size.w > 0 && geometry.size.h > 0;
}

static Item vacatedRecord(const Item &item) {
    Item empty;
    if (item.mm8RawRecord) {
        if (item.maxCharges < 0 || item.maxCharges > 255)
            throw Exception("MM8 inventory maximum charges {} cannot be retained in a vacated native slot", item.maxCharges);
        MM8ItemRecord raw = *item.mm8RawRecord;
        raw.setRawByte(MM8ItemByte::MAX_CHARGES, item.maxCharges);
        raw.reset();
        empty.mm8RawRecord = raw;
        empty.maxCharges = item.maxCharges;
    }
    return empty;
}

Inventory::Inventory(Sizei gridSize, int capacity, int allocationCapacity)
    : _gridSize(gridSize), _capacity(capacity), _allocationCapacity(allocationCapacity < 0 ? capacity : allocationCapacity) {
    assert(gridSize.w > 0 && gridSize.h > 0);
    assert(gridSize.w * gridSize.h <= MAX_ITEMS);
    assert(capacity > 0);
    assert(capacity <= MAX_ITEMS);
    assert(_allocationCapacity > 0 && _allocationCapacity <= _capacity);
}

Item Inventory::vacantItem(int index) const {
    if (index < 0 || index >= _capacity || _records[index].item.itemId != ITEM_NULL)
        throw Exception("Inventory seed access needs a vacant physical owner");
    return _records[index].item;
}

InventoryEntry Inventory::entry(Pointi position) {
    if (!gridRect().contains(position))
        return {};

    int xy = position.y * _gridSize.w + position.x;
    int index = _grid[xy];
    if (index == 0)
        return {};

    if (index < 0) {
        xy = -index - 1;
        assert(xy >= 0 && xy < position.y * _gridSize.w + position.x);
        index = _grid[xy];
        assert(index > 0);
    }

    index--;
    assert(_records[index].item.itemId != ITEM_NULL);
    assert(_records[index].zone == INVENTORY_ZONE_GRID);
    return InventoryEntry(this, index);
}

InventoryEntry Inventory::entry(ItemSlot slot) {
    int index = _equipment[slot];
    if (index == 0)
        return {};

    index--;
    assert(_records[index].item.itemId != ITEM_NULL);
    assert(_records[index].zone == INVENTORY_ZONE_EQUIPMENT);
    return InventoryEntry(this, index);
}

InventoryEntry Inventory::entry(int index) {
    if (index < 0 || index >= _capacity || _records[index].item.itemId == ITEM_NULL)
        return {};
    return InventoryEntry(this, index);
}

bool Inventory::canPlace(Pointi position, Sizei size) const {
    assert(size.h > 0 && size.w > 0);

    // Compare extents before constructing a rectangle, so malformed positions/sizes cannot overflow x+w/y+h.
    if (position.x < 0 || position.y < 0 || size.w > _gridSize.w || size.h > _gridSize.h ||
        position.x > _gridSize.w - size.w || position.y > _gridSize.h - size.h)
        return false;

    return isGridFree(position, size);
}

bool Inventory::canAdd(Pointi position, Sizei size) const {
    return findFreeIndex() >= 0 && canPlace(position, size);
}

bool Inventory::canAdd(Sizei size) const {
    return !!findSpace(size);
}

InventoryEntry Inventory::add(Pointi position, const Item &item) {
    assert(item.itemId != ITEM_NULL);
    const Sizei footprint = item.inventorySize();
    assert(canAdd(position, footprint));

    int index = findFreeIndex();
    assert(index != -1); // Can store item => we should have free indices.

    return addAt(position, item, index, footprint);
}

InventoryEntry Inventory::add(const Item &item) {
    std::optional<Pointi> position = findSpace(item);
    assert(position);
    return add(*position, item);
}

InventoryEntry Inventory::tryAdd(Pointi position, const Item &item) {
    return canAdd(position, item) ? add(position, item) : InventoryEntry();
}

InventoryEntry Inventory::tryAdd(const Item &item) {
    std::optional<Pointi> position = findSpace(item);
    return position ? add(*position, item) : InventoryEntry();
}

InventoryEntry Inventory::tryAdd(Pointi position, const Item &item, const InventoryItemGeometry &geometry) {
    if (!matchesGeometry(item, geometry) || !canAdd(position, geometry.size))
        return {};
    return addAt(position, item, findFreeIndex(), geometry.size);
}

InventoryEntry Inventory::tryAdd(const Item &item, const InventoryItemGeometry &geometry) {
    if (!matchesGeometry(item, geometry))
        return {};
    const std::optional<Pointi> position = findSpace(geometry.size);
    return position ? addAt(*position, item, findFreeIndex(), geometry.size) : InventoryEntry();
}

InventoryEntry Inventory::tryRestoreAt(int index, Pointi position, const Item &item) {
    if (index < 0 || index >= _capacity || _records[index].item.itemId != ITEM_NULL ||
        item.itemId < ITEM_FIRST_VALID || item.itemId > ITEM_LAST_VALID || !pItemTable)
        return {};
    return tryRestoreAt(index, position, item, {item.itemId, item.inventorySize()});
}

InventoryEntry Inventory::tryRestoreStashAt(int index, const Item &item) {
    if (index < 0 || index >= _capacity || _records[index].item.itemId != ITEM_NULL || item.itemId == ITEM_NULL || !canStash())
        return {};
    return stashAt(item, index);
}

InventoryEntry Inventory::tryRestoreAt(int index, ItemSlot slot, const Item &item) {
    if (index < 0 || index >= _capacity || _records[index].item.itemId != ITEM_NULL ||
        item.itemId < ITEM_FIRST_VALID || item.itemId > ITEM_LAST_VALID ||
        slot < ITEM_SLOT_FIRST_VALID || slot > ITEM_SLOT_LAST_VALID || _equipment[slot] != 0)
        return {};
    return equipAt(slot, item, index); // Legacy equipment restore is deliberately table-independent.
}

InventoryEntry Inventory::tryRestoreAt(int index, Pointi position, const Item &item, const InventoryItemGeometry &geometry) {
    if (index < 0 || index >= _capacity || _records[index].item.itemId != ITEM_NULL ||
        !matchesGeometry(item, geometry) || !canPlace(position, geometry.size))
        return {};
    return addAt(position, item, index, geometry.size);
}

InventoryEntry Inventory::tryRestoreAt(int index, ItemSlot slot, const Item &item, const InventoryItemGeometry &geometry) {
    if (index < 0 || index >= _capacity || _records[index].item.itemId != ITEM_NULL || !matchesGeometry(item, geometry) ||
        slot < ITEM_SLOT_FIRST_VALID || slot > ITEM_SLOT_LAST_VALID || _equipment[slot] != 0)
        return {};
    return equipAt(slot, item, index, geometry.size);
}

bool Inventory::canEquip(ItemSlot slot) const {
    return findFreeIndex() >= 0 && _equipment[slot] == 0;
}

InventoryEntry Inventory::equip(ItemSlot slot, const Item &item) {
    assert(item.itemId != ITEM_NULL);
    assert(canEquip(slot));

    int index = findFreeIndex();
    assert(index != -1); // Can equip item => we should have free indices.

    return equipAt(slot, item, index);
}

InventoryEntry Inventory::tryEquip(ItemSlot slot, const Item &item) {
    return canEquip(slot) ? equip(slot, item) : InventoryEntry();
}

InventoryEntry Inventory::tryEquip(ItemSlot slot, const Item &item, const InventoryItemGeometry &geometry) {
    if (!matchesGeometry(item, geometry) || slot < ITEM_SLOT_FIRST_VALID || slot > ITEM_SLOT_LAST_VALID || !canEquip(slot))
        return {};
    return equipAt(slot, item, findFreeIndex(), geometry.size);
}

bool Inventory::canStash() const {
    return findFreeIndex() >= 0;
}

InventoryEntry Inventory::stash(const Item &item) {
    assert(item.itemId != ITEM_NULL);
    assert(canStash());

    int index = findFreeIndex();
    assert(index != -1);

    return stashAt(item, index);
}

InventoryEntry Inventory::tryStash(const Item &item) {
    return canStash() ? stash(item) : InventoryEntry();
}

Item Inventory::take(InventoryEntry entry) {
    assert(entry);
    assert(entry._inventory == this);

    // Stage native reset before changing any grid or equipment references; a bad maximum must leave the item live.
    Item empty = vacatedRecord(*entry);
    if (entry.zone() == INVENTORY_ZONE_GRID) {
        Recti geometry = entry.geometry();
        int xy = geometry.y * _gridSize.w + geometry.x;
        assert(xy >= 0 && xy < _gridSize.w * _gridSize.h);

        for (int y = 0; y < geometry.h; y++, xy += _gridSize.w - geometry.w)
            for (int x = 0; x < geometry.w; x++, xy++)
                _grid[xy] = 0;
    } else if (entry.zone() == INVENTORY_ZONE_EQUIPMENT) {
        _equipment[entry.slot()] = 0;
    }

    Item result = *entry;
    _records[entry.index()] = {};
    _records[entry.index()].item = std::move(empty);
    _size--;

    checkInvariants();
    return result;
}

std::optional<Pointi> Inventory::findSpace(Sizei size) const {
    assert(size.w > 0 && size.h > 0);

    if (findFreeIndex() < 0)
        return std::nullopt;

    if (_gridSize.w < size.w || _gridSize.h < size.h)
        return std::nullopt;

    for (int x = 0, xx = _gridSize.w - size.w + 1; x < xx; x++)
        for (int y = 0, yy = _gridSize.h - size.h + 1; y < yy; y++)
            if (isGridFree(Pointi(x, y), size))
                return Pointi(x, y);

    return std::nullopt;
}

InventoryEntry Inventory::find(ItemId itemId) {
    for (int i = 0; i < _capacity; i++)
        if (_records[i].item.itemId == itemId)
            return InventoryEntry(this, i);
    return {};
}

void Inventory::clear() {
    std::array<InventoryRecord, MAX_ITEMS> cleared;
    for (size_t index = 0; index < _records.size(); ++index)
        cleared[index].item = vacatedRecord(_records[index].item);
    // Publication follows complete preflight, including already-null raw-backed records.
    _records = std::move(cleared);
    _size = 0;
    _grid.fill(0);
    _equipment.fill(0);
    checkInvariants();
}

int Inventory::findFreeIndex() const {
    auto pos = std::ranges::find_if(availableRecords(), [](const InventoryRecord &data) { return data.item.itemId == ITEM_NULL; });
    return pos == availableRecords().end() ? -1 : pos - availableRecords().begin();
}

bool Inventory::isGridFree(Pointi position, Sizei size) const {
    assert(gridRect().contains(Recti(position, size)));
    for (int y = 0, xy = position.y * _gridSize.w + position.x; y < size.h; y++, xy += _gridSize.w - size.w)
        for (int x = 0; x < size.w; x++, xy++)
            if (_grid[xy] != 0)
                return false;
    return true;
}

InventoryEntry Inventory::addAt(Pointi position, const Item &item, int index, Sizei footprint) {
    int cornerXy = position.y * _gridSize.w + position.x;
    const Sizei itemSize = footprint;
    for (int y = 0, xy = cornerXy; y < itemSize.h; y++, xy += _gridSize.w - itemSize.w)
        for (int x = 0; x < itemSize.w; x++, xy++)
            _grid[xy] = -cornerXy - 1;
    _grid[cornerXy] = index + 1;

    InventoryRecord &record = _records[index];
    record.item = item;
    record.zone = INVENTORY_ZONE_GRID;
    record.position = position;
    record.footprint = footprint;
    record.slot = ITEM_SLOT_INVALID;
    _size++;

    checkInvariants();
    return InventoryEntry(this, index);
}

InventoryEntry Inventory::equipAt(ItemSlot slot, const Item &item, int index, Sizei footprint) {
    _equipment[slot] = index + 1;

    InventoryRecord &record = _records[index];
    record.item = item;
    if (record.item.mm8RawRecord)
        record.item.mm8RawRecord->setRawByte(MM8ItemByte::BODY_SLOT, std::to_underlying(slot));
    record.zone = INVENTORY_ZONE_EQUIPMENT;
    record.position = Pointi();
    record.footprint = footprint;
    record.slot = slot;
    _size++;

    checkInvariants();
    return InventoryEntry(this, index);
}

InventoryEntry Inventory::stashAt(const Item &item, int index) {
    InventoryRecord &record = _records[index];
    record.item = item;
    record.zone = INVENTORY_ZONE_STASH;
    record.footprint = Sizei();
    record.position = Pointi();
    record.slot = ITEM_SLOT_INVALID;
    _size++;

    checkInvariants();
    return InventoryEntry(this, index);
}

void Inventory::checkInvariants() const {
#ifndef NDEBUG
    // Check size.
    int actualSize = 0;
    for (int i = 0; i < MAX_ITEMS; i++)
        if (_records[i].item.itemId != ITEM_NULL)
            actualSize++;
    assert(_size == actualSize);

    // Check that we don't touch tail entries.
    for (int i = _capacity; i < MAX_ITEMS; i++)
        assert(_records[i].item.itemId == ITEM_NULL);

    // Check that grid looks valid.
    for (int xy = 0; xy < _gridSize.w * _gridSize.h; xy++) {
        if (_grid[xy] == 0)
            continue;

        if (_grid[xy] > 0) {
            int index = _grid[xy] - 1;
            assert(_records[index].zone == INVENTORY_ZONE_GRID);
            assert(_records[index].position == Pointi(xy % _gridSize.w, xy / _gridSize.w));
            assert(_records[index].item.itemId != ITEM_NULL);
        }

        if (_grid[xy] < 0) {
            int mainXy = -_grid[xy] - 1;
            assert(_grid[mainXy] > 0);
        }
    }

    // Check that equipment looks valid.
    for (ItemSlot i : _equipment.indices()) {
        if (_equipment[i] == 0)
            continue;
        int index = _equipment[i] - 1;
        assert(_records[index].zone == INVENTORY_ZONE_EQUIPMENT);
        assert(_records[index].item.itemId != ITEM_NULL);
    }

    // Check that ITEM_NULL entries have INVENTORY_ZONE_INVALID. We check tail entries too.
    for (int i = 0; i < MAX_ITEMS; i++)
        if (_records[i].item.itemId == ITEM_NULL)
            assert(_records[i].zone == INVENTORY_ZONE_INVALID);
#endif
}
