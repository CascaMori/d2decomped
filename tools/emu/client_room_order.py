# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the Frigid Highlands room used in test_client_seeds.

    uv run python client_room_order.py

With 1.14d data, populate the near rooms of (32,80) on seed 3. Restore
the two recorded server streams just before populating (24,80). Capture
assignments at the send boundary and run the real client handlers in that
order. Stub quest checks, unrelated updates, allocation and presentation.
Room lookup accepts only the target room. Stop monster initialization
immediately after its seed is set. No subsequent combat is simulated.
"""

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP

import drlg
import emu
import monsters
from objgroups import quest_stubbed


def populate(e, extended):
    game = monsters.new_game(e, 3)
    act = monsters.act_of(e, game, 111, 4)
    lvl = drlg.find_level(e, e.r32(act + 0x48), 111)
    assert lvl
    x0, y0 = e.s32(lvl + 0x1C), e.s32(lvl + 0x20)
    lookup = {}
    r = e.r32(lvl + 0x10)
    while r:
        lookup[(e.s32(r + 0x34) - x0, e.s32(r + 0x38) - y0)] = r
        r = e.r32(r + 0x24)
    center = lookup[(32, 80)]
    e.call(0x61B730, ecx=center)
    first = e.call(0x61A180, act)
    assert e.r32(first + 0x10) == center
    e.call(0x52D0F0, ecx=game, edx=first)
    for k in range(e.r32(center + 0x2C)):
        other = e.r32(e.r32(center + 8) + 4 * k)
        if other != center:
            e.call(0x61B730, ecx=other)
    ptr = e.call(0x61A180, act)
    while ptr != first:
        r = e.r32(ptr + 0x10)
        xy = (e.s32(r + 0x34) - x0, e.s32(r + 0x38) - y0)
        if xy == (24, 80):
            assert e.r32(ptr + 0x6C) == 0x7B033002
            rgn = e.r32(game + 0x10F0)
            state = ((0xCF413754, 0x5D67F7A9, 0x128C412F, 0x213C5052) if extended else
                     (0xC43D7D7D, 0x49971230, 0x0F3CE77C, 0x0228A137))
            for at, v in zip((rgn, rgn + 4, game + 0xD0, game + 0xD4), state):
                e.w32(at, v)
        e.call(0x52D0F0, ecx=game, edx=ptr)
        if xy == (24, 80):
            return game, ptr, x0, y0
        ptr = e.r32(ptr + 0x7C)
    raise AssertionError("missing room (24,80)")


def assignments(e, extended):
    game, ptr, x0, y0 = quest_stubbed(e, populate, extended)
    e.stub(0, {0x53BC50: 2, 0x61A660: 2, 0x573780: 0, 0x537860: 2})
    e.stub(
        0,
        {
            0x53D900: 0,
            0x597E20: 1,
            0x534F80: 0,
            0x451F80: 0,
            0x5541B0: 0,
            0x570E30: 0,
            0x5484B0: 1,
            0x571CD0: 0,
            0x571620: 0,
            0x55BED0: 0,
        },
    )
    packets = []

    def capture(m):
        sp = m.mu.reg_read(UC_X86_REG_ESP)
        packets.append(bytes(m.read(m.r32(sp + 4), m.r32(sp + 8))))
        return 0

    e.hook(0x5387C0, lambda m: game, 0)
    e.hook(0x53B280, capture, 2)
    e.call(0x53A8E0, e.alloc(0x1000), ecx=game, edx=ptr, limit=100000)
    assert e.mu.reg_read(UC_X86_REG_EIP) == emu.RET_MAGIC
    return packets, x0, y0


def check(extended):
    packets, x0, y0 = assignments(drlg.boot(fresh=True), extended)
    m = drlg.boot(fresh=True)
    room = m.alloc(0x100)

    def find_room(machine):
        x = machine.mu.reg_read(UC_X86_REG_ECX) - 5 * x0
        y = machine.mu.reg_read(UC_X86_REG_EDX) - 5 * y0
        assert 120 <= x < 160 and 400 <= y < 440, (x, y)
        coords.append((x, y))
        return room

    coords = []
    m.hook(0x465420, find_room, 0)
    m.hook(0x465F20, lambda e: e.mu.reg_read(UC_X86_REG_EAX), 0)
    m.hook(0x40B380, lambda e: e.alloc(0x38), 2)
    m.stub(1, {0x44DCC0: 0})
    m.stub(
        0,
        {
            0x623520: 1,
            0x620AE0: 4,
            0x620A70: 4,
            0x64C350: 2,
            0x4DC510: 0,
            0x4BC580: 3,
            0x470610: 0,
            0x623830: 1,
            0x4CD0A0: 3,
            0x4BC8D0: 0,
            0x478F20: 1,
        },
    )
    m.mu.hook_add(
        UC_HOOK_CODE, lambda mu, *args: mu.emu_stop(), begin=0x4664AC, end=0x4664AC
    )

    m.stub(111, {0x61A1B0: 1})
    m.stub(0, {0x477170: 0})
    m.w32(room + 0x6C, 0x7B033002)
    m.w32(room + 0x70, 666)
    rows = []
    seeds = []
    for packet in packets:
        kind = packet[0]
        if kind not in (0x51, 0xAC):
            continue
        unit = m.alloc(0x300)
        m.hook(0x620290, lambda e: unit, 2)
        raw = m.alloc(1024)
        m.mu.mem_write(raw, packet)
        m.call(0x45F190 if kind == 0xAC else 0x45CBD0, ecx=raw, limit=50000)
        assert m.mu.reg_read(UC_X86_REG_EIP) == (
            0x4664AC if kind == 0xAC else emu.RET_MAGIC
        )
        assert m.r32(unit + 0x28) == m.r32(room + 0x6C)
        rows.append(m.r32(unit + 4))
        seeds.append(m.r32(unit + 0x28))
        print(
            "draw",
            len(rows),
            "packet",
            hex(kind),
            "class",
            rows[-1],
            "id",
            m.r32(unit + 12),
            "subtile",
            coords[-1],
            "low",
            hex(m.r32(unit + 0x28)),
        )
    if not extended:
        assert rows == [453, 453, 434, 161, 482, 482]
        assert seeds == [0x6a011424, 0xdd4f7b9c, 0x62908a2a, 0xc3bc8421, 0xaf068a22, 0x99ab4d5e]
        return
    assert rows == [493, 493, 493, 442, 438, 453, 453, 434, 161, 482, 482]
    assert coords[4] == (152, 414)
    assert len(coords) == 11
    assert seeds == [0x6a011424, 0xdd4f7b9c, 0x62908a2a, 0xc3bc8421, 0xaf068a22,
                     0x99ab4d5e, 0xa80be091, 0xf9b37f02, 0x74351fbd, 0x850fbd11, 0xb5143007]


if __name__ == "__main__":
    check(False)
    check(True)
