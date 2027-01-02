# SPDX-License-Identifier: GPL-3.0-or-later
"""What game.exe's superunique maker FUN_005a49b0 does for each SuperUniques row once the boss stands: the units its
switch (on hcIdx, 0x5a4bdb) makes besides the minions, the quest and the state it puts on him, and what it draws.

    python superunique_company.py > game.txt                  every row, difficulty and seed, one line each
    python superunique_company.py --inc > ../../tests/superunique_company_cases.inc
    python superunique_company.py --mutation-check            one byte changed at a time in the switch: each is seen
    python superunique_company.py --live [seeds]              a real game and level, nothing stubbed: who stands there after

A line: `row difficulty level seed | made, bit, again | mods quest state ai council attached | rows@radius/flags ... | seed after`.
FUN_005a09e0 (the boss himself, superunique placement's own oracles) answers with a unit whose seed is {seed, 666}. The switch,
FUN_005b24e0 and FUN_0063ec70 (the level's own minion) run as they are on the real tables; hooked and logged are the unit
maker FUN_005b23c0, and what sits before the switch (FUN_005a0600's mods, FUN_005a2120's inits and minions, both proven
elsewhere). `again`: the row asked for once more with its bit at game +0x1d30 set.
"""
# gaps-runs: FUN_005a49b0 FUN_005b24e0 FUN_0063ec70
import sys

from unicorn.x86_const import UC_X86_REG_EDX

import drlg

MAKE = 0x5A49B0
ROWS = 66
SEEDS = (1, 2, 3, 5, 0x1234, 0x89ABCDEF, 0xFFFFFFFF)
LEVELS = {0x3C: (110, 121, 124, 131)}            # Nihlathak's company is the level's own minion; the rest ask no level
# The bytes of the switch's cases that carry a meaning: count, class, radius, flags, quest, state, AI, and the case table.
MUTANTS = {"Countess state": 0x5A4C01, "Countess quest": 0x5A4C09, "Countess AI": 0x5A4C14, "Council quest": 0x5A4C42,
           "seal quest": 0x5A4C78, "Cow King quest": 0x5A4CA5, "Radament's roll": 0x5A4CD5, "Radament's two more": 0x5A4CE2,
           "Radament's radius": 0x5A4CE8, "Radament's skeletons": 0x5A4CEC, "poison mage": 0x5A4D02, "cold mage": 0x5A4D16,
           "fire mage": 0x5A4D2A, "lightning mage": 0x5A4D3E, "Shenk's flags": 0x5A4D6E, "Shenk's count": 0x5A4D70,
           "Shenk's radius": 0x5A4D72, "Shenk's minion": 0x5A4D76, "Shenk's quest": 0x5A4D84, "Shenk's state": 0x5A4D9A,
           "Ancients' quest": 0x5A4DC4, "Nihlathak's family": 0x5A4DDE, "Nihlathak's flags": 0x5A4DEF, "Nihlathak's count": 0x5A4DF1,
           "Nihlathak's radius": 0x5A4DF3, "Nihlathak's quest": 0x5A4E01, "Achmel's flags": 0x5A4E2E, "Achmel's count": 0x5A4E30,
           "Achmel's radius": 0x5A4E32, "Achmel's mage": 0x5A4E36, "the bit set": 0x5A4A89, "the company's leader": 0x5B253A}


def step(low, high):
    """One draw of the game's seed {low, high}."""
    value = low * 0x6AC690C5 + high
    return value & 0xFFFFFFFF, value >> 32


