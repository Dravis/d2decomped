# SPDX-License-Identifier: GPL-3.0-or-later
"""Where a joined player is: the host's word of it, the client's answer and what the host does with that.

    cd tools/emu
    .venv/bin/python own_place.py --exe /path/to/game.exe --mutation-check
    .venv/bin/python own_place.py --exe /path/to/game.exe --inc     (writes tests/own_place_cases.inc)

# gaps-runs: FUN_0054cd50

The client: a whole S->C 0x16, 0x18, 0x95 or 0x96 goes to its handler (FUN_0045d2e0, FUN_0045d9b0, FUN_0045db20,
FUN_0045dc50), which runs game.exe's own unpacker, correction (FUN_004804e0), C->S builder (FUN_004785d0) and sender
(FUN_00478350), over a unit and path in its own layout. What FUN_0052ae50 (the socket's) is given is the answer: 5f,
u16 x, u16 y, our spot, or nothing. Hooked: the stats set, the unit's room, the rooms' lookup by spot, and the
on-screen test FUN_004dbf20 (ours always is).

The host: FUN_0054cd50 over a player unit, with its distance (FUN_006417f0) and its S->C 0x15 (FUN_00548010) real. Hooked:
the skill in use, the states, the target unit, whether a path reaches the spot (FUN_0054cb10), the move there
(FUN_0054cc40, player_walk_resync.py's), the walk (FUN_005809d0) and the packet builder FUN_0053bc10.

The model beside each is written from the disassembly; --mutation-check bends it one way at a time and wants each caught.
"""
import argparse
import hashlib
import random
import struct
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDI, UC_X86_REG_EDX

import emu

GAME_SHA256 = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"
INC = Path(__file__).resolve().parents[2] / "tests" / "own_place_cases.inc"

HANDLERS = {0x16: 0x45D2E0, 0x18: 0x45D9B0, 0x95: 0x45DB20, 0x96: 0x45DC50}
CLIENT_PLAYER = 0x7A6A70        # the client's own player (FUN_00463dd0, FUN_00463de0)
CLIENT_PING = 0x7A04A4          # FUN_0044ce60
LAST_SENT_MS = 0x7BB5B8         # FUN_00478350's: when the last packet went, and its bytes at 0x7bb3b8
LAST_SENT = 0x7BB3B8
HOST_ANSWER = 0x54CD50
SELF_ID = 7
NU, WL, RN, TN, DT, DD = 1, 2, 3, 5, 0, 0x11    # PlrMode rows

CLIENT_CLAIMS = ("standing_is_five", "walking_is_three", "running_is_five", "tolerance_one_more", "ping_ignored", "ping_not_rounded",
                 "goal_ahead", "goal_ignored", "goal_far_too", "one_axis", "host_spot_sent", "dead_sends",
                 "no_room_sends", "repeat_sends", "zero_sends")
HOST_CLAIMS = ("from_four", "walk_from_fourteen", "moved_past_45", "moved_from_16", "state_ignored", "walks_with_target", "always_walks",
               "unreached_silent", "moved_answers", "skill_ignored", "dead_answers", "size_ignored", "distance_is_largest")


def signed(byte):
    return byte - 0x100 if byte > 0x80 else byte


