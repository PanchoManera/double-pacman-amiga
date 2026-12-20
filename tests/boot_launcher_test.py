#!/usr/bin/env python3
"""Test the Execute HUNK against mock OS vectors with machine68k 0.5.3."""
import argparse
from pathlib import Path
from struct import unpack_from
import unittest

from machine68k import CPUType, Machine, Register as R


def relocated(binary, base):
    header = unpack_from(">8I", binary)
    assert header[:5] == (1011, 0, 1, 0, 0)
    assert header[5] == (header[7] | 0x40000000) and header[6] == 1001
    size = header[7] * 4
    result = bytearray(binary[32:32 + size])
    pos = 32 + size
    tag, count, target = unpack_from(">3I", binary, pos)
    assert tag == 1004 and count and target == 0
    pos += 12
    offsets = unpack_from(f">{count}I", binary, pos)
    assert binary[pos + 4 * count:] == bytes.fromhex("00000000 000003f2")
    assert len(set(offsets)) == count
    for i in offsets:
        assert i % 2 == 0 and i + 4 <= size
        addr, = unpack_from(">I", result, i)
        assert addr < size
        result[i:i+4] = (base + addr).to_bytes(4, "big")
    return bytes(result)


class BootTest(unittest.TestCase):
    def run_case(self, *, open_ok=True, load_ok=True, child_result=0):
        machine = Machine(CPUType.M68000, 512)
        self.addCleanup(machine.cleanup)
        cpu, mem = machine.cpu, machine.mem
        exec_base, dos_base = 0x4000, 0x8000
        stack, start, exit_addr, child = 0x7f000, 0x18400, 0x12000, 0x34000
        mem.w32(4, exec_base)
        mem.w32(stack, exit_addr)
        mem.w_block(start, relocated(self.program, start))
        cpu.w_sp(stack)
        cpu.w_pc(start)
        preserved = [R(i) for i in (*range(2, 8), *range(10, 15))]
        for reg in preserved:
            cpu.w_reg(reg, 0x5a110000 + int(reg))
        calls = []

        def vector(addr, name, value):
            def trap(op, pc):
                if name == "open":
                    calls.append((name, mem.r_cstr(cpu.r_reg(R.A1)), cpu.r_reg(R.D0)))
                elif name == "load":
                    calls.append((name, mem.r_cstr(cpu.r_reg(R.D1))))
                elif name == "unload":
                    calls.append((name, cpu.r_reg(R.D1)))
                elif name == "close":
                    calls.append((name, cpu.r_reg(R.A1)))
                else:
                    calls.append(name)
                if name == "exit":
                    return machine.create_execute_end("returned")
                for reg in (R.D1, R.A0, R.A1):
                    cpu.w_reg(reg, 0xbaadf00d)
                cpu.w_reg(R.D0, value)

            mem.w16(addr, 0xa000 + machine.traps.alloc(trap))
            mem.w16(addr + 2, 0x4e75)  # RTS

        vector(exec_base - 552, "open", dos_base if open_ok else 0)
        vector(dos_base - 150, "load", child >> 2 if load_ok else 0)
        vector(child + 4, "child", child_result)
        vector(dos_base - 156, "unload", 0x1111)
        vector(exec_base - 414, "close", 0x2222)
        vector(exit_addr, "exit", 0)
        machine.execute(20000)
        expected = [("open", "dos.library", 0)]
        if open_ok:
            expected.append(("load", "DoublePacman"))
            if load_ok:
                expected.extend(["child", ("unload", child >> 2)])
            expected.append(("close", dos_base))
        self.assertEqual(calls, expected + ["exit"])
        self.assertEqual(cpu.r_reg(R.D0), child_result if open_ok and load_ok else 20)
        self.assertEqual(cpu.r_sp(), stack + 4)
        for reg in preserved:
            self.assertEqual(cpu.r_reg(reg), 0x5a110000 + int(reg))

    def test_no_dos(self):
        self.run_case(open_ok=False)

    def test_load_failure(self):
        self.run_case(load_ok=False)

    def test_normal_exit(self):
        self.run_case()

    def test_child_error(self):
        self.run_case(child_result=10)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("execute", type=Path)
    BootTest.program = parser.parse_args().execute.read_bytes()
    unittest.main(argv=["boot_launcher_test"], verbosity=2)