class Maker:
    """FUN_005a49b0 on the real tables with the calls round the switch logged."""

    def __init__(self):
        e = self.e = drlg.boot(fresh=True)
        self.game, self.boss, self.data, self.made_unit = e.alloc(0x2000), e.alloc(0x200), e.alloc(0x100), e.alloc(0x200)
        self.control = e.alloc(0x80)
        self.level, self.log = 0, []
        for unit in (self.boss, self.made_unit):
            e.w32(unit, 1)
            e.w32(unit + 0x14, self.data)
        e.w32(self.boss + 0xC, 77)
        e.w32(self.made_unit + 0xC, 78)
        e.w32(self.data + 0x28, self.control)
        e.hook(0x5A_09E0, lambda e: self.boss, 6)
        e.hook(0x5A_0600, lambda e: 0, 1)
        e.hook(0x5A_2120, lambda e: 0, 3)
        e.hook(0x5A_1650, lambda e: 0, 1)
        e.hook(0x5A_4850, lambda e: self.note("mod", e.arg(0), e.arg(1)), 2)
        e.hook(0x54_36B0, lambda e: self.note("quest", e.arg(0)), 1)
        e.hook(0x63_9DB0, lambda e: self.note("state", e.arg(1), e.arg(2)), 3)
        e.hook(0x5B_0E00, lambda e: self.note("ai", e.arg(1)), 2)
        e.hook(0x54_5B50, lambda e: self.note("council"), 0)
        e.hook(0x58_F030, self.attach, 4)
        e.hook(0x58_F100, lambda e: 0, 1)
        e.hook(0x5B_23C0, self.make, 4)
        e.hook(0x62_0BB0, lambda e: 0x1234, 1)
        e.hook(0x61_A1B0, lambda e: self.level, 1)

    def note(self, *what):
        self.log.append(what)
        return 0

    def make(self, e):
        require(e.mu.reg_read(UC_X86_REG_EDX) == self.boss, "made round another unit")
        self.log.append(("make", *(e.arg(i) for i in range(4))))
        return self.made_unit

    def attach(self, e):
        if e.mu.reg_read(UC_X86_REG_EDX) == self.made_unit:
            require(e.arg(0) == 77, "attached to another unit")
            self.log.append(("attach",))
        return 0

    def run(self, row, difficulty, level, seed):
        """The line for one case."""
        e = self.e
        self.level, self.log = level, []
        e.mu.mem_write(self.game, bytes(0x2000))
        e.mu.mem_write(self.game + 0x6D, bytes([difficulty]))
        e.mu.mem_write(self.data, bytes(0x28))
        e.w32(self.boss + 0x20, seed)
        e.w32(self.boss + 0x24, 666)
        made = e.call(MAKE, 100, 200, row, ecx=self.game, edx=0x1234, require_return=True) == self.boss
        bits = sum(bin(byte).count("1") for byte in e.read(self.game + 0x1D30, 16))
        own = e.read(self.game + 0x1D30 + row // 8, 1)[0] >> (row % 8) & 1
        log, self.log = self.log, []
        after = e.r32(self.boss + 0x20), e.r32(self.boss + 0x24)
        again = e.call(MAKE, 100, 200, row, ecx=self.game, edx=0x1234, require_return=True) == self.boss
        def told(kind): return ".".join(",".join(f"{v:#x}" for v in entry[1:]) for entry in log if entry[0] == kind) or "-"
        makes = [entry[1:] for entry in log if entry[0] == "make"]
        groups = []
        for cls, mode, radius, flags in makes:
            what = f"{cls}@{radius}/{flags:#x}m{mode}"
            if groups and groups[-1][0] == what: groups[-1][1] += 1
            else: groups.append([what, 1])
        attached = sum(entry[0] == "attach" for entry in log)
        return (f"{row} {difficulty} {level} {seed} | made {int(made)} bit {own} of {bits} again {int(again)} | mods {told('mod')} quest {told('quest')} "
                f"state {told('state')} ai {told('ai')} council {sum(entry[0] == 'council' for entry in log)} attached {attached} | "
                + (" ".join(f"{n}x{what}" for what, n in groups) or "-") + f" | {after[0]} {after[1]}")


def require(good, what):
    """Stop on an observation the oracle can't read."""
    if not good: raise SystemExit(f"superunique_company: {what}")


def cases():
    for row in range(ROWS):
        for difficulty in range(3):
            for level in LEVELS.get(row, (0,)):
                for seed in SEEDS: yield row, difficulty, level, seed


def inc(lines):
    """The cases as the test reads them: seed 1 alone for a row that makes nobody, as it draws nothing."""
    print("// Generated by tools/emu/superunique_company.py --inc (game.exe 1.14d, FUN_005a49b0). Do not edit.")
    print("// SuperUniques row, difficulty, level, the boss's seed as the switch is reached; once: one a game (Stacks 0); state 118 on")
    print("// him; units in his group; {class, count} in the order made, their radius; his seed after.")
    for line in lines:
        head, made, sets, units, after = line.split(" | ")
        row, difficulty, level, seed = head.split()
        if units == "-" and seed != "1": continue
        again = made.split()[-1]
        fields = dict(zip(*[iter(sets.split())] * 2))
        groups, radius = [], 0
        for group in [] if units == "-" else units.split():
            count, what = group.split("x", 1)
            cls, rest = what.split("@")
            radius = int(rest.split("/")[0])
            groups.append(f"{{ {cls}, {count} }}")
        low, high = after.split()
        print(f"    {{ {row}, {difficulty}, {level}, {seed}u, {'true' if again == '0' else 'false'}, {'true' if '0x76,0x1' in fields['state'] else 'false'}, "
              f"{fields['attached']}, {'{ { ' + ', '.join(groups) + ' } }' if groups else '{}'}, {radius}, {low}u, {high}u }},")


def mutation_check():
    maker = Maker()
    todo = [case for case in cases() if case[1] == 0 and case[3] in (1, 2, 3)]
    clean = [maker.run(*case) for case in todo]
    missed = 0
    for name, at in MUTANTS.items():
        old = maker.e.read(at, 1)
        maker.e.mu.mem_write(at, bytes([old[0] ^ (0x28 if name == "the bit set" else 1)]))
        maker.e.mu.ctl_remove_cache(at, at + 1)
        try: seen = [maker.run(*case) for case in todo] != clean
        except (RuntimeError, SystemExit): seen = True
        maker.e.mu.mem_write(at, old)
        maker.e.mu.ctl_remove_cache(at, at + 1)
        missed += not seen
        print(f"{'caught' if seen else 'MISSED'}: {name} ({at:#x})")
    require([maker.run(*case) for case in todo] == clean, "a mutant was left in")
    print(f"{len(MUTANTS) - missed} of {len(MUTANTS)} caught")
    return 1 if missed else 0


# A quest's boss in a real game: the level, and where he's asked for (an object's spot, or BaalThrone's and 13 south).
LIVE = ((0x24, 108, 2, 255, 0), (0x25, 108, 2, 255, 0), (0x26, 108, 2, 255, 0), (0x2B, 120, 2, 474, 0), (0x2C, 120, 2, 475, 0), (0x2D, 120, 2, 476, 0),
        (0x3C, 124, 2, 462, 0), (0x3D, 131, 1, 543, 13), (0x3E, 131, 1, 543, 13), (0x3F, 131, 1, 543, 13), (0x40, 131, 1, 543, 13), (0x41, 131, 1, 543, 13))


def live(seeds):
    """FUN_005a49b0 in a game and level of game.exe's own making: the units made, by class, and the game seed's steps."""
    import monsters
    e = drlg.boot(fresh=True)
    for seed in range(1, seeds + 1):
        for difficulty in range(3):
            for lid in (108, 120, 124, 131):
                game = monsters.new_game(e, seed, difficulty)
                act = monsters.act_of(e, game, lid, drlg.act_of(lid))
                level = drlg.find_level(e, e.r32(act + 0x48), lid)
                rooms, room2 = set(), e.r32(level + 0x10)
                while room2:
                    e.call(0x61_B730, ecx=room2)
                    rooms.add(room2)
                    room2 = e.r32(room2 + 0x24)
                def each_room(act=act, rooms=rooms):
                    room1 = e.call(0x61_A180, act)
                    while room1:
                        if e.r32(room1 + 0x10) in rooms: yield room1
                        room1 = e.r32(room1 + 0x7C)
                for room1 in each_room(): e.call(0x52_D0F0, ecx=game, edx=room1)
                def units(kind):
                    out = {}
                    for room1 in each_room():
                        unit = e.r32(room1 + 0x74)
                        while unit:
                            if e.r32(unit) == kind: out[e.r32(unit + 0xC)] = unit
                            unit = e.r32(unit + 0xE8)
                    return out
                for row, where, kind, cls, south in LIVE:
                    if where != lid: continue
                    anchor = next((u for u in units(kind).values() if e.r32(u + 4) == cls), 0)
                    if not anchor:
                        print(f"seed {seed} diff {difficulty} row {row}: no {cls} on level {lid}")
                        continue
                    path = e.r32(anchor + 0x2C)
                    x, y = (e.r32(path + 0xC), e.r32(path + 0x10)) if kind == 2 else (e.r16(path + 2), e.r16(path + 6))
                    room1 = e.call(0x61_9DA0, act, x, y + south)
                    before, stream = units(1), (e.r32(game + 0xD0), e.r32(game + 0xD4))
                    boss = e.call(MAKE, x, y + south, row, ecx=game, edx=room1, limit=40000000)
                    new = [u for i, u in units(1).items() if i not in before]
                    after, steps = (e.r32(game + 0xD0), e.r32(game + 0xD4)), 0
                    while stream != after and steps < 1000: stream, steps = step(*stream), steps + 1
                    told = {}
                    for unit in new:
                        data = e.r32(unit + 0x14)
                        owner = e.r32(e.r32(data + 0x28) + 0x2C)
                        mods = bytes(e.read(data + 0x1C, 9)).rstrip(b"\0")
                        what = (e.r32(unit + 4), "boss" if unit == boss else "minion" if e.r16(data + 0x16) & 0x10 else "plain",
                                "his group" if boss and owner == e.r32(boss + 0xC) else "on its own", e.r32(unit + 0x10), "" if unit == boss else ".".join(map(str, mods)))
                        told[what] = told.get(what, 0) + 1
                    print(f"seed {seed} diff {difficulty} row {row} level {lid}: {len(new)} made, {steps} game seed steps: "
                          + ", ".join(f"{n} x class {c} {role} ({whose}, mode {mode}{', mods ' + mods if mods else ''})" for (c, role, whose, mode, mods), n in sorted(told.items(), key=str)), flush=True)


def main():
    if "--mutation-check" in sys.argv: return mutation_check()
    if "--live" in sys.argv:
        live(int(sys.argv[sys.argv.index("--live") + 1]) if sys.argv[-1] != "--live" else 1)
        return 0
    maker = Maker()
    lines = [maker.run(*case) for case in cases()]
    if "--inc" in sys.argv: inc(lines)
    else: print("\n".join(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