def packed(fields):
    """Bits, low first, as FUN_00411020 reads them."""
    value = at = 0
    for field, width in fields:
        value |= (field & ((1 << width) - 1)) << at
        at += width
    return value.to_bytes((at + 7) // 8, "little")


def word(kind, x, y, dx, dy):
    place = [(x, 16), (y, 16), (dx, 8), (dy, 8)]
    if kind == 0x16:
        return struct.pack("<BHBBIHH", 0x16, 13, 1, 0, SELF_ID, x, y)
    if kind == 0x18:
        return packed([(0x18, 8), (100, 15), (90, 15), (80, 15), (0, 7), (0, 7)] + place)
    if kind == 0x95:
        return packed([(0x95, 8), (100, 15), (90, 15), (80, 15)] + place)
    return packed([(0x96, 8), (80, 15)] + place)


class Client:
    def __init__(self, machine):
        self.machine = machine
        self.unit, self.path, self.packet = machine.alloc(0x200), machine.alloc(0x200), machine.alloc(0x40)
        self.now, self.sent, self.rooms = 1000, [], 1
        for slot, (name, _) in machine.slots.items():
            if name == "GetTickCount":
                machine.slots[slot] = (name, lambda _e: (self.now, 0))
        machine.stub(0, {0x627260: 4, 0x620BB0: 1, 0x620650: 1, 0x6206B0: 1, 0x480E70: 0, 0x4647D0: 0, 0x463740: 1})
        machine.stub(1, {0x4DBF20: 1})
        machine.hook(0x619DA0, lambda _e: self.rooms, 3)
        machine.hook(0x463990, lambda e: self.unit if (e.mu.reg_read(UC_X86_REG_ECX), e.mu.reg_read(UC_X86_REG_EDX)) == (SELF_ID, 0) else 0, 0)
        machine.hook(0x52AE50, self.raw_send, 3)

    def raw_send(self, e):
        self.sent.append(e.read(e.arg(2), e.arg(0)))
        return 1

    def hear(self, case):
        m = self.machine
        m.w32(self.unit, 0)
        m.w32(self.unit + 0x10, case["mode"])
        m.w32(self.unit + 0xC, SELF_ID)
        m.w32(self.unit + 0x2C, self.path)
        m.mu.mem_write(self.path, struct.pack("<HHHH", 0, case["x"], 0, case["y"]))
        m.w32(CLIENT_PLAYER, self.unit)
        m.w32(CLIENT_PING, case["ping"])
        m.mu.mem_write(self.packet, case["packet"] + bytes(8))
        m.mu.mem_write(LAST_SENT, case["before"] + bytes(8))
        m.w32(LAST_SENT_MS, self.now - case["before_ms"])
        self.rooms, self.sent = case["room"], []
        m.call(HANDLERS[case["packet"][0]], ecx=self.packet, limit=200_000, require_return=True)
        return b"".join(self.sent)


def client_model(case, bent=None):
    x, y, mode, ping = case["x"], case["y"], case["mode"], case["ping"]
    host_x, host_y, dx, dy = case["host"]
    if (host_x == 0 or host_y == 0) and bent != "zero_sends":
        return b""
    if mode in (DT, DD) and bent != "dead_sends":
        return b""
    base = {NU: 5 if bent == "standing_is_five" else 3, RN: 5 if bent == "running_is_five" else 7,
            WL: 3 if bent == "walking_is_three" else 5}.get(mode, 5)
    most = base + (0 if bent == "ping_ignored" else (ping + (0 if bent == "ping_not_rounded" else 50)) >> 7)
    most += bent == "tolerance_one_more"
    across, down = x - host_x, y - host_y
    near = abs(across) <= most and (abs(down) <= most or bent == "one_axis")
    if not near and bent != "goal_ignored" and case["packet"][0] != 0x16:
        flip = -1 if bent == "goal_ahead" else 1
        behind_x, behind_y = (host_x + flip * signed(dx)) & 0xFFFF, (host_y + flip * signed(dy)) & 0xFFFF
        apart = across * across + down * down
        near = behind_x > 0 and (apart < 100 or bent == "goal_far_too") and (x - behind_x) ** 2 + (y - behind_y) ** 2 < apart
    if near or (not case["room"] and bent != "no_room_sends"):
        return b""
    answer = struct.pack("<BHH", 0x5F, *((host_x, host_y) if bent == "host_spot_sent" else (x, y)))
    return b"" if answer == case["before"] and case["before_ms"] < 200 and bent != "repeat_sends" else answer


def client_cases(rng, count):
    """The edges of each tolerance, then random ones about them."""
    cases = []

    def add(kind, mode, ping, off_x, off_y, dx=0, dy=0, room=1, before_ms=5000, same=False, host=(400, 300)):
        x, y = (host[0] or 400) + off_x, (host[1] or 300) + off_y
        cases.append({"packet": word(kind, *host, dx, dy), "host": (*host, dx, dy), "x": x, "y": y, "mode": mode, "ping": ping, "room": room,
                      "before": struct.pack("<BHH", 0x5F, x, y) if same else b"\x6d\0\0\0\0", "before_ms": before_ms})

    for kind in HANDLERS:
        for mode, most in ((NU, 3), (WL, 5), (RN, 7), (TN, 5), (6, 5), (10, 5)):
            for off in (most, most + 1, -most, -most - 1):
                add(kind, mode, 0, off, 0)
                add(kind, mode, 0, 1, off)
            add(kind, mode, 77, most + 1, 0)
            add(kind, mode, 78, most + 1, 0)
            add(kind, mode, 300, most + 3, 0)
        add(kind, NU, 0, 20, 20, room=0)
        add(kind, NU, 0, 20, 20, host=(0, 300))
        add(kind, NU, 0, 20, 20, host=(400, 0))
        add(kind, NU, 0, 20, 20, before_ms=199, same=True)
        add(kind, NU, 0, 20, 20, before_ms=200, same=True)
        add(kind, NU, 0, 20, 20, before_ms=10)
        for mode in (DT, DD):
            add(kind, mode, 0, 20, 20)
        for off, dx in ((8, 8), (8, 0xF8), (9, 1), (10, 10), (9, 0x80), (-9, 0x80), (-9, 0xF7), (4, 0xFF), (20, 20)):
            add(kind, NU, 0, off, 0, dx, 0)
            add(kind, NU, 0, 0, off, 0, dx)
    while len(cases) < count:
        add(rng.choice(tuple(HANDLERS)), rng.choice((1, 1, 2, 3, 3, 4, 5, 6, 7, 10, 18)), rng.choice((0, 20, 77, 78, 200, 205, 206, 1000)),
            rng.randint(-16, 16), rng.randint(-16, 16), rng.randrange(256), rng.randrange(256),
            host=(rng.randint(200, 60000), rng.randint(200, 60000)))
    return cases


class Host:
    def __init__(self, machine):
        self.machine = machine
        self.game, self.unit, self.path, self.packet = (machine.alloc(0x200) for _ in range(4))
        self.did, self.case = [], None
        reg = {"eax": UC_X86_REG_EAX, "ebx": UC_X86_REG_EBX, "ecx": UC_X86_REG_ECX, "edx": UC_X86_REG_EDX, "edi": UC_X86_REG_EDI}

        def says(name, registers, nstack, answer):
            def handler(e):
                values = [e.mu.reg_read(reg[register]) for register in registers]
                self.did.append((name, *values, *(e.arg(i) for i in range(nstack))))
                return answer()
            return handler

        machine.hook(0x5531C0, lambda _e: 0x1234, 1)
        machine.hook(0x620250, lambda _e: int(self.case["skill"]), 1)
        machine.hook(0x639DF0, lambda e: int(self.case["state"] and e.arg(1) == 0x6C), 2)
        machine.hook(0x553540, lambda _e: int(self.case["target"]), 2)
        machine.hook(0x54CB10, says("reach", ("eax", "ebx"), 2, lambda: int(self.case["reach"])), 2)
        machine.hook(0x54CC40, says("moved", ("ecx", "eax"), 1, lambda: int(self.case["moves"])), 1)
        machine.hook(0x5809D0, says("walk", ("ecx", "edx"), 5, lambda: 1), 5)
        machine.hook(0x53BC10, says("packet", ("ecx", "edx"), 5, lambda: 0), 5)

    def hear(self, case):
        m = self.machine
        self.case, self.did = case, []
        m.w32(self.unit, 0)
        m.w32(self.unit + 0xC, SELF_ID)
        m.w32(self.unit + 0x10, case["mode"])
        m.w32(self.unit + 0x2C, self.path)
        m.mu.mem_write(self.path, struct.pack("<HHHH", 0, case["at"][0], 0, case["at"][1]))
        m.mu.mem_write(self.packet, struct.pack("<BHH", 0x5F, *case["to"]))
        answer = m.call(HOST_ANSWER, self.packet, case["size"], ecx=self.game, edx=self.unit, limit=200_000, require_return=True)
        # The packet's id is DL: the rest of EDX is whatever was there.
        return answer, [(act[0], act[1], act[2] & 0xFF, *act[3:]) if act[0] == "packet" else act for act in self.did]


def host_model(rig, case, bent=None):
    if case["size"] != 5 and bent != "size_ignored":
        return 3, []
    (at_x, at_y), (x, y) = case["at"], case["to"]
    across, down = abs(x - at_x), abs(y - at_y)
    apart = max(across, down) if bent == "distance_is_largest" else max(across, down) + min(across, down) // 2
    if (case["skill"] and bent != "skill_ignored") or (case["mode"] in (DT, DD) and bent != "dead_answers"):
        return 0, []
    if apart < (4 if bent == "from_four" else 5):
        return 0, []
    first, last = {"walk_from_fourteen": (14, 45), "moved_from_16": (16, 45), "moved_past_45": (15, 46)}.get(bent, (15, 45))
    if first <= apart <= last and (not case["state"] or bent == "state_ignored") and bent != "always_walks":
        did = [("reach", rig.unit, x, rig.game, y)]
        if case["reach"]:
            did.append(("moved", x, y, rig.game))
        if not (case["reach"] and case["moves"] and bent != "moved_answers") and bent != "unreached_silent":
            did.append(("packet", 0x1234, 0x15, 0, SELF_ID, at_x, at_y, 0))
        return 0, did
    if case["target"] and bent != "walks_with_target":
        return 0, []
    return 0, [("walk", rig.game, rig.unit, 0, 3 if case["mode"] == RN else 2, x, y, 0)]


def host_cases(rng, count):
    cases = []

    def add(off_x, off_y, **more):
        case = {"at": (400, 300), "to": (400 + off_x, 300 + off_y), "size": 5, "mode": NU, "skill": 0, "state": 0, "target": 0, "reach": 1, "moves": 1}
        case.update(more)
        cases.append(case)

    for off in (0, 3, 4, 5, 9, 14, 15, 16, 30, 45, 46, 80):
        for more in ({}, {"state": 1}, {"target": 1}, {"reach": 0}, {"moves": 0}, {"mode": RN}, {"skill": 1}, {"mode": DT}, {"mode": DD}, {"size": 6}):
            add(off, 0, **more)
            add(0, -off, **more)
    while len(cases) < count:
        add(rng.randint(-50, 50), rng.randint(-50, 50), mode=rng.choice((1, 2, 3, 5, 6)), at=(400, 300), state=rng.randrange(4) == 0,
            target=rng.randrange(4) == 0, reach=rng.randrange(4) != 0, moves=rng.randrange(4) != 0, skill=rng.randrange(8) == 0)
    return cases


def write_inc(cases, answers):
    """A spread of the client's: those a joined NetGame can be given (a living player, a room, nothing sent before)."""
    rows = []
    for case, sent in zip(cases, answers, strict=True):
        if case["mode"] in (DT, DD) or not case["room"] or case["before_ms"] < 5000:
            continue
        rows.append(f'{{ "{case["packet"].hex()}", {case["x"]}, {case["y"]}, {case["mode"]}, {case["ping"]}, "{sent.hex()}" }},')
    head = ("// SPDX-License-Identifier: GPL-3.0-or-later\n"
            "// What game.exe 1.14d's client sent for each packet: tools/emu/own_place.py --inc.\n")
    INC.write_text(head + "\n".join(rows) + "\n", encoding="utf-8", newline="\n")
    print(f"{INC.name}: {len(rows)} cases, {sum(1 for row in rows if not row.endswith(chr(34) * 2 + ' },'))} answered")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--exe", type=Path, help="game.exe 1.14d")
    parser.add_argument("--count", type=int, default=2000)
    parser.add_argument("--inc", action="store_true", help="write tests/own_place_cases.inc")
    parser.add_argument("--mutation-check", action="store_true")
    args = parser.parse_args()
    exe = args.exe or Path(emu.data_path()) / "bin" / "game.exe"
    if hashlib.sha256(exe.read_bytes()).hexdigest() != GAME_SHA256:
        raise SystemExit(f"{exe} is not game.exe 1.14d")
    machine = emu.Emu(str(exe))
    client, host = Client(machine), Host(machine)

    rng = random.Random(0x5F)
    clients = client_cases(rng, max(args.count, 300))
    answers = [client.hear(case) for case in clients]
    hosts = host_cases(rng, max(args.count, 300))
    did = [host.hear(case) for case in hosts]
    for case, sent in zip(clients, answers, strict=True):
        if sent != client_model(case):
            raise SystemExit(f"client: {case}: game.exe sent {sent.hex()!r}, the model {client_model(case).hex()!r}")
    for case, real in zip(hosts, did, strict=True):
        if real != host_model(host, case):
            raise SystemExit(f"host: {case}: game.exe {real}, the model {host_model(host, case)}")
    print(f"ok: {len(clients)} packets to the client, {sum(map(bool, answers))} answered; {len(hosts)} answers to the host")
    if args.inc:
        write_inc(clients[:400], answers[:400])
    if args.mutation_check:
        for claim in CLIENT_CLAIMS:
            caught = sum(sent != client_model(case, claim) for case, sent in zip(clients, answers, strict=True))
            if not caught:
                raise SystemExit(f"UNCATCHED client.{claim}")
            print(f"caught client.{claim}: {caught}")
        for claim in HOST_CLAIMS:
            caught = sum(real != host_model(host, case, claim) for case, real in zip(hosts, did, strict=True))
            if not caught:
                raise SystemExit(f"UNCATCHED host.{claim}")
            print(f"caught host.{claim}: {caught}")
        print("mutants ok")


if __name__ == "__main__":
    main()
