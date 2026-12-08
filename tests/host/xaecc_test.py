#!/usr/bin/env python3
import importlib.util, pathlib, struct, unittest
ROOT=pathlib.Path(__file__).resolve().parents[2]
spec=importlib.util.spec_from_file_location("xaecc",ROOT/"tools/xaecc.py")
xaecc=importlib.util.module_from_spec(spec); spec.loader.exec_module(xaecc)
class XASV2Tests(unittest.TestCase):
    def test_pacman_assembles_and_has_v2_header(self):
        image=xaecc.assemble((ROOT/"programs/PACMAN.XAS").read_text())
        fields=xaecc.HEADER.unpack_from(image)
        self.assertEqual(fields[0],b"XAE2"); self.assertEqual(fields[1],2)
        self.assertEqual(fields[2],0x8664); self.assertEqual(fields[3],36)
        self.assertGreater(fields[5],100); self.assertGreater(fields[6],130)
        self.assertLessEqual(fields[9],xaecc.MAX_MEMORY)
        self.assertEqual(xaecc.fnv1a(image[36:]),fields[8])
    def test_reject_memory_smaller_than_data(self):
        with self.assertRaisesRegex(ValueError,"exceeds MEMORY"):
            xaecc.assemble('MEMORY 1\nDB "TOO LONG"\nHALT\n')
    def test_reject_unknown_instruction(self):
        with self.assertRaisesRegex(ValueError,"unknown instruction"):
            xaecc.assemble('NOPE\nHALT\n')
    def test_reject_bad_label(self):
        with self.assertRaisesRegex(ValueError,"undefined label"):
            xaecc.assemble('JMP MISSING\nHALT\n')
if __name__=='__main__': unittest.main()
